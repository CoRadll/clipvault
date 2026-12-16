#include "clipvault/core/clipStore.hpp"

#include <stdexcept>
#include <chrono>
#include <vector>

#include <sqlite3.h>

namespace clipvault::core
{
	namespace
	{
		// 事务守卫：构造时 BEGIN IMMEDIATE，析构时如果没 commit 就 ROLLBACK。
		//
		// 为什么需要它：收藏和取消收藏都要写两张表，中间任何一步抛异常，
		// 事务就会一直挂在这个连接上，之后所有写操作都会失败。
		// 把回滚放进析构，就不用每个错误分支都记得写 ROLLBACK。
		//
		// BEGIN IMMEDIATE 而不是 BEGIN：一开始就拿写锁，语义更明确。
		class Transaction
		{
		public:
			explicit Transaction(sqlite3* db)
				: db_(db)
			{
				char* errMsg = nullptr;
				if (sqlite3_exec(db_, "BEGIN IMMEDIATE", nullptr, nullptr, &errMsg) != SQLITE_OK)
				{
					std::string message = "begin transaction failed: ";
					message += (errMsg != nullptr) ? errMsg : sqlite3_errmsg(db_);
					sqlite3_free(errMsg);
					throw std::runtime_error(message);
				}
			}

			~Transaction()
			{
				// 没提交就说明中途出错了，回滚掉已经写入的部分
				if (!committed_)
					sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
			}

			// 事务对象不该被复制：复制两份会让两个析构都去 ROLLBACK
			Transaction(const Transaction&) = delete;
			Transaction& operator=(const Transaction&) = delete;

			void commit()
			{
				char* errMsg = nullptr;
				if (sqlite3_exec(db_, "COMMIT", nullptr, nullptr, &errMsg) != SQLITE_OK)
				{
					std::string message = "commit failed: ";
					message += (errMsg != nullptr) ? errMsg : sqlite3_errmsg(db_);
					sqlite3_free(errMsg);
					throw std::runtime_error(message);
				}
				committed_ = true;
			}

		private:
			sqlite3* db_ = nullptr;
			bool committed_ = false;
		};

		// 执行一条带单个 int64 参数的写语句。
		// 收藏、取消收藏里重复的那套 prepare → bind → step → finalize 收口在这里，
		// 各函数只管拼 SQL。what 用来拼错误消息，标明是哪条语句出的错。
		//
		// 注意 step 的结果必须先存下来，finalize 之后再判断 —— 语句释放后就不能再用了。
		void execWriteWithId(sqlite3* db, const char* sql, std::int64_t id, const char* what)
		{
			sqlite3_stmt* stmt = nullptr;
			if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
				throw std::runtime_error(std::string(what) + " prepare failed: " + sqlite3_errmsg(db));

			sqlite3_bind_int64(stmt, 1, id);
			const int rc = sqlite3_step(stmt);
			sqlite3_finalize(stmt);

			if (rc != SQLITE_DONE)
				throw std::runtime_error(std::string(what) + " failed: " + sqlite3_errmsg(db));
		}

		// 执行一条带单个文本参数的写语句。按内容删除用。
		// SQLITE_TRANSIENT：让 SQLite 自己拷贝一份，调用返回后原字符串就释放也没关系。
		void execWriteWithText(sqlite3* db, const char* sql, const std::string& text, const char* what)
		{
			sqlite3_stmt* stmt = nullptr;
			if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
				throw std::runtime_error(std::string(what) + " prepare failed: " + sqlite3_errmsg(db));

			sqlite3_bind_text(stmt, 1, text.c_str(), -1, SQLITE_TRANSIENT);
			const int rc = sqlite3_step(stmt);
			sqlite3_finalize(stmt);

			if (rc != SQLITE_DONE)
				throw std::runtime_error(std::string(what) + " failed: " + sqlite3_errmsg(db));
		}
	}

	ClipStore::ClipStore(const std::string& dbPath)
	{
		if(sqlite3_open(dbPath.c_str(), &db_) != SQLITE_OK)
		{
			std::string message = "open database failed: ";
			message += sqlite3_errmsg(db_);
			sqlite3_close(db_);
			db_ = nullptr;
			throw std::runtime_error(message);
		}

		// 性能：SQLite 默认 synchronous = FULL，每个写事务提交都要 fsync 落盘。
		// 收藏、删除、复制入库各触发一次提交，表现为点击后明显卡顿。
		//   WAL  —— 写日志而不是重写整个库
		//   NORMAL —— 提交不等 fsync。进程崩溃最多丢最后一个事务，不会损坏数据库；
		//             只有断电才可能丢最近几条。对剪贴板应用完全可以接受
		// 失败不该阻止启动，所以返回值不检查（:memory: 库上 WAL 也会静默保持原模式）
		sqlite3_exec(db_, "PRAGMA journal_mode = WAL", nullptr, nullptr, nullptr);
		sqlite3_exec(db_, "PRAGMA synchronous = NORMAL", nullptr, nullptr, nullptr);

		const char* kCreateSql =
		"CREATE TABLE IF NOT EXISTS clips ("
		"    id           INTEGER PRIMARY KEY AUTOINCREMENT,"
		"    content      TEXT    NOT NULL UNIQUE,"
		"    byte_size    INTEGER NOT NULL,"
		"    created_at   INTEGER NOT NULL,"
		"    last_used_at INTEGER NOT NULL,"
		"    is_favorite  INTEGER NOT NULL DEFAULT 0"
		");"
		"CREATE INDEX IF NOT EXISTS idx_clips_last_used ON clips(last_used_at DESC);"
		"CREATE TABLE IF NOT EXISTS favorites ("
		"    id           INTEGER PRIMARY KEY AUTOINCREMENT,"
		"    content      TEXT    NOT NULL UNIQUE,"
		"    byte_size    INTEGER NOT NULL,"
		"    created_at   INTEGER NOT NULL,"
		"    last_used_at INTEGER NOT NULL,"
		"    is_favorite  INTEGER NOT NULL DEFAULT 1"
		");";

		char* errMsg = nullptr;
		if (sqlite3_exec(db_, kCreateSql, nullptr, nullptr, &errMsg) != SQLITE_OK)
		{
			std::string message = "create table failed: ";
			message += (errMsg != nullptr) ? errMsg : sqlite3_errmsg(db_);
			sqlite3_free(errMsg);
			sqlite3_close(db_);
			db_ = nullptr;
			throw std::runtime_error(message);
		}

	}

	ClipStore::~ClipStore()
	{
		if (db_ != nullptr)
		{
			sqlite3_close(db_);
			db_ = nullptr;
		}
	}

	void ClipStore::insert(const std::string& text)
	{
		const auto now = std::chrono::system_clock::now();
		const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
    		now.time_since_epoch()).count();

		const char* kInsertSql =
			"INSERT INTO clips (content, byte_size, created_at, last_used_at, is_favorite) "
			"VALUES (?1, ?2, ?3, ?4, "
			"    COALESCE((SELECT 1 FROM favorites WHERE content = ?1), 0)) "
			"ON CONFLICT(content) DO UPDATE SET "
			"    last_used_at = excluded.last_used_at, "
			"    is_favorite = excluded.is_favorite";

		
		sqlite3_stmt* stmt = nullptr;
		if (sqlite3_prepare_v2(db_, kInsertSql, -1, &stmt, nullptr) != SQLITE_OK)
			throw std::runtime_error(std::string("insert prepare failed: ") + sqlite3_errmsg(db_));
		
		sqlite3_bind_text(stmt, 1, text.c_str(), -1, SQLITE_TRANSIENT);
		sqlite3_bind_int64(stmt, 2, static_cast<sqlite3_int64>(text.size()));
		sqlite3_bind_int64(stmt, 3, ms);
		sqlite3_bind_int64(stmt, 4, ms);

		const int rc = sqlite3_step(stmt);
		sqlite3_finalize(stmt);

		if (rc != SQLITE_DONE)
			throw std::runtime_error(std::string("insert failed: ") + sqlite3_errmsg(db_));

	}

	void ClipStore::trimTo(std::size_t limit)
	{
		if(limit == 0)
			return;
		// 保留最近使用的 limit 条，其余删掉。
		// 子查询先选出"要保留的 id"，外层把不在这个集合里的行全删。
		const char* kTrimSql =
			"DELETE FROM clips WHERE id NOT IN ("
			"    SELECT id FROM clips ORDER BY last_used_at DESC LIMIT ?1"
			");";

		// 把 SQL 编译成可执行形式。?1 是占位符，后面单独绑值，
		// 不把数字拼进字符串，避免拼接注入和转义问题。
		sqlite3_stmt* stmt = nullptr;
		if (sqlite3_prepare_v2(db_, kTrimSql, -1, &stmt, nullptr) != SQLITE_OK)
		{
			throw std::runtime_error(std::string("trim prepare failed: ") + sqlite3_errmsg(db_));
		}

		// 绑定参数。SQLite 只接受 64 位有符号整数，
		// 而 limit 是 64 位无符号，所以显式转换。
		sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(limit));

		// 执行。这条语句不返回结果行，正常结束时返回 SQLITE_DONE。
		const int rc = sqlite3_step(stmt);

		// 无论成败都要销毁语句对象，否则语句和它占的锁会一起泄漏。
		sqlite3_finalize(stmt);

		if (rc != SQLITE_DONE)
		{
			throw std::runtime_error(std::string("trim failed: ") + sqlite3_errmsg(db_));
		}
	}

	std::vector<ClipRecord> ClipStore::recent(std::size_t limit)
	{
		std::vector<ClipRecord> records;
		int rc = SQLITE_OK;
		const char* kRecentSql =
			"SELECT id, content, byte_size, created_at, last_used_at, is_favorite "
			"FROM clips "
			"ORDER BY last_used_at DESC "
			"LIMIT ?1";
		sqlite3_stmt* stmt = nullptr;
		if (sqlite3_prepare_v2(db_, kRecentSql, -1, &stmt, nullptr) != SQLITE_OK)
		{
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("recent prepare failed: ") + sqlite3_errmsg(db_));
		}
		sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(limit));
		while((rc = sqlite3_step(stmt)) == SQLITE_ROW)
		{
			ClipRecord record;
			record.id = sqlite3_column_int64(stmt, 0);
			const auto* rawText = sqlite3_column_text(stmt, 1);
			if(rawText != nullptr)
				record.content = reinterpret_cast<const char*>(rawText);
			record.byteSize = sqlite3_column_int64(stmt, 2);
			record.createdAt = sqlite3_column_int64(stmt, 3);
			record.lastUsedAt = sqlite3_column_int64(stmt, 4);
			record.isFavorite = sqlite3_column_int64(stmt, 5) != 0;
			records.push_back(std::move(record));
		}
		sqlite3_finalize(stmt);
		if (rc != SQLITE_DONE)
			throw std::runtime_error(std::string("recent failed: ") + sqlite3_errmsg(db_));
		return records;
	}

	std::string ClipStore::contentById(std::int64_t id)
	{
		std::string content = "";
		const char* kSelectSql = "SELECT content FROM clips WHERE id = ?1";
		sqlite3_stmt* stmt = nullptr;
		if (sqlite3_prepare_v2(db_, kSelectSql, -1, &stmt, nullptr) != SQLITE_OK)
		{
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("contentById: prepare failed: ") + sqlite3_errmsg(db_));
		}
		sqlite3_bind_int64(stmt, 1, id);
		const int rc = sqlite3_step(stmt);

		if(rc == SQLITE_ROW)
		{
			const auto* raw = sqlite3_column_text(stmt, 0);
			if (raw != nullptr)
    			content = reinterpret_cast<const char*>(raw);
			else
				content = "";
		}
		else if(rc == SQLITE_DONE)
			content = "";
		else
		{
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("contentById: step failed: ") + sqlite3_errmsg(db_));
		}

		sqlite3_finalize(stmt);
		return content;
	}

	void ClipStore::favorite(std::int64_t id)
	{
		// TODO(用户实现)：事务包住两条写语句。
		//   1. BEGIN IMMEDIATE
		//   2. INSERT INTO favorites (...) SELECT ... FROM clips WHERE id = ?1
		//      ON CONFLICT(content) DO UPDATE SET last_used_at = excluded.last_used_at
		//   3. UPDATE clips SET is_favorite = 1 WHERE id = ?1
		//   4. COMMIT
		// 任意一步失败：ROLLBACK 后抛 runtime_error，消息里带 sqlite3_errmsg(db_)。
		// 完整 SQL 和事务写法见 docs/STATE.md 的「用户实现部分的关键语法」。
		// 另外构造函数里要加上 favorites 的建表语句，否则这张表根本不存在。
		Transaction transaction(db_); 
		sqlite3_stmt* stmt = nullptr;
		const char* kFavoritesUpdateSql = 
			"INSERT INTO favorites (content, byte_size, created_at, last_used_at) "
			"SELECT content, byte_size, created_at, last_used_at FROM clips WHERE id = ?1 "
			"ON CONFLICT(content) DO UPDATE SET last_used_at = excluded.last_used_at ";
		
		if (sqlite3_prepare_v2(db_, kFavoritesUpdateSql, -1, &stmt, nullptr) != SQLITE_OK)
		{	
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("favorites update prepare failed: ") + sqlite3_errmsg(db_));
		}
	
		sqlite3_bind_int64(stmt, 1, id);
		if (sqlite3_step(stmt) != SQLITE_DONE)
		{
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("favorites update failed: ") + sqlite3_errmsg(db_));
		}
		sqlite3_finalize(stmt);

		const char* kClipsUpdateSql = 
		"UPDATE clips SET is_favorite = 1 WHERE id = ?1";
		if (sqlite3_prepare_v2(db_, kClipsUpdateSql, -1, &stmt, nullptr) != SQLITE_OK)
		{	
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("clips update prepare failed: ") + sqlite3_errmsg(db_));
		}
		sqlite3_bind_int64(stmt, 1, id);
		if (sqlite3_step(stmt) != SQLITE_DONE)
		{
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("clips update failed: ") + sqlite3_errmsg(db_));
		}
		sqlite3_finalize(stmt);

		transaction.commit();
	}

	void ClipStore::unfavorite(const char* content)
	{
		// TODO(用户实现)：同样用事务。
		//   DELETE FROM favorites WHERE content = (SELECT content FROM clips WHERE id = ?1)
		//   UPDATE clips SET is_favorite = 0 WHERE id = ?1
		// 取消一个本来就没收藏的 id 不应抛异常，两条语句都影响 0 行也照常 COMMIT
		Transaction transaction(db_); 
		sqlite3_stmt* stmt = nullptr;
		const char* kUnfavoritesUpdateSql = 
			"DELETE FROM favorites WHERE content = ?1";
		
		if (sqlite3_prepare_v2(db_, kUnfavoritesUpdateSql, -1, &stmt, nullptr) != SQLITE_OK)
		{	
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("unfavorites update prepare failed: ") + sqlite3_errmsg(db_));
		}
	
		sqlite3_bind_text(stmt, 1, content, -1, SQLITE_TRANSIENT);
		if (sqlite3_step(stmt) != SQLITE_DONE)
		{
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("unfavorites update failed: ") + sqlite3_errmsg(db_));
		}
		sqlite3_finalize(stmt);
		
		const char* kClipsUpdateSql = 
		"UPDATE clips SET is_favorite = 0 WHERE content = ?1";
		if (sqlite3_prepare_v2(db_, kClipsUpdateSql, -1, &stmt, nullptr) != SQLITE_OK)
		{	
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("clips update prepare failed: ") + sqlite3_errmsg(db_));
		}
		sqlite3_bind_text(stmt, 1, content, -1, SQLITE_TRANSIENT);
		if (sqlite3_step(stmt) != SQLITE_DONE)
		{
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("clips update failed: ") + sqlite3_errmsg(db_));
		}
		sqlite3_finalize(stmt);

		transaction.commit();
	}

	std::vector<ClipRecord> ClipStore::favorites()
	{
		// TODO(用户实现)：
		//   SELECT id, content, byte_size, created_at, last_used_at, 1
		//   FROM favorites ORDER BY last_used_at DESC
		// favorites 表没有 is_favorite 列，读出来时直接填 true（进了这张表就是已收藏）。
		// 结果循环和错误处理可以照抄 recent()。
		std::vector<ClipRecord> records;
		int rc = SQLITE_OK;
		const char* kRecentSql =
			"SELECT id, content, byte_size, created_at, last_used_at, is_favorite "
			"FROM favorites "
			"ORDER BY last_used_at DESC ";
		sqlite3_stmt* stmt = nullptr;
		if (sqlite3_prepare_v2(db_, kRecentSql, -1, &stmt, nullptr) != SQLITE_OK)
		{
			sqlite3_finalize(stmt);
			throw std::runtime_error(std::string("favorites recent prepare failed: ") + sqlite3_errmsg(db_));
		}
		while((rc = sqlite3_step(stmt)) == SQLITE_ROW)
		{
			ClipRecord record;
			record.id = sqlite3_column_int64(stmt, 0);
			const auto* rawText = sqlite3_column_text(stmt, 1);
			if(rawText != nullptr)
				record.content = reinterpret_cast<const char*>(rawText);
			record.byteSize = sqlite3_column_int64(stmt, 2);
			record.createdAt = sqlite3_column_int64(stmt, 3);
			record.lastUsedAt = sqlite3_column_int64(stmt, 4);
			record.isFavorite = sqlite3_column_int64(stmt, 5) != 0;
			records.push_back(std::move(record));
		}
		sqlite3_finalize(stmt);
		if (rc != SQLITE_DONE)
			throw std::runtime_error(std::string("favorites recent failed: ") + sqlite3_errmsg(db_));
		return records;
	}

	void ClipStore::remove(const std::string& content)
	{
		Transaction transaction(db_);

		// 按内容删：两表的 content 都是 UNIQUE，同内容一起删就是「彻底删除」。
		// 两条语句都按 content 定位，不再依赖 clips 的 id，先后顺序也无所谓；
		// 收藏条目即便已经滑出 clips，也能在 favorites 里找到并删掉。
		execWriteWithText(db_,
			"DELETE FROM favorites WHERE content = ?1",
			content, "remove: favorite");
		execWriteWithText(db_,
			"DELETE FROM clips WHERE content = ?1",
			content, "remove: clip");

		// content 不存在时两条都影响 0 行，不抛异常，照常提交
		transaction.commit();
	}
}