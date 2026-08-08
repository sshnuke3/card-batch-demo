#pragma once
#include "db.h"
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include "provider.h"
namespace card_batch {

struct ExpansionRequest {
    int kp_id = 0;                      // 给哪个知识点扩题
    int count = 10;                     // 想生成几道
    std::string difficulty = "mixed";   // easy / medium / hard / mixed
    std::string angle = "auto";         // 角度（auto = AI 自己挑）
    bool json_output = false;           // 输出 JSON 模式（取代 stdout 文本解析）
};

struct ExpansionResult {
    int requested = 0;                  // 请求生成几道
    int generated = 0;                  // 实际入库几道
    int duplicates = 0;                 // 跳过的重复题
    int low_quality = 0;                // 质量太差跳过的
    std::vector<int> new_ids;           // 入库的新题 ID
};

// 读现有题 + AI 扩题 + 去重 + 入库
// 全部一站式，返回详细结果
ExpansionResult expandQuestions(
    const std::string& db_path,
    const ChatConfig& cfg,
    const ExpansionRequest& req
);

}  // namespace card_batch