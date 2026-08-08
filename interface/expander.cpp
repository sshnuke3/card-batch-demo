// interface/expander.cpp
// AI 扩题：读现有题 → AI 找空白角度 → AI 出新题 → 去重 → 入库

#include "expander.h"
#include "provider.h"
#include "db.h"
#include "knowledge_points.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>

namespace card_batch {

namespace {

// 题干简单相似度（最长公共子串 / 长度比）
double similarity(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) return 0.0;

    // 简单做法：看公共子串
    std::string shorter = a.length() < b.length() ? a : b;
    std::string longer  = a.length() < b.length() ? b : a;

    int max_common = 0;
    for (size_t i = 0; i < shorter.length(); ++i) {
        for (size_t j = i + 1; j <= shorter.length(); ++j) {
            std::string sub = shorter.substr(i, j - i);
            if (longer.find(sub) != std::string::npos) {
                if ((int)sub.length() > max_common) {
                    max_common = sub.length();
                }
            }
        }
    }
    return (double)max_common / shorter.length();
}

bool isDuplicate(const std::string& new_stem,
                 const std::vector<std::string>& existing_stems) {
    for (const auto& ex : existing_stems) {
        if (similarity(new_stem, ex) > 0.7) return true;
    }
    return false;
}

std::string nowIso() {
    auto t = std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now());
    std::tm tm{};
    localtime_r(&t, &tm);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%dT%H:%M:%S");
    return oss.str();
}

// 从 OpenAI 兼容响应里抠出 content 字符串
// 复用 test.cpp 的逻辑（provider.cpp 没暴露，外面复制一份）
bool extractContent(const std::string& resp, std::string& content) {
    const std::string marker = "\"content\":\"";
    auto pos = resp.find(marker);
    if (pos == std::string::npos) return false;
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
    } catch (...) {
        return false;
    }
}

}  // namespace

ExpansionResult expandQuestions(
    const std::string& db_path,
    const ChatConfig& cfg,
    const ExpansionRequest& req
) {
    ExpansionResult result;
    result.requested = req.count;

    // 1. 查这个 KP 的现有题
    const auto& kps = card_batch::all();
    const KnowledgePoint* kp = nullptr;
    for (const auto& k : kps) {
        if (k.id == req.kp_id) { kp = &k; break; }
    }
    if (!kp) {
        std::cerr << "  [expand] 找不到 KP id=" << req.kp_id << "\n";
        return result;
    }

    std::cout << "  [expand] KP: " << kp->topic << "\n";
    std::cout << "  [expand] 请求生成: " << req.count << " 道\n";

    // 2. 读现有题
    auto existing_qs = getQuestionsByChapter(db_path, kp->topic);
    std::vector<std::string> existing_stems;
    std::ostringstream exist_list;
    for (const auto& q : existing_qs) {
        existing_stems.push_back(q.stem);
        exist_list << "  - " << q.stem << "\n";
    }
    std::cout << "  [expand] 现有: " << existing_qs.size() << " 道\n";

    // 2.5 读真题作为 few-shot 示例
    auto real_exam_qs = getRealExamQuestions(db_path, kp->topic, 3);
    std::cout << "  [expand] 真题样本: " << real_exam_qs.size() << " 道\n";

    std::ostringstream few_shot;
    if (!real_exam_qs.empty()) {
        few_shot << "\n以下是真实考试题目，请参考它们的风格、难度和出题角度：\n\n";
        for (size_t i = 0; i < real_exam_qs.size(); ++i) {
            const auto& rq = real_exam_qs[i];
            few_shot << "【真题示例 " << (i + 1) << "】\n";
            few_shot << "题干: " << rq.stem << "\n";
            for (const auto& opt : rq.options) {
                few_shot << "  " << opt << "\n";
            }
            few_shot << "答案: " << rq.answer << "\n";
            few_shot << "解析: " << rq.explanation << "\n\n";
        }
    }

    // 3. 让 AI 自己生成出题 prompt
    //    ★ 关键：策略是自由文本，json_mode 设为 false
    //      （json_object 模式要求 prompt 里有 "json" 字样）
    ChatConfig cfg_text = cfg;
    cfg_text.json_mode = false;

    std::string meta_prompt =
        "你是一个证券从业资格考试出题策略专家。\n"
        "知识点: " + kp->topic + "\n"
        "背景: " + kp->description + "\n"
        "\n"
        + (real_exam_qs.empty() ? std::string("") : few_shot.str()) +
        "现有题目（不要重复这些角度）:\n" + exist_list.str() + "\n"
        "难度倾向: " + req.difficulty + "\n"
        "\n"
        "请输出一段'出题 prompt'，要求:\n"
        "1. 列出 3-5 个现有题目没覆盖的角度（如：法条细节/实际案例/数字对比/概念辨析/常见误区）\n"
        "2. 对每个角度给出具体出题建议\n"
        + (real_exam_qs.empty() ? std::string("") : "3. 新题风格要贴近上面真题示例的出题方式\n") +
        "直接输出 prompt 内容（不要解释、不要前缀），控制在 200 字以内\n";

    std::string strategy = chat(cfg_text, meta_prompt);
    if (strategy.empty()) {
        std::cerr << "  [expand] meta-prompt 生成失败\n";
        return result;
    }
    std::cout << "  [expand] AI 策略已生成 (" << strategy.size() << " 字)\n";

    // 4. 用策略生成题目（这个用 json_mode = true）
    std::string gen_prompt =
        strategy + "\n\n"
        + (real_exam_qs.empty() ? std::string("") : few_shot.str()) +
        "现在请按上述策略生成 " + std::to_string(req.count) + " 道**单项选择题**。\n"
        "严格要求：\n"
        "1. 题干必须用具体场景（'某投资者...'、'某券商...'、'根据规定...'）\n"
        "2. 4 个选项要有迷惑性\n"
        "3. 解析简洁准确\n"
        "4. **不要与现有题目角度重复**\n"
        + (real_exam_qs.empty() ? std::string("") : "5. **模仿真题示例的风格和难度**\n") +
        "严格按 JSON 数组输出，禁止 markdown：\n"
        "[{\"id\":1,\"stem\":\"...\",\"options\":[\"A. ...\",\"B. ...\",\"C. ...\",\"D. ...\"],"
        "\"answer\":\"A\",\"explanation\":\"...\"}, ...]";

    std::string resp = chat(cfg, gen_prompt);
    if (resp.empty()) {
        std::cerr << "  [expand] 题目生成失败\n";
        return result;
    }

    // 5. 解析响应
    std::string content;
    if (!extractContent(resp, content)) {
        // fallback：直接当 content
        content = resp;
    }

    // 去 ``` 标记
    if (content.find("```") != std::string::npos) {
        auto a = content.find("```");
        content = content.substr(a);
        auto b = content.rfind("```");
        if (b != std::string::npos && b > 0) content = content.substr(0, b);
        auto nl = content.find('\n');
        if (nl != std::string::npos) content = content.substr(nl + 1);
    }

    nlohmann::json questions;
    try {
        questions = nlohmann::json::parse(content);
    } catch (const std::exception& e) {
        std::cerr << "  [expand] 解析失败: " << e.what() << "\n";
        std::cerr << "  [expand] content: " << content.substr(0, 200) << "...\n";
        return result;
    }

    if (!questions.is_array()) {
        std::cerr << "  [expand] 返回不是数组（type: "
                  << (questions.is_object() ? "object" : "other") << "）\n";
        return result;
    }

    // 6. 去重 + 入库
    std::vector<Question> to_insert;
    for (const auto& q : questions) {
        std::string stem = q.value("stem", "");
        std::string answer = q.value("answer", "");
        std::string explanation = q.value("explanation", "");

        // 质量检查
        if (stem.empty() || answer.empty()) {
            result.low_quality++;
            continue;
        }

        // 选项数检查（必须是 4 个）
        if (!q.contains("options") || !q["options"].is_array() ||
            q["options"].size() < 2) {
            result.low_quality++;
            continue;
        }

        // 去重
        if (isDuplicate(stem, existing_stems)) {
            result.duplicates++;
            continue;
        }

        Question new_q;
        new_q.type            = "single";
        new_q.chapter         = kp->topic;
        new_q.knowledge_point = std::to_string(req.kp_id);
        new_q.stem            = stem;
        new_q.answer          = answer;
        new_q.explanation     = explanation;
        for (const auto& opt : q["options"]) {
            new_q.options.push_back(opt.get<std::string>());
        }
        new_q.batch_id = "expand-" + nowIso();

        to_insert.push_back(new_q);
        existing_stems.push_back(stem);  // 防止新题之间也重复
    }

    if (!to_insert.empty()) {
        insertQuestionGroup(db_path, kp->topic, to_insert);
    }

    result.generated = to_insert.size();

    // JSON 输出模式：在 stdout 末尾打一行结构化结果
    // 约定前缀 ###JSON###，方便 Python 端 grep 抠出来
    if (req.json_output) {
        nlohmann::json out;
        out["status"] = "ok";
        out["chapter"] = kp->topic;
        out["kp_id"] = req.kp_id;
        out["requested"] = result.requested;
        out["generated"] = result.generated;
        out["duplicates"] = result.duplicates;
        out["low_quality"] = result.low_quality;
        out["existing_count"] = existing_qs.size();
        out["real_exam_samples"] = real_exam_qs.size();
        out["strategy_chars"] = strategy.size();
        std::cout << "###JSON###" << out.dump() << "\n";
    }

    return result;
}

}  // namespace card_batch
