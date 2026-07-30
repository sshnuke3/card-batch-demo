"""题库 API - 3 个 endpoint。"""
from typing import Optional
from fastapi import FastAPI, HTTPException, Query
from fastapi.middleware.cors import CORSMiddleware
from pydantic import BaseModel

import db

app = FastAPI(
    title="证券题库 API",
    description="给前端用的题目查询 + 判分接口",
    version="0.1.0",
)

# CORS：允许前端跨域访问（开发期）
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["*"],
    allow_headers=["*"],
)


# === 响应模型 ===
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


# === 3 个 endpoint ===

@app.get("/")
def root():
    return {
        "name": "证券题库 API",
        "endpoints": [
            "GET  /chapters            - 章节列表",
            "GET  /questions?chapter=  - 题目列表（可分页）",
            "GET  /random?chapter=     - 随机抽一题",
            "POST /check               - 判分",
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
    """随机抽一题（刷题用）。"""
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