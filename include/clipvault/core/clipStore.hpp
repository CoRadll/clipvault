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

        // 删除一条记录：从 clips 删掉，同时把 favorites 里同内容的收藏也删掉。
        // 语义是「彻底删除」，免得出现「列表里删了、收藏里还在」
        void remove(std::int64_t id);

        // 收藏列表，按最近使用时间倒序。UI 暂时没用到，
        // 留给以后的收藏视图和现在的单元测试
        std::vector<ClipRecord> favorites();
    };
}