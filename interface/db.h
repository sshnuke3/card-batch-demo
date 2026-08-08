// interface/db.h
// SQLite 操作

#pragma once
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace card_batch {

// 一道题（数据库里的一行）
struct Question {
    int id = 0;
    std::string type = "single";             // single / multi / true_false
    std::string chapter;                      // 章节名
    std::string knowledge_point;              // 知识点
    int difficulty = 1;
    std::string stem;
    std::vector<std::string> options;        // 4 个选项
    std::string answer;
    std::string explanation;
    std::string source;                      // 真题来源（可空）
    std::string batch_id;
};

// 初始化数据库（建表 + 索引）。表已存在则什么都不做。
bool initDatabase(const std::string& db_path);

// 插入一组题（一个知识点的所有题）。
// 内部用事务，原子提交；任一失败就 rollback。
bool insertQuestionGroup(const std::string& db_path,
                         const std::string& chapter,
                         const std::vector<Question>& questions);

// 统计：总题数 + 按章节
nlohmann::json statsByChapter(const std::string& db_path);

// 查某个章节的所有题（expander 用）
std::vector<Question> getQuestionsByChapter(const std::string& db_path,
                                            const std::string& chapter);

// 查某章节的真题（expander few-shot 用，随机抽取）
std::vector<Question> getRealExamQuestions(const std::string& db_path,
                                            const std::string& chapter,
                                            int limit = 3);

}  // namespace card_batch