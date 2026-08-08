// interface/test.cpp
// 证券题库主入口
// - 生成单选题目（interface/ 内 8 个模块）
// - 审核（review 子命令）
// - 发布（publish 子命令）
// - AI 扩题（expand 子命令）

#include "provider.h"
#include "knowledge_points.h"
#include "batch_meta.h"
#include "retry.h"
#include "checkpoint.h"
#include "review.h"
#include "publish.h"
#include "db.h"
#include "expander.h"

#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <cstdlib>

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <set>

namespace card_batch {

// ============================================================
// 数据结构 - 单选版
// ============================================================
struct Pair {
    int id;
    std::string stem;
    std::vector<std::string> options;
    std::string answer;
    std::string explanation;
    Review review;
};

struct CardGroup {
    int group_id;
    std::string topic;
    std::vector<Pair> pairs;
};

// ============================================================
// 工具函数
// ============================================================

// 从原始响应里抠出 content 字段，绕开外层 JSON 潜在 bug
bool parseOuterWithRepair(const std::string& resp, std::string& content) {
    const std::string marker = "\"content\":\"";
    auto pos = resp.find(marker);
    if (pos == std::string::npos) {
        std::cerr << "  [错误] 找不到 content 字段\n";
        return false;
    }
    pos += marker.size();

    std::string escaped;
    bool escape = false;
    for (size_t i = pos; i < resp.size(); ++i) {
        char c = resp[i];
        if (escape)        { escaped += c; escape = false; }
        else if (c == '\\'){ escaped += c; escape = true;  }
        else if (c == '"') { break;                       }
        else               { escaped += c;                 }
    }

    try {
        std::string wrapped = "\"" + escaped + "\"";
        content = nlohmann::json::parse(wrapped).get<std::string>();
        return true;
    } catch (const std::exception& e) {
        std::cerr << "  unescape 失败: " << e.what() << "\n";
        std::cerr << "  escaped: " << escaped << "\n";
        return false;
    }
}

std::string cleanJson(const std::string& raw) {
    std::string s = raw;
    auto first = s.find("```");
    if (first == std::string::npos) return s;
    s = s.substr(first);
    auto last = s.rfind("```");
    if (last != std::string::npos && last > 0) s = s.substr(0, last);
    auto nl = s.find('\n');
    if (nl != std::string::npos) s = s.substr(nl + 1);
    return s;
}

std::string buildPrompt(const KnowledgePoint& kp) {
    return std::string(
        "你是一个证券从业资格考试的出题老师。\n"
        "请围绕下面这个知识点，生成 5 道**单项选择题**。\n"
        "要求：\n"
        "1. 每道题 1 个正确答案，3 个错误选项（4 选 1）\n"
        "2. 题目要具体可判断，不能模棱两可\n"
        "3. 错误选项要有迷惑性（不能一眼看出）\n"
        "4. 解析简洁准确，不超过 100 字\n"
        "5. 严格按下面这个 JSON 数组输出，禁止 markdown 代码块，禁止任何解释文字：\n"
        "["
            "{\"id\":1,\"stem\":\"下列关于 XXX 的是？\","
              "\"options\":[\"A. 选项1\",\"B. 选项2\",\"C. 选项3\",\"D. 选项4\"],"
              "\"answer\":\"A\","
              "\"explanation\":\"XXX 是因为...\"},"
            "{\"id\":2,\"stem\":\"...\",\"options\":[...],\"answer\":\"B\",\"explanation\":\"...\"},"
            "{\"id\":3,\"stem\":\"...\",\"options\":[...],\"answer\":\"C\",\"explanation\":\"...\"},"
            "{\"id\":4,\"stem\":\"...\",\"options\":[...],\"answer\":\"D\",\"explanation\":\"...\"},"
            "{\"id\":5,\"stem\":\"...\",\"options\":[...],\"answer\":\"A\",\"explanation\":\"...\"}"
        "]\n"
        "\n"
        "知识点：") + kp.topic + "\n" +
        "背景：" + kp.description;
}

bool generateGroup(const ChatConfig& cfg,
                   const KnowledgePoint& kp,
                   CardGroup& group) {
    std::string resp = chat(cfg, buildPrompt(kp));
    if (resp.empty()) return false;

    try {
        std::string content;
        if (!parseOuterWithRepair(resp, content)) {
            std::cerr << "  raw: " << resp << "\n";
            return false;
        }
        content = cleanJson(content);
        auto j = nlohmann::json::parse(content);

        group.group_id = kp.id;
        group.topic    = kp.topic;
        group.pairs.clear();
        for (const auto& p : j) {
            Pair pair;
            pair.id          = p.value("id", 0);
            pair.stem        = p.value("stem", "");
            pair.answer      = p.value("answer", "");
            pair.explanation = p.value("explanation", "");
            if (p.contains("options") && p["options"].is_array()) {
                for (const auto& opt : p["options"]) {
                    pair.options.push_back(opt.get<std::string>());
                }
            }
            group.pairs.push_back(pair);
        }
        return true;
    } catch (const std::exception& e) {
        std::cerr << "  parse error: " << e.what() << "\n";
        std::cerr << "  raw: " << resp << "\n";
        return false;
    }
}

std::string tryGenerateGroup(const ChatConfig& cfg,
                              const KnowledgePoint& kp,
                              CardGroup& group) {
    return generateGroup(cfg, kp, group) ? "ok" : "";
}

// 把 CardGroup 转成数据库 Question 列表
std::vector<Question> groupToQuestions(const CardGroup& group,
                                       const std::string& batch_id) {
    std::vector<Question> qs;
    for (const auto& p : group.pairs) {
        Question q;
        q.type            = "single";
        q.chapter         = group.topic;
        q.knowledge_point = std::to_string(group.group_id);
        q.stem            = p.stem;
        q.options         = p.options;
        q.answer          = p.answer;
        q.explanation     = p.explanation;
        q.batch_id        = batch_id;
        qs.push_back(q);
    }
    return qs;
}

}  // namespace card_batch

// ============================================================
// CLI 参数解析
// ============================================================
namespace {

struct Args {
    std::string cmd;
    int group_id  = -1;
    int pair_id   = -1;
    std::string status;
    std::string reviewer;
    std::string notes;
    std::string list_status;
    std::string output_path = "published.json";
    std::string db_path     = "questions.db";
    // expand 专用
    int expand_kp        = 0;
    int expand_count     = 10;
    std::string difficulty = "mixed";
    bool expand_json     = false;
};

Args parseArgs(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        std::string s = argv[i];
        if      (s == "review")                a.cmd = "review";
        else if (s == "publish")               a.cmd = "publish";
        else if (s == "expand")                a.cmd = "expand";
        else if (s == "-g"  && i + 1 < argc)    a.group_id  = std::atoi(argv[++i]);
        else if (s == "-p"  && i + 1 < argc)    a.pair_id   = std::atoi(argv[++i]);
        else if (s == "-s"  && i + 1 < argc)    a.status    = argv[++i];
        else if (s == "-r"  && i + 1 < argc)    a.reviewer  = argv[++i];
        else if (s == "-n"  && i + 1 < argc)    a.notes     = argv[++i];
        else if (s == "--list" && i + 1 < argc) a.list_status = argv[++i];
        else if (s == "--output" && i + 1 < argc) a.output_path = argv[++i];
        else if (s == "--db" && i + 1 < argc)    a.db_path     = argv[++i];
        else if (s == "--kp" && i + 1 < argc)    a.expand_kp  = std::atoi(argv[++i]);
        else if (s == "--count" && i + 1 < argc) a.expand_count = std::atoi(argv[++i]);
        else if (s == "--difficulty" && i + 1 < argc) a.difficulty = argv[++i];
        else if (s == "--json")                    a.expand_json = true;
    }
    return a;
}

// 共享的 cfg 构造（review/publish/expand/generate 都要用）
card_batch::ChatConfig makeChatConfig() {
    card_batch::ChatConfig cfg{
        .api_key   = "",
        .base_url  = "https://api.deepseek.com/v1",
        .model     = "deepseek-chat",
        .json_mode = true
    };
    if (const char* k = std::getenv("DEEPSEEK_API_KEY")) {
        cfg.api_key = k;
    }
    return cfg;
}

}  // namespace

// ============================================================
// 主入口
// ============================================================
int main(int argc, char** argv) {
    Args args = parseArgs(argc, argv);

    // ===== expand 子命令 =====
    if (args.cmd == "expand") {
        if (args.expand_kp <= 0) {
            std::cerr << "用法: ./chat_demo expand --kp <id> [--count N] [--difficulty easy|medium|hard|mixed]\n";
            return 1;
        }

        auto cfg = makeChatConfig();
        if (cfg.api_key.empty()) {
            std::cerr << "错误：未设置环境变量 DEEPSEEK_API_KEY\n";
            return 1;
        }

        card_batch::ExpansionRequest req;
        req.kp_id     = args.expand_kp;
        req.count     = args.expand_count;
        req.difficulty = args.difficulty.empty() ? "mixed" : args.difficulty;
        req.json_output = args.expand_json;

        auto r = card_batch::expandQuestions(args.db_path, cfg, req);

        std::cout << "\n=== 扩题完成 ===\n";
        std::cout << "  请求:    " << r.requested  << " 道\n";
        std::cout << "  入库:    " << r.generated  << " 道\n";
        std::cout << "  重复跳过: " << r.duplicates << " 道\n";
        std::cout << "  质量差:  " << r.low_quality << " 道\n";
        return 0;
    }

    // ===== publish =====
    if (args.cmd == "publish") {
        auto r = card_batch::publish("cards.json", args.output_path);
        if (r.total_cards == 0) {
            std::cerr << "publish 失败：cards.json 不存在或损坏\n";
            return 1;
        }
        std::cout << "✓ 发布完成\n";
        std::cout << "  源题数:   " << r.total_cards << "\n";
        std::cout << "  已发布:   " << r.published   << " 道 (approved)\n";
        std::cout << "  跳过:     " << r.skipped     << " 道\n";
        std::cout << "  输出到:   " << r.output_path << "\n";
        return 0;
    }

    // ===== review =====
    if (args.cmd == "review") {
        if (!args.list_status.empty()) {
            auto items = card_batch::listByStatus("cards.json", args.list_status);
            std::cout << "状态 [" << args.list_status << "] 共 "
                      << items.size() << " 道：\n";
            for (const auto& it : items) {
                std::cout << "  [G" << it["group_id"].get<int>()
                          << "-P" << it["pair_id"].get<int>() << "] "
                          << it["stem"].get<std::string>()
                          << " | " << it["reviewer"].get<std::string>()
                          << ": " << it["notes"].get<std::string>() << "\n";
            }
            return 0;
        }

        if (args.group_id < 0 || args.pair_id < 0) {
            std::cerr << "用法：\n";
            std::cerr << "  ./chat_demo review -g <group> -p <pair> "
                      << "-s <status> [-r reviewer] [-n notes]\n";
            std::cerr << "  ./chat_demo review --list <status>\n";
            return 1;
        }

        card_batch::Review r;
        r.status   = args.status.empty() ? "pending" : args.status;
        r.reviewer = args.reviewer;
        r.notes    = args.notes;
        if (card_batch::updateReview("cards.json", args.group_id, args.pair_id, r)) {
            std::cout << "✓ G" << args.group_id << "-P" << args.pair_id
                      << " 状态更新为 [" << r.status << "]\n";
            return 0;
        }
        return 1;
    }

    // ===== 正常生成 + 入库 =====
    curl_global_init(CURL_GLOBAL_DEFAULT);

    auto cfg = makeChatConfig();
    if (cfg.api_key.empty()) {
        std::cerr << "错误：未设置环境变量 DEEPSEEK_API_KEY\n";
        std::cerr << "      先执行：export DEEPSEEK_API_KEY=\"sk-你的key\"\n";
        return 1;
    }

    // 初始化数据库
    if (!card_batch::initDatabase(args.db_path)) {
        std::cerr << "[警告] 数据库初始化失败，跳过入库\n";
    }

    auto meta = card_batch::makeMeta(cfg.model, cfg.base_url);
    std::cout << "Batch ID: " << meta.batch_id << "\n\n";

    auto state = card_batch::loadCheckpoint("cards.json");

    if (std::getenv("FRESH")) {
        std::cout << "[FRESH] 强制重新跑，丢弃已有进度\n\n";
        state.groups = nlohmann::json::array();
        state.done.clear();
    } else if (!state.done.empty()) {
        std::cout << "[Resume] cards.json 已有 " << state.done.size()
                  << " 组，继续未完成的\n";
        std::cout << "         已完成 IDs: ";
        for (int id : state.done) std::cout << id << " ";
        std::cout << "\n";
        if (!state.batch_id.empty()) {
            meta.batch_id = state.batch_id;
            std::cout << "         沿用原 batch_id: " << meta.batch_id << "\n";
        }
    }
    std::cout << "\n";

    nlohmann::json groups = state.groups;
    int newly_failed = 0;
    card_batch::RetryConfig retry_cfg;

    for (const auto& kp : card_batch::all()) {
        if (state.done.count(kp.id)) {
            std::cout << "=== [" << kp.id << "] " << kp.topic
                      << " === [已存在，跳过]\n\n";
            continue;
        }

        std::cout << "=== [" << kp.id << "] " << kp.topic << " ===\n";

        card_batch::CardGroup group;
        std::string result = card_batch::withRetry(retry_cfg, [&] {
            return card_batch::tryGenerateGroup(cfg, kp, group);
        });

        if (result.empty()) {
            std::cerr << "  (跳过)\n\n";
            newly_failed++;
            continue;
        }

        nlohmann::json pairs_json = nlohmann::json::array();
        for (const auto& p : group.pairs) {
            std::cout << "  [" << p.id << "] " << p.stem << "\n";
            for (const auto& opt : p.options) {
                std::cout << "      " << opt << "\n";
            }
            std::cout << "    答案: " << p.answer << "\n";
            std::cout << "    解析: " << p.explanation << "\n\n";

            pairs_json.push_back({
                {"id", p.id},
                {"stem", p.stem},
                {"options", p.options},
                {"answer", p.answer},
                {"explanation", p.explanation},
                {"review", card_batch::reviewToJson(p.review)}
            });
        }

        groups.push_back({
            {"group_id", kp.id},
            {"topic", kp.topic},
            {"pairs", pairs_json}
        });

        // 写 cards.json
        if (!card_batch::saveCheckpoint("cards.json", meta, groups, newly_failed)) {
            std::cerr << "  [警告] checkpoint 保存失败\n";
        } else {
            std::cout << "  [checkpoint] 已保存 (" << groups.size() << " 组)\n";
        }

        // 同步入库
        auto db_qs = card_batch::groupToQuestions(group, meta.batch_id);
        if (!card_batch::insertQuestionGroup(args.db_path, kp.topic, db_qs)) {
            std::cerr << "  [警告] 入库失败\n";
        } else {
            std::cout << "  [db] 已入库 " << db_qs.size() << " 题\n\n";
        }
    }

    int total_pairs = 0;
    for (const auto& g : groups) {
        total_pairs += g.value("pairs", nlohmann::json::array()).size();
    }
    meta.total_groups  = groups.size();
    meta.total_pairs   = total_pairs;
    meta.failed_groups = newly_failed;
    card_batch::saveCheckpoint("cards.json", meta, groups, newly_failed);

    std::cout << "===== 完成 =====\n";
    std::cout << "Batch ID      : " << meta.batch_id << "\n";
    std::cout << "Model         : " << meta.model    << "\n";
    std::cout << "生成组数       : " << groups.size()  << " / 10\n";
    std::cout << "生成题目       : " << total_pairs   << " 道\n";
    std::cout << "失败知识点     : " << newly_failed  << " 个\n";

    // 数据库统计
    auto stats = card_batch::statsByChapter(args.db_path);
    if (!stats.empty()) {
        std::cout << "\n--- 数据库统计 (" << args.db_path << ") ---\n";
        std::cout << "  总题数: " << stats.value("_total", 0) << "\n";
        for (auto it = stats.begin(); it != stats.end(); ++it) {
            if (it.key() == "_total") continue;
            std::cout << "  " << it.key() << ": " << it.value() << "\n";
        }
    }

    curl_global_cleanup();
    return (groups.size() == 10 && newly_failed == 0) ? 0 : 1;
}
