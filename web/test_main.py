"""web/test_main.py

最小化 FastAPI 测试,覆盖:
- CORS / auth 配置加载
- /chapters /questions /random /check 端点可达性
- /check 鉴权校验(无 token 应 401)
- /expand 鉴权校验

跑法:
    cd web
    pip install pytest httpx
    pytest test_main.py -v
"""
import os
import sys
import pytest

# 在 web/ 目录下能 import main
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))


@pytest.fixture
def client_with_auth(monkeypatch):
    """配置 API_AUTH_TOKEN 后启动 FastAPI test client。"""
    monkeypatch.setenv("API_AUTH_TOKEN", "test-secret-token")
    monkeypatch.setenv("ALLOWED_ORIGINS", "http://allowed.example")
    monkeypatch.setenv("QUESTIONS_DB", "/tmp/test_questions.db")
    # 强制重新 import,让 env 生效
    if "main" in sys.modules:
        del sys.modules["main"]
    import main
    from fastapi.testclient import TestClient
    return TestClient(main.app)


@pytest.fixture
def client_no_auth(monkeypatch):
    """不设 API_AUTH_TOKEN = 开发模式,所有端点放行。"""
    monkeypatch.delenv("API_AUTH_TOKEN", raising=False)
    monkeypatch.setenv("ALLOWED_ORIGINS", "http://localhost:5173")
    monkeypatch.setenv("QUESTIONS_DB", "/tmp/test_questions.db")
    if "main" in sys.modules:
        del sys.modules["main"]
    import main
    from fastapi.testclient import TestClient
    return TestClient(main.app)


import pytest
import os

@pytest.fixture(autouse=True)
def shared_test_db():
    """每个 test 都用同一个 tmp db,autouse 保证建表一定在 import 之前。"""
    import json as _json
    import sqlite3
    db_file = "/tmp/test_questions.db"
    if os.path.exists(db_file):
        os.remove(db_file)
    conn = sqlite3.connect(db_file)
    conn.execute(
        "CREATE TABLE IF NOT EXISTS questions ("
        "id INTEGER PRIMARY KEY, chapter TEXT, stem TEXT, "
        "options_json TEXT, answer TEXT, explanation TEXT, "
        "source TEXT, batch_id TEXT, type TEXT, knowledge_point TEXT)"
    )
    options_json = _json.dumps(["A. x", "B. y"], ensure_ascii=False)
    conn.execute(
        "INSERT INTO questions VALUES (1, ?, ?, ?, ?, ?, NULL, NULL, 'single', '1')",
        ("股票种类与标识", "测试题", options_json, "A", "解析"),
    )
    conn.commit()
    conn.close()
    yield
    if os.path.exists(db_file):
        os.remove(db_file)


def test_cors_config_loaded(client_with_auth):
    """ALLOWED_ORIGINS 环境变量应正确加载。"""
    import main
    assert "http://allowed.example" in main.ALLOWED_ORIGINS
    # 不应包含 *
    assert "*" not in main.ALLOWED_ORIGINS


def test_auth_token_loaded(client_with_auth):
    """API_AUTH_TOKEN 环境变量应正确加载。"""
    import main
    assert main.API_AUTH_TOKEN == "test-secret-token"


def test_check_requires_auth(client_with_auth):
    """/check 不带 token 应 401。"""
    r = client_with_auth.post("/check", json={"question_id": 1, "user_answer": "A"})
    assert r.status_code == 401


def test_check_wrong_token(client_with_auth):
    """/check 带错误 token 应 401。"""
    r = client_with_auth.post(
        "/check",
        json={"question_id": 1, "user_answer": "A"},
        headers={"Authorization": "Bearer wrong-token"},
    )
    assert r.status_code == 401


def test_expand_requires_auth(client_with_auth):
    """/expand 不带 token 应 401。"""
    r = client_with_auth.post("/expand", json={"chapter": "股票种类与标识", "count": 5})
    assert r.status_code == 401


def test_read_endpoints_no_auth(client_with_auth):
    """读端点(/chapters /questions /random)不应要求 auth。"""
    # /chapters 可能因 DB 不存在而 500,但不应 401
    for path in ["/chapters", "/questions", "/random"]:
        r = client_with_auth.get(path)
        assert r.status_code != 401, f"{path} 不应要求 auth"


def test_dev_mode_no_token(client_no_auth):
    """开发模式(API_AUTH_TOKEN 未设)所有端点放行。"""
    import main
    assert main.API_AUTH_TOKEN == ""
    # 不带 token 调用 /check 应该不会 401
    r = client_no_auth.post("/check", json={"question_id": 1, "user_answer": "A"})
    # 可能 404(题不存在)或 500(DB 不存在),但不应 401
    assert r.status_code != 401
