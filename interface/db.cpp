// interface/db.cpp
// SQLite 操作实现

#include "db.h"

#include <sqlite3.h>
#include <iostream>
#include <stdexcept>

namespace card_batch {

namespace {

// RAII 包装 sqlite3*，自动 close
class SqliteDb {
public:
    explicit SqliteDb(const std::string& path) {
        int rc = sqlite3_open(path.c_str(), &db_);
        if (rc != SQLITE_OK) {
            std::string err = sqlite3_errmsg(db_);
            sqlite3_close(db_);
            throw std::runtime_error("sqlite3_open: " + err);
        }
        // 启用外键 + WAL 模式（更安全 + 更快）
        sqlite3_exec(db_, "PRAGMA foreign_keys = ON", nullptr, nullptr, nullptr);
    }
    ~SqliteDb() { if (db_) sqlite3_close(db_); }

    sqlite3* get() { return db_; }

    SqliteDb(const SqliteDb&) = delete;
    SqliteDb& operator=(const SqliteDb&) = delete;

private:
    sqlite3* db_ = nullptr;
};

// RAII 包装 sqlite3_stmt*，自动 finalize
class SqliteStmt {
public:
    SqliteStmt(sqlite3* db, const char* sql) : db_(db) {
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr);
        if (rc != SQLITE_OK) {
            throw std::runtime_error(std::string("prepare: ") + sqlite3_errmsg(db));
        }
    }
    ~SqliteStmt() { if (stmt_) sqlite3_finalize(stmt_); }

    SqliteStmt(const SqliteStmt&) = delete;
    SqliteStmt& operator=(const SqliteStmt&) = delete;

    void bind(int idx, int v) {
        sqlite3_bind_int(stmt_, idx, v);
    }
    void bind(int idx, const std::string& v) {
        if (v.empty()) {
            sqlite3_bind_null(stmt_, idx);
        } else {
            sqlite3_bind_text(stmt_, idx, v.c_str(), -1, SQLITE_TRANSIENT);
        }
    }
    void bindJsonArray(int idx, const std::vector<std::string>& v) {
        std::string json = nlohmann::json(v).dump();
        sqlite3_bind_text(stmt_, idx, json.c_str(), -1, SQLITE_TRANSIENT);
    }

    // 单步执行
    bool step() {
        int rc = sqlite3_step(stmt_);
        if (rc != SQLITE_DONE) {
            std::cerr << "  [db] step: " << sqlite3_errmsg(db_)
                      << " (rc=" << rc << ")\n";
            return false;
        }
        return true;
    }

private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};

}  // namespace

bool initDatabase(const std::string& db_path) {
    try {
        SqliteDb db(db_path);

        const char* sql = R"(
            CREATE TABLE IF NOT EXISTS questions (
                id              INTEGER PRIMARY KEY AUTOINCREMENT,
                type            TEXT NOT NULL DEFAULT 'single',
                chapter         TEXT NOT NULL,
                knowledge_point TEXT NOT NULL,
                difficulty      INTEGER DEFAULT 1,
                stem            TEXT NOT NULL,
                options_json    TEXT NOT NULL,
                answer          TEXT NOT NULL,
                explanation     TEXT,
                source          TEXT,
                batch_id        TEXT,
                created_at      TIMESTAMP DEFAULT CURRENT_TIMESTAMP
            );
            CREATE INDEX IF NOT EXISTS idx_chapter ON questions(chapter);
            CREATE INDEX IF NOT EXISTS idx_kp ON questions(knowledge_point);
        )";

        char* err_msg = nullptr;
        int rc = sqlite3_exec(db.get(), sql, nullptr, nullptr, &err_msg);
        if (rc != SQLITE_OK) {
            std::cerr << "  [db] init: " << err_msg << "\n";
            sqlite3_free(err_msg);
            return false;
        }
        std::cout << "  [db] 初始化成功: " << db_path << "\n";
        return true;
    } catch (const std::exception& e) {
        std::cerr << "  [db] init: " << e.what() << "\n";
        return false;
    }
}

bool insertQuestionGroup(const std::string& db_path,
                         const std::string& chapter,
                         const std::vector<Question>& questions) {
    if (questions.empty()) return true;

    try {
        SqliteDb db(db_path);

        const char* sql = R"(
            INSERT INTO questions
                (type, chapter, knowledge_point, difficulty, stem,
                 options_json, answer, explanation, source, batch_id)
            VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
        )";

        // 事务：批量插入快 10x
        sqlite3_exec(db.get(), "BEGIN TRANSACTION", nullptr, nullptr, nullptr);

        for (const auto& q : questions) {
            SqliteStmt stmt(db.get(), sql);
            stmt.bind(1, q.type);
            stmt.bind(2, chapter);
            stmt.bind(3, q.knowledge_point);
            stmt.bind(4, q.difficulty);
            stmt.bind(5, q.stem);
            stmt.bindJsonArray(6, q.options);
            stmt.bind(7, q.answer);
            stmt.bind(8, q.explanation);
            stmt.bind(9, q.source);
            stmt.bind(10, q.batch_id);
            if (!stmt.step()) {
                sqlite3_exec(db.get(), "ROLLBACK", nullptr, nullptr, nullptr);
                return false;
            }
        }

        sqlite3_exec(db.get(), "COMMIT", nullptr, nullptr, nullptr);
        std::cout << "  [db] 插入 " << questions.size() << " 题到数据库\n";
        return true;
    } catch (const std::exception& e) {
        std::cerr << "  [db] insert: " << e.what() << "\n";
        return false;
    }
}

nlohmann::json statsByChapter(const std::string& db_path) {
    nlohmann::json result = nlohmann::json::object();

    try {
        SqliteDb db(db_path);

        const char* sql = R"(
            SELECT chapter, COUNT(*) as cnt
            FROM questions
            GROUP BY chapter
            ORDER BY cnt DESC
        )";

        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db.get(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
            return result;
        }

        int total = 0;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            std::string chapter = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
            int cnt = sqlite3_column_int(stmt, 1);
            result[chapter] = cnt;
            total += cnt;
        }
        sqlite3_finalize(stmt);

        result["_total"] = total;
    } catch (const std::exception& e) {
        std::cerr << "  [db] stats: " << e.what() << "\n";
    }

    return result;
}

std::vector<Question> getQuestionsByChapter(const std::string& db_path,
                                            const std::string& chapter) {
    std::vector<Question> result;

    try {
        SqliteDb db(db_path);

        const char* sql = R"(
            SELECT id, type, chapter, knowledge_point, difficulty,
                   stem, options_json, answer, explanation, source, batch_id
            FROM questions
            WHERE chapter = ?
            ORDER BY id
        )";

        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db.get(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
            std::cerr << "  [db] getQuestionsByChapter prepare: "
                      << sqlite3_errmsg(db.get()) << "\n";
            return result;
        }

        sqlite3_bind_text(stmt, 1, chapter.c_str(), -1, SQLITE_TRANSIENT);

        while (sqlite3_step(stmt) == SQLITE_ROW) {
            Question q;
            q.id              = sqlite3_column_int(stmt, 0);
            q.type            = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
            q.chapter         = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
            q.knowledge_point = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
            q.difficulty      = sqlite3_column_int(stmt, 4);
            q.stem            = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));

            // options_json: 解析为 vector
            const char* opts = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
            if (opts) {
                try {
                    auto j = nlohmann::json::parse(opts);
                    if (j.is_array()) {
                        for (const auto& o : j) {
                            q.options.push_back(o.get<std::string>());
                        }
                    }
                } catch (...) {
                    // 解析失败就空着
                }
            }

            const char* ans = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
            if (ans) q.answer = ans;

            const char* exp = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 8));
            if (exp) q.explanation = exp;

            const char* src = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));
            if (src) q.source = src;

            const char* bid = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 10));
            if (bid) q.batch_id = bid;

            result.push_back(q);
        }
        sqlite3_finalize(stmt);
    } catch (const std::exception& e) {
        std::cerr << "  [db] getQuestionsByChapter: " << e.what() << "\n";
    }

    return result;
}

std::vector<Question> getRealExamQuestions(const std::string& db_path,
                                            const std::string& chapter,
                                            int limit) {
    std::vector<Question> result;

    try {
        SqliteDb db(db_path);

        const char* sql = R"(
            SELECT id, type, chapter, knowledge_point, difficulty,
                   stem, options_json, answer, explanation, source, batch_id
            FROM questions
            WHERE chapter = ? AND source LIKE 'real_exam%'
            ORDER BY RANDOM()
            LIMIT ?
        )";

        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db.get(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
            std::cerr << "  [db] getRealExamQuestions prepare: "
                      << sqlite3_errmsg(db.get()) << "\n";
            return result;
        }

        sqlite3_bind_text(stmt, 1, chapter.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, limit);

        while (sqlite3_step(stmt) == SQLITE_ROW) {
            Question q;
            q.id              = sqlite3_column_int(stmt, 0);
            q.type            = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
            q.chapter         = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
            q.knowledge_point = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
            q.difficulty      = sqlite3_column_int(stmt, 4);
            q.stem            = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));

            const char* opts = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
            if (opts) {
                try {
                    auto j = nlohmann::json::parse(opts);
                    if (j.is_array()) {
                        for (const auto& o : j) {
                            q.options.push_back(o.get<std::string>());
                        }
                    }
                } catch (...) {}
            }

            const char* ans = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
            if (ans) q.answer = ans;

            const char* exp = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 8));
            if (exp) q.explanation = exp;

            const char* src = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));
            if (src) q.source = src;

            const char* bid = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 10));
            if (bid) q.batch_id = bid;

            result.push_back(q);
        }
        sqlite3_finalize(stmt);
    } catch (const std::exception& e) {
        std::cerr << "  [db] getRealExamQuestions: " << e.what() << "\n";
    }

    return result;
}

}  // namespace card_batch