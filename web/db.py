"""读 questions.db 的所有操作都放这里。"""
import os
import sqlite3
import json
from pathlib import Path

# DB_PATH 可通过 QUESTIONS_DB 环境变量覆盖,默认同目录下的 questions.db
DB_PATH = Path(os.environ.get("QUESTIONS_DB", str(Path(__file__).parent / "questions.db")))


def get_connection():
    conn = sqlite3.connect(str(DB_PATH))
    conn.row_factory = sqlite3.Row
    return conn


def list_chapters():
    """返回所有章节及题目数。"""
    with get_connection() as conn:
        rows = conn.execute("""
            SELECT chapter, COUNT(*) as count
            FROM questions
            GROUP BY chapter
            ORDER BY chapter
        """).fetchall()
    return [dict(r) for r in rows]


def get_questions(chapter=None, limit=100, offset=0):
    """按章节查题，支持分页。"""
    sql = "SELECT id, chapter, stem, options_json, answer, explanation FROM questions"
    params = []
    if chapter:
        sql += " WHERE chapter = ?"
        params.append(chapter)
    sql += " ORDER BY id LIMIT ? OFFSET ?"
    params.extend([limit, offset])
    
    with get_connection() as conn:
        rows = conn.execute(sql, params).fetchall()
    
    result = []
    for r in rows:
        result.append({
            "id": r["id"],
            "chapter": r["chapter"],
            "stem": r["stem"],
            "options": json.loads(r["options_json"]),
            "answer": r["answer"],
            "explanation": r["explanation"],
        })
    return result


def get_random_question(chapter=None):
    """随机抽一题（用 SQL 抽）。"""
    sql = "SELECT id, chapter, stem, options_json, answer, explanation FROM questions"
    params = []
    if chapter:
        sql += " WHERE chapter = ?"
        params.append(chapter)
    sql += " ORDER BY RANDOM() LIMIT 1"
    
    with get_connection() as conn:
        row = conn.execute(sql, params).fetchone()
    
    if not row:
        return None
    return {
        "id": row["id"],
        "chapter": row["chapter"],
        "stem": row["stem"],
        "options": json.loads(row["options_json"]),
        "answer": row["answer"],
        "explanation": row["explanation"],
    }


def check_answer(question_id, user_answer):
    """判分。"""
    with get_connection() as conn:
        row = conn.execute(
            "SELECT answer, explanation FROM questions WHERE id = ?",
            (question_id,)
        ).fetchone()
    if not row:
        return None
    return {
        "correct": user_answer.upper() == row["answer"].upper(),
        "answer": row["answer"],
        "explanation": row["explanation"],
    }