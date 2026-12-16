#pragma once

#include "clipvault/core/clipRecord.hpp"

#include <string>
#include <vector>
#include <cstddef>

struct sqlite3;

namespace clipvault::core
{
    inline constexpr std::size_t kClipLimit = 100;
    class ClipStore
    {
    private:
        sqlite3* db_ = nullptr;

    public:
        explicit ClipStore(const std::string& dbPath);
        ~ClipStore();
        ClipStore(const ClipStore&) = delete;
		ClipStore& operator=(const ClipStore&) = delete;

        void insert(const std::string& text);
        void trimTo(std::size_t limit);
        std::vector<ClipRecord> recent(std::size_t limit);
        std::string contentById(std::int64_t id);

        // 收藏 / 取消收藏。
        // 两件事都要同时改 favorites 和 clips 两张表，内部必须用事务包住，
        // 中途失败会让两表对不上。SQL 实现在 clipStore.cpp，由用户实现。
        // 传入不存在的 id 不抛异常，静默不做任何事（UI 上不会出现这种情况）
        void favorite(std::int64_t id);
        void unfavorite(const char* content);

        // 按内容彻底删除：clips 和 favorites 里同内容的一起删掉。
        // 两表的 content 都是 UNIQUE，内容才是两个视图共通的键；
        // 不按 id 删是因为 clips.id 和 favorites.id 各自自增，两套编号不能混用。
        // content 不存在时静默不做任何事（影响 0 行照常提交）
        void remove(const std::string& content);

        // 收藏列表，按最近使用时间倒序。UI 暂时没用到，
        // 留给以后的收藏视图和现在的单元测试
        std::vector<ClipRecord> favorites();
    };
}