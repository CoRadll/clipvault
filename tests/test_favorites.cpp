#include <catch_amalgamated.hpp>

#include <chrono>
#include <string>
#include <thread>

#include "clipvault/core/clipStore.hpp"

// 这些用例是收藏功能的验收标准。
// 数据层（clipStore.cpp 里的 favorite / unfavorite / favorites、构造函数里的
// favorites 建表、以及 trimTo 的豁免条件）由用户实现；实现完成后
// build.bat test 应当全绿。用例本身可以随时按实际语义调整。

namespace
{
	// 每个用例各开一个内存库，互相隔离，也不在磁盘上留文件
	constexpr const char* kMemoryDb = ":memory:";

	// 两次插入之间隔一小会儿，避免落在同一毫秒里，
	// 否则时间戳相同，"最近使用"的先后顺序就不可靠了
	void tick()
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(3));
	}
}

TEST_CASE("收藏：标记后 recent 返回 isFavorite = true")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("hello");

	const auto before = store.recent(10);
	REQUIRE(before.size() == 1);
	REQUIRE_FALSE(before[0].isFavorite);

	store.favorite(before[0].id);

	const auto after = store.recent(10);
	REQUIRE(after.size() == 1);
	REQUIRE(after[0].isFavorite);
}

TEST_CASE("收藏：favorites 能查到内容")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("hello");
	const auto id = store.recent(10)[0].id;

	store.favorite(id);

	const auto favorites = store.favorites();
	REQUIRE(favorites.size() == 1);
	REQUIRE(favorites[0].content == "hello");
}

TEST_CASE("收藏：重复收藏不产生重复行")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("hello");
	const auto id = store.recent(10)[0].id;

	store.favorite(id);
	store.favorite(id);

	REQUIRE(store.favorites().size() == 1);
	REQUIRE(store.recent(10)[0].isFavorite);
}

TEST_CASE("取消收藏：状态和 favorites 表都清掉")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("hello");
	const auto id = store.recent(10)[0].id;

	store.favorite(id);
	// 取消收藏按内容操作：收藏条目可能已经从 clips 被 trim 掉，id 不一定还在
	store.unfavorite("hello");

	REQUIRE_FALSE(store.recent(10)[0].isFavorite);
	REQUIRE(store.favorites().empty());
}

TEST_CASE("取消收藏：对未收藏的内容静默无副作用")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("hello");

	// 本来就没收藏，调用不应抛异常
	REQUIRE_NOTHROW(store.unfavorite("never favorited"));
	REQUIRE_FALSE(store.recent(10)[0].isFavorite);
	REQUIRE(store.favorites().empty());
}

TEST_CASE("trim 之后收藏仍然能在 favorites 里查到")
{
	clipvault::core::ClipStore store(kMemoryDb);

	// 最旧的一条先收藏，再插 4 条更新的。trimTo(3) 会把它从 clips 删掉
	store.insert("old");
	const auto oldId = store.recent(10)[0].id;
	store.favorite(oldId);

	tick();
	for (int i = 0; i < 4; ++i)
	{
		store.insert("item " + std::to_string(i));
		tick();
	}

	store.trimTo(3);

	// clips 只保留最近 3 条，收藏那条已经被裁掉 —— 这是方案 B 的预期行为
	REQUIRE(store.recent(10).size() == 3);

	// 但收藏视图的数据源还在
	const auto favorites = store.favorites();
	REQUIRE(favorites.size() == 1);
	REQUIRE(favorites[0].content == "old");
}

TEST_CASE("重新复制已收藏的内容，星标仍为实心")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("hello");
	store.favorite(store.recent(10)[0].id);

	// 用一批更新的条目把 "hello" 挤出 clips
	tick();
	for (int i = 0; i < 4; ++i)
	{
		store.insert("item " + std::to_string(i));
		tick();
	}
	store.trimTo(3);
	REQUIRE(store.recent(10).size() == 3);   // 确认 "hello" 已被裁掉

	// 再次复制同样内容：insert 应当查 favorites，把新行直接标成已收藏，
	// 否则列表会显示空心星，和收藏视图对不上
	store.insert("hello");

	const auto rows = store.recent(10);
	REQUIRE(rows[0].content == "hello");
	REQUIRE(rows[0].isFavorite);
}

// ---------- 删除 ----------

TEST_CASE("删除：clips 里对应记录消失，其他记录不受影响")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("alpha");
	tick();
	store.insert("beta");
	tick();
	store.insert("gamma");

	store.remove("beta");

	const auto after = store.recent(10);
	REQUIRE(after.size() == 2);
	REQUIRE(after[0].content == "gamma");
	REQUIRE(after[1].content == "alpha");
}

TEST_CASE("删除：已收藏的条目会被同时从 favorites 清掉")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("hello");
	const auto id = store.recent(10)[0].id;

	store.favorite(id);
	REQUIRE(store.favorites().size() == 1);

	store.remove("hello");

	REQUIRE(store.recent(10).empty());
	REQUIRE(store.favorites().empty());
}

TEST_CASE("删除：删不存在的内容不抛异常")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("hello");

	REQUIRE_NOTHROW(store.remove("no such content"));

	// 不存在的内容不该影响任何数据
	REQUIRE(store.recent(10).size() == 1);
	REQUIRE(store.favorites().empty());
}

TEST_CASE("删除：未收藏的条目不会误删 favorites")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("keep me");
	store.insert("delete me");

	std::int64_t keepId = 0;
	for (const auto& record : store.recent(10))
	{
		if (record.content == "keep me")
			keepId = record.id;
	}
	REQUIRE(keepId != 0);

	store.favorite(keepId);
	store.remove("delete me");

	REQUIRE(store.recent(10).size() == 1);
	REQUIRE(store.recent(10)[0].content == "keep me");
	REQUIRE(store.favorites().size() == 1);
	REQUIRE(store.favorites()[0].content == "keep me");
}

TEST_CASE("删除：收藏条目滑出 clips 后仍能按内容删掉")
{
	clipvault::core::ClipStore store(kMemoryDb);
	store.insert("hello");
	tick();
	const auto id = store.recent(10)[0].id;
	store.favorite(id);
	tick();
	store.insert("newer");

	store.trimTo(1);
	REQUIRE(store.recent(10).size() == 1);
	REQUIRE(store.recent(10)[0].content == "newer");
	REQUIRE(store.favorites().size() == 1);

	store.remove("hello");

	REQUIRE(store.favorites().empty());
	REQUIRE(store.recent(10).size() == 1);
}
