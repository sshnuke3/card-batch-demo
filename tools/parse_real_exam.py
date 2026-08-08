#!/usr/bin/env python3
# tools/parse_real_exam.py
#
# 用途：把中证协真题 PDF 解析成结构化题目，写入 questions.db
#
# 用法：
#   pip install pdfplumber
#   python parse_real_exam.py 2024H1.pdf --year 2024 --session 2024H1
#   python parse_real_exam.py 2023H2.pdf --year 2023 --session 2023H2 --dry-run
#
# 兼容性：
#   - 中证协真题 PDF 一般是文字版（不是扫描件），pdfplumber 能直接抽
#   - 支持常见排版："答案：B"、"【答案】B"、"参考答案 B" 都认
#   - 选项格式："A. xxx" / "A、xxx" / "(A) xxx" 都认
#   - 题目题干支持中英文混合

import argparse
import json
import os
import re
import sqlite3
import sys
from pathlib import Path
from typing import Optional

try:
    import pdfplumber
except ImportError:
    print("错误：缺少 pdfplumber，先装：pip install pdfplumber", file=sys.stderr)
    sys.exit(1)


# ============================================================
# 章节识别：基于关键词映射
# ============================================================
CHAPTER_KEYWORDS = {
    "股票种类与标识": [
        "普通股", "优先股", "A 股", "B 股", "H 股", "红筹股",
        "ST", "*ST", "蓝筹股", "中小板", "创业板", "科创板", "北交所",
    ],
    "沪深北三大交易所": [
        "上交所", "深交所", "北交所", "交易所", "上海证券交易所",
        "深圳证券交易所", "北京证券交易所", "登记结算",
    ],
    "股票交易规则": [
        "T+0", "T+1", "T+2", "集合竞价", "连续竞价", "涨跌幅",
        "停牌", "复牌", "除权", "除息", "送股", "配股", "大宗交易",
    ],
    "债券基础": [
        "国债", "地方债", "企业债", "公司债", "可转债", "金融债",
        "债券", "票面利率", "到期收益率", "久期", "信用评级",
    ],
    "基金类型": [
        "基金", "ETF", "LOF", "货币基金", "股票基金", "债券基金",
        "指数基金", "封闭式", "开放式", "基金管理人", "基金托管",
    ],
    "金融衍生品": [
        "期货", "期权", "互换", "远期", "衍生品", "保证金",
        "对冲", "套期保值", "看涨期权", "看跌期权", "杠杆",
    ],
    "技术分析指标": [
        "K 线", "均线", "MACD", "KDJ", "RSI", "BOLL", "布林线",
        "成交量", "换手率", "技术分析", "趋势线", "支撑位", "阻力位",
    ],
    "基本面分析指标": [
        "市盈率", "市净率", "ROE", "每股收益", "净利润", "营收",
        "基本面", "财务报表", "资产负债表", "现金流量", "估值",
    ],
    "证券公司业务": [
        "券商", "证券公司", "经纪业务", "投行业务", "自营业务",
        "资产管理", "融资融券", "IB 业务", "中间介绍", "承销",
    ],
    "证券从业法规": [
        "证券法", "适当性", "内幕信息", "操纵市场", "信息披露",
        "禁止行为", "从业人员", "执业资格", "合规", "反洗钱",
    ],
}


def guess_chapter(text: str) -> str:
    """根据题目文本猜章节。"""
    scores = {ch: 0 for ch in CHAPTER_KEYWORDS}
    for chapter, keywords in CHAPTER_KEYWORDS.items():
        for kw in keywords:
            if kw in text:
                scores[chapter] += 1
    best = max(scores.items(), key=lambda x: x[1])
    if best[1] == 0:
        return "未分类"
    return best[0]


# ============================================================
# 文本提取与切分
# ============================================================
def extract_text(pdf_path: str) -> str:
    """从 PDF 提取所有页的文本。"""
    all_text = []
    with pdfplumber.open(pdf_path) as pdf:
        for i, page in enumerate(pdf.pages):
            text = page.extract_text() or ""
            all_text.append(f"\n[PAGE {i+1}]\n{text}")
    return "\n".join(all_text)


def split_into_questions(text: str) -> list[str]:
    """按题号切分。识别 "1." "2." 这种开头（一道题可能跨页）。"""
    # 合并跨行题干：把不以题号开头、且不是选项标识的行接在前一行
    lines = text.split("\n")
    merged = []
    current = []
    for line in lines:
        line = line.strip()
        if not line:
            continue
        # 检测题号开头（支持 "1." "1、" "（1）" 等）
        if re.match(r"^[\(（]?\d{1,3}[\)）]?[、.．]\s*", line) or \
           re.match(r"^第\s*\d{1,3}\s*题", line):
            if current:
                merged.append(" ".join(current))
            current = [line]
        else:
            current.append(line)
    if current:
        merged.append(" ".join(current))
    return merged


# ============================================================
# 单题解析
# ============================================================
# 匹配题干里出现的 "答案：A" / "【答案】A" / "参考答案 A"
ANSWER_RE = re.compile(
    r"(?:【\s*(?:答案|233网校答案)\s*】\s*[:：]?|答案\s*[::]|参考答案\s*[:：]?|答\s*案\s*[::])\s*[:：]?\s*([A-Da-d])",
    re.IGNORECASE
)
# 匹配 "解析：xxx" / "【解析】：xxx" / "【233网校解析】xxx"
EXPLANATION_RE = re.compile(
    r"(?:【\s*(?:解析|233网校解析)\s*】\s*[:：]?|解析\s*[:：])\s*(.+?)(?=(?:【\s*(?:答案|233网校答案|解析|233网校解析)\s*】|答案\s*[::]|【\s*所属章节)|$)",
    re.DOTALL
)


def parse_one_question(raw: str) -> Optional[dict]:
    """从一段文本里解析出 stem/options/answer/explanation。"""
    raw = raw.strip()
    if len(raw) < 10:
        return None

    # 1. 提题干：去题号前缀
    stem_match = re.match(
        r"^[\(（]?\d{1,3}[\)）]?[、.．]\s*(.+)",
        raw,
        re.DOTALL
    )
    if not stem_match:
        stem_match = re.match(r"^第\s*\d{1,3}\s*题[、.．:：]?\s*(.+)", raw, re.DOTALL)
    if not stem_match:
        return None
    body = stem_match.group(1)

    # 2. 提答案
    answer = ""
    answer_m = ANSWER_RE.search(body)
    if answer_m:
        answer = answer_m.group(1).upper()

    # 3. 提解析（在截断前提取，因为解析通常在答案之后）
    explanation = ""
    exp_m = EXPLANATION_RE.search(body)
    if exp_m:
        explanation = exp_m.group(1).strip()[:500]  # 限长

    # 截断 body：从答案或解析位置开始截断（去掉答案和解析，只留题干+选项）
    cut_pos = len(body)
    if answer_m:
        cut_pos = min(cut_pos, answer_m.start())
    if exp_m:
        cut_pos = min(cut_pos, exp_m.start())
    body = body[:cut_pos].strip()

    # 4. 提选项（支持多种格式：A. xxx / A、xxx / (A) xxx / （A）xxx）
    options = []
    stem = body.strip()

    # 统一匹配所有选项标记位置（支持 A. xxx / A．xxx / A.20 / (A) xxx 等）
    option_re = re.compile(
        r'(?:[\(（]\s*([A-Da-d])\s*[\)）]|(?<![A-Za-z])([A-Da-d]))\s*[、.．:：]\s*'
    )
    matches = list(option_re.finditer(body))

    if len(matches) >= 2:
        # 第一个选项之前的内容是题干
        stem = body[:matches[0].start()].strip()
        # 干掉题干尾部的"下列哪项符合要求"等问句残留
        stem = re.sub(r"[\s（(][^）)]*[\?？。]+\s*$", "？", stem)
        # 收集选项
        for i, m in enumerate(matches):
            letter = (m.group(1) or m.group(2)).upper()
            start = m.end()
            end = matches[i + 1].start() if i + 1 < len(matches) else len(body)
            opt_text = body[start:end].strip()
            # 截断：选项文本遇到下一题/答案/解析就停
            opt_text = re.split(r"\d{1,3}\s*[、.．]", opt_text)[0]
            opt_text = re.split(r"【\s*答", opt_text)[0]
            opt_text = opt_text.strip().rstrip(".,;:：;，")
            if opt_text and len(opt_text) > 1:
                options.append(f"{letter}. {opt_text}")
    else:
        # 没匹配到选项，跳过（可能是材料题/简答题）
        return None

    if len(options) < 2:
        return None

    if not answer:
        # 兜底：没找到答案就跳过（不能入库）
        return None

    if not stem or len(stem) < 5:
        return None

    return {
        "stem": stem,
        "options": options[:4],  # 最多 4 个选项
        "answer": answer,
        "explanation": explanation,
    }


# ============================================================
# 写入数据库
# ============================================================
def write_to_db(db_path: str, year: int, session: str, questions: list[dict],
                source_label: str) -> tuple[int, int]:
    """写入 questions.db。返回 (成功数, 失败数)。"""
    conn = sqlite3.connect(db_path)
    cur = conn.cursor()

    success = 0
    failed = 0
    for q in questions:
        try:
            chapter = guess_chapter(q["stem"] + " " + " ".join(q["options"]))
            options_json = json.dumps(q["options"], ensure_ascii=False)
            cur.execute(
                """INSERT INTO questions
                   (type, chapter, knowledge_point, difficulty, stem,
                    options_json, answer, explanation, source, batch_id)
                   VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)""",
                (
                    "single",
                    chapter,
                    chapter,  # 用 chapter 当 kp 标识
                    2,  # 真题默认中等难度
                    q["stem"],
                    options_json,
                    q["answer"],
                    q["explanation"],
                    f"{source_label}_{year}_{session}",
                    f"real_exam_{year}_{session}",
                ),
            )
            success += 1
        except Exception as e:
            print(f"  [失败] {q['stem'][:30]}... 错误: {e}", file=sys.stderr)
            failed += 1

    conn.commit()
    conn.close()
    return success, failed


# ============================================================
# 主流程
# ============================================================
def main():
    ap = argparse.ArgumentParser(description="真题 PDF → questions.db 入库")
    ap.add_argument("pdf", help="真题 PDF 路径")
    ap.add_argument("--year", type=int, required=True, help="年份（如 2024）")
    ap.add_argument("--session", required=True, help="场次标识（如 2024H1）")
    ap.add_argument("--db", default="../interface/build/questions.db",
                    help="questions.db 路径")
    ap.add_argument("--source-label", default="real_exam",
                    help="source 字段前缀，默认 real_exam")
    ap.add_argument("--dry-run", action="store_true",
                    help="只解析不入库，方便调试")
    ap.add_argument("--limit", type=int, default=0,
                    help="最多入库几题（0 = 全部），调试用")
    args = ap.parse_args()

    if not os.path.exists(args.pdf):
        print(f"错误：找不到 PDF: {args.pdf}", file=sys.stderr)
        sys.exit(1)

    print(f"[1/4] 读取 PDF: {args.pdf}")
    text = extract_text(args.pdf)
    print(f"      提取到 {len(text)} 字符")

    print(f"[2/4] 切分题目...")
    raw_questions = split_into_questions(text)
    print(f"      切出 {len(raw_questions)} 段")

    print(f"[3/4] 解析每题...")
    parsed = []
    failed_parse = 0
    for raw in raw_questions:
        q = parse_one_question(raw)
        if q:
            parsed.append(q)
        else:
            failed_parse += 1
    print(f"      成功解析 {len(parsed)} 题，失败 {failed_parse} 题")

    if args.limit > 0:
        parsed = parsed[:args.limit]
        print(f"      (限速：只取前 {args.limit} 题)")

    # 显示样例
    if parsed:
        print(f"\n样例（前 3 题）：")
        for i, q in enumerate(parsed[:3], 1):
            print(f"  [{i}] {q['stem'][:60]}...")
            for opt in q["options"][:2]:
                print(f"      {opt}")
            print(f"      答案: {q['answer']} | 解析: {q['explanation'][:50]}")
            print()

    if args.dry_run:
        print("[DRY-RUN] 不入库，退出")
        return

    print(f"[4/4] 写入 {args.db}...")
    if not os.path.exists(args.db):
        print(f"  警告：{args.db} 不存在，先建空表（运行 ./chat_demo 一次会自动建）")
        # 创建空 db
        os.makedirs(os.path.dirname(args.db) or ".", exist_ok=True)
        conn = sqlite3.connect(args.db)
        conn.execute("""CREATE TABLE IF NOT EXISTS questions (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            type TEXT NOT NULL DEFAULT 'single',
            chapter TEXT NOT NULL,
            knowledge_point TEXT NOT NULL,
            difficulty INTEGER DEFAULT 1,
            stem TEXT NOT NULL,
            options_json TEXT NOT NULL,
            answer TEXT NOT NULL,
            explanation TEXT,
            source TEXT,
            batch_id TEXT,
            created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
        )""")
        conn.commit()
        conn.close()

    success, failed = write_to_db(args.db, args.year, args.session, parsed,
                                   args.source_label)
    print(f"\n===== 完成 =====")
    print(f"  成功入库: {success} 题")
    print(f"  失败:     {failed} 题")
    print(f"  source:   {args.source_label}_{args.year}_{args.session}")

    # 统计
    if success > 0:
        conn = sqlite3.connect(args.db)
        cur = conn.cursor()
        cur.execute("""SELECT chapter, COUNT(*) FROM questions
                       WHERE source LIKE ? GROUP BY chapter""",
                    (f"{args.source_label}_{args.year}_%",))
        print(f"\n  章节分布:")
        for ch, cnt in cur.fetchall():
            print(f"    {ch}: {cnt}")
        conn.close()


if __name__ == "__main__":
    main()
