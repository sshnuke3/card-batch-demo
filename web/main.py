"""题库 API。

设计原则：
- 公共 API 用人类能懂的 chapter 名（不是内部 kp_id）
- 内部细节（kp_id）由后端映射，对前端透明
"""
import os
import pathlib
import subprocess

from typing import Optional

from fastapi import FastAPI, Depends, HTTPException, Query, Request, status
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

# CORS: 默认仅本地开发需要,生产环境必须设置 ALLOWED_ORIGINS
# 例: ALLOWED_ORIGINS="https://your-domain.com,https://www.your-domain.com"
ALLOWED_ORIGINS = [
    o.strip()
    for o in os.environ.get(
        "ALLOWED_ORIGINS",
        "http://localhost:5173,http://localhost:8001,http://127.0.0.1:5173",
    ).split(",")
    if o.strip()
]
app.add_middleware(
    CORSMiddleware,
    allow_origins=ALLOWED_ORIGINS,
    allow_methods=["GET", "POST"],  # 实际只用到这两个
    allow_headers=["Content-Type", "Authorization"],
    allow_credentials=False,
)


# ============================================================
# Auth: 简单的 API token 校验
# ============================================================
# 设置 API_AUTH_TOKEN 后,所有 /expand /check 必须带正确的 token
# 例: API_AUTH_TOKEN=$(python3 -c "import secrets; print(secrets.token_urlsafe(32))")
# 客户端调用: curl -H "Authorization: Bearer <token>" ...
API_AUTH_TOKEN = os.environ.get("API_AUTH_TOKEN", "")


def require_auth(req: Request):
    """FastAPI dependency: 校验 Authorization header。

    开发模式(API_AUTH_TOKEN 未设):直接放行。
    生产模式:必须带 `Authorization: Bearer <token>`,token 必须匹配。
    """
    if not API_AUTH_TOKEN:
        return  # 开发模式
    auth = req.headers.get("Authorization", "")
    if not auth.startswith("Bearer "):
        raise HTTPException(
            status_code=status.HTTP_401_UNAUTHORIZED,
            detail="缺少 Authorization header",
        )
    token = auth[7:]
    if token != API_AUTH_TOKEN:
        raise HTTPException(
            status_code=status.HTTP_401_UNAUTHORIZED,
            detail="Token 无效",
        )

# ============================================================
# 路径常量
# ============================================================
BACKEND_DIR = pathlib.Path(__file__).parent.parent
CHAT_DEMO_PATH = BACKEND_DIR / "interface" / "build" / "chat_demo"
DB_PATH = str(BACKEND_DIR / "interface" / "build" / "questions.db")

# ============================================================
# chapter → kp_id 映射（mirrors interface/knowledge_points.cpp）
# ============================================================
# 改 C++ knowledge_points.cpp 时，这里也要同步改
# 长期方案：让 C++ 暴露 /knowledge-points 接口拉取，先 Demo 硬编码
KNOWLEDGE_POINTS = [
    (1,  "股票种类与标识"),
    (2,  "沪深北三大交易所"),
    (3,  "股票交易规则"),
    (4,  "债券基础"),
    (5,  "基金类型"),
    (6,  "金融衍生品"),
    (7,  "技术分析指标"),
    (8,  "基本面分析指标"),
    (9,  "证券公司业务"),
    (10, "证券从业法规"),
]


def chapter_to_kp_id(chapter: str) -> int:
    """把用户能看懂的 chapter 名翻译成 C++ 内部用的 kp_id。"""
    for kp_id, name in KNOWLEDGE_POINTS:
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


@app.post("/check", response_model=AnswerResult, dependencies=[Depends(require_auth)])
def check(req: AnswerCheck):
    """用户提交答案，返回对错 + 解析。"""
    result = db.check_answer(req.question_id, req.user_answer)
    if result is None:
        raise HTTPException(404, "题不存在")
    return result


@app.post("/expand", response_model=ExpandResult, dependencies=[Depends(require_auth)])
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
