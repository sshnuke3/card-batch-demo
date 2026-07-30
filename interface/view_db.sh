#!/bin/bash
# 浏览 questions.db 里的所有题目

if [ ! -f questions.db ]; then
    echo "questions.db 不存在，先跑 ./chat_demo"
    exit 1
fi

python3 << 'PYEOF'
import sqlite3
import json

conn = sqlite3.connect("questions.db")
conn.row_factory = sqlite3.Row
cur = conn.cursor()

cur.execute("SELECT COUNT(*) FROM questions")
total = cur.fetchone()[0]
print(f"总题数: {total}")
print()

cur.execute("""
    SELECT id, chapter, stem, options_json, answer
    FROM questions
    ORDER BY chapter, id
""")

for row in cur:
    print(f"=== [{row['id']}] {row['chapter']} ===")
    print(f"  Q: {row['stem']}")
    options = json.loads(row['options_json'])
    for opt in options:
        print(f"     {opt}")
    print(f"  ✓ 答案: {row['answer']}")
    print()

conn.close()
PYEOF