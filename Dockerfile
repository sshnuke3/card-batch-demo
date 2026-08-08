# 多阶段 build: 先 build C++,再 deploy Python + frontend
# Stage 1: 编译 C++ chat_demo
FROM ubuntu:24.04 AS cpp-builder

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake \
    libcurl4-openssl-dev \
    nlohmann-json3-dev \
    libsqlite3-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /build
COPY interface/ /build/interface/

WORKDIR /build/interface/build
RUN cmake .. && make -j$(nproc)

# Stage 2: Python 后端
FROM python:3.12-slim AS python-base

RUN apt-get update && apt-get install -y --no-install-recommends \
    libsqlite3-0 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

# Python deps
COPY web/requirements.txt /app/web/
RUN pip install --no-cache-dir -r /app/web/requirements.txt

COPY web/ /app/web/

# Stage 3: 前端 build
FROM node:20-alpine AS frontend-builder
WORKDIR /build
COPY frontend/package*.json /build/
RUN npm ci --silent
COPY frontend/ /build/
RUN npm run build

# Stage 4: 最终运行时镜像
FROM python-base AS runtime

# C++ binary 从 cpp-builder 拷过来
COPY --from=cpp-builder /build/interface/build/chat_demo /app/interface/chat_demo
COPY --from=cpp-builder /build/interface/*.h /build/interface/*.cpp /app/interface/
COPY --from=cpp-builder /build/interface/CMakeLists.txt /app/interface/

# 前端 build 产物
COPY --from=frontend-builder /build/dist /app/web/static/

WORKDIR /app

# 环境变量(必须设)
# DEEPSEEK_API_KEY=sk-your-key
# API_AUTH_TOKEN=$(python3 -c "import secrets; print(secrets.token_urlsafe(32))")
# ALLOWED_ORIGINS=https://your-domain.com

EXPOSE 8001

# 健康检查
HEALTHCHECK --interval=30s --timeout=5s --retries=3 \
    CMD python3 -c "import urllib.request; urllib.request.urlopen('http://localhost:8001/').read()" \
    || exit 1

CMD ["python3", "-m", "uvicorn", "web.main:app", "--host", "0.0.0.0", "--port", "8001"]
