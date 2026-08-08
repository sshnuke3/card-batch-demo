"""题库 API。

设计原则：
- 公共 API 用人类能懂的 chapter 名（不是内部 kp_id）
- 内部细节（kp_id）由后端映射，对前端透明
"""
import os
import pathlib
import subprocess

from typing import Optional

from fastapi import FastAPI, HTTPException, Query
from fastapi.middleware.cors import CORSMiddleware
from pydantic import BaseModel

import db

# ============================================================
# App & CORS
# ============================================================
app = FastAPI(
    title="证券题库 API",
    description="给前端用的题目查询 + 判分 + AI 扩题接口",
    version="0.3.0",
)

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["*"],
    allow_headers=["*"],
)

# ============================================================
# 路径常量
# ============================================================
BACKEND_DIR = pathlib.Path(__file__).parent.parent
CHAT_DEMO_PATH = BACKEND_DIR / "interface" / "build" / "chat_demo"
DB_PATH = str(BACKEND_DIR / "interface" / "build" / "questions.db")

# ============================================================
# chapter → kp_id 映射（单一来源: ../interface/knowledge_points.json）
# ============================================================
# 改知识点时只改 knowledge_points.json 一处,C++ 和 Python 都从这里读
import json as _json
from pathlib import Path as _Path

_KP_FILE = _Path(__file__).parent.parent / "interface" / "knowledge_points.json"


def _load_knowledge_points():
    """从 JSON 加载知识点列表。"""
    if not _KP_FILE.exists():
        raise RuntimeError(
            f"找不到 {_KP_FILE},请确认仓库完整 clone,或设置 KNOWLEDGE_POINTS_PATH 环境变量"
        )
    with open(_KP_FILE, encoding="utf-8") as f:
        data = _json.load(f)
    arr = data.get("knowledge_points", data)
    return [(item["id"], item["topic"]) for item in arr]


# 加载一次,模块级缓存
_KNOWLEDGE_POINTS = _load_knowledge_points()


def chapter_to_kp_id(chapter: str) -> int:
    """把用户能看懂的 chapter 名翻译成 C++ 内部用的 kp_id。"""
    for kp_id, name in _KNOWLEDGE_POINTS:
        if name == chapter:
            return kp_id
    raise ValueError(f"未知的章节: {chapter}")


# ============================================================
# Pydantic 模型
# ============================================================
class Question(BaseModel):
    id: int
    chapter: str
    stem: str
    options: list[str]
    answer: str
    explanation: str


class ChapterStat(BaseModel):
    chapter: str
    count: int


class AnswerCheck(BaseModel):
    question_id: int
    user_answer: str


class AnswerResult(BaseModel):
    correct: bool
    answer: str
    explanation: str


class ExpandRequest(BaseModel):
    chapter: str                  # ← 用 chapter 名，不用 kp_id
    count: int = 10
    difficulty: str = "mixed"


class ExpandResult(BaseModel):
    chapter: str                  # ← 返回时也用 chapter 名
    requested: int
    generated: int
    duplicates: int
    low_quality: int
    message: str = ""


# ============================================================
# 端点
# ============================================================
@app.get("/")
def root():
    return {
        "name": "证券题库 API",
        "version": "0.3.0",
        "endpoints": [
            "GET  /chapters              - 章节列表",
            "GET  /questions?chapter=    - 题目列表（可分页）",
            "GET  /random?chapter=       - 随机抽题",
            "POST /check                 - 判分",
            "POST /expand                - AI 扩题（30-60 秒）",
        ],
    }


@app.get("/chapters", response_model=list[ChapterStat])
def chapters():
    """所有章节 + 题目数。"""
    return db.list_chapters()


@app.get("/questions", response_model=list[Question])
def questions(
    chapter: Optional[str] = Query(None, description="按章节筛选"),
    limit: int = Query(50, ge=1, le=500),
    offset: int = Query(0, ge=0),
):
    """查题目列表。"""
    return db.get_questions(chapter=chapter, limit=limit, offset=offset)


@app.get("/random", response_model=Question)
def random_question(chapter: Optional[str] = None):
    """随机抽一题。"""
    q = db.get_random_question(chapter=chapter)
    if not q:
        raise HTTPException(404, "没有题目")
    return q


@app.post("/check", response_model=AnswerResult)
def check(req: AnswerCheck):
    """用户提交答案，返回对错 + 解析。"""
    result = db.check_answer(req.question_id, req.user_answer)
    if result is None:
        raise HTTPException(404, "题不存在")
    return result


@app.post("/expand", response_model=ExpandResult)
def expand(req: ExpandRequest):
    """AI 扩题（**很慢，约 30-60 秒**）。

    流程：
    1. chapter → kp_id（前端用 chapter，C++ 用 kp_id）
    2. subprocess 调 C++ chat_demo expand
    3. 解析 C++ stdout 拿统计
    4. 返回结果
    """
    # 1. 前置检查
    if not CHAT_DEMO_PATH.exists():
        raise HTTPException(500, f"chat_demo 不存在: {CHAT_DEMO_PATH}")
    if not os.access(str(CHAT_DEMO_PATH), os.X_OK):
        raise HTTPException(500, f"chat_demo 不可执行: {CHAT_DEMO_PATH}")

    api_key = os.environ.get("DEEPSEEK_API_KEY", "")
    if not api_key:
        raise HTTPException(500, "后端未配置 DEEPSEEK_API_KEY")

    # 2. chapter → kp_id 翻译（核心）
    try:
        kp_id = chapter_to_kp_id(req.chapter)
    except ValueError as e:
        raise HTTPException(400, str(e))

    # 3. 调 C++ binary
    cmd = [
        str(CHAT_DEMO_PATH),
        "expand",
        "--kp", str(kp_id),
        "--count", str(req.count),
        "--difficulty", req.difficulty,
        "--db", DB_PATH,
    ]
    try:
        result = subprocess.run(
            cmd,
            cwd=str(CHAT_DEMO_PATH.parent),
            capture_output=True,
            text=True,
            timeout=300,
            env={**os.environ, "DEEPSEEK_API_KEY": api_key},
        )
    except subprocess.TimeoutExpired:
        raise HTTPException(504, "扩题超时（>5 分钟）")
    except Exception as e:
        raise HTTPException(500, f"调用失败: {e}")

    if result.returncode != 0:
        err = result.stderr[-500:] if result.stderr else "未知错误"
        raise HTTPException(500, f"扩题失败（exit={result.returncode}）: {err}")

    # 4. 解析 C++ 输出
    generated = duplicates = low_quality = 0
    for line in result.stdout.split("\n"):
        line = line.strip()
        if line.startswith(("入库:", "入库：")):
            try: generated = int(line.split(":", 1)[1].strip().split()[0])
            except (ValueError, IndexError): pass
        elif line.startswith(("重复跳过", "重复跳过：")):
            try: duplicates = int(line.split(":", 1)[1].strip().split()[0])
            except (ValueError, IndexError): pass
        elif line.startswith(("质量差", "质量差：")):
            try: low_quality = int(line.split(":", 1)[1].strip().split()[0])
            except (ValueError, IndexError): pass

    return ExpandResult(
        chapter=req.chapter,
        requested=req.count,
        generated=generated,
        duplicates=duplicates,
        low_quality=low_quality,
        message=f"已为「{req.chapter}」入库 {generated} 题，跳过 {duplicates} 重复",
    )
