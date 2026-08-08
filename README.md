# Card Batch Demo - 证券考题批量生成系统

![License](https://img.shields.io/badge/license-MIT-blue.svg)
![C++](https://img.shields.io/badge/C%2B%2B-17-green.svg)
![Python](https://img.shields.io/badge/Python-3.12-blue.svg)
![Vue](https://img.shields.io/badge/Vue-3.5-42b883.svg)
![Build](https://img.shields.io/badge/build-CMake-orange.svg)

一个完整的**证券从业资格考试题库系统**，包含 AI 自动生成、后端 API 服务和前端答题界面。

## 🏗️ 系统架构

```
┌─────────────────┐     ┌─────────────────┐     ┌─────────────────┐
│   AI 生成模块    │────▶│   后端 API 服务  │────▶│   前端答题界面   │
│   (C++ / LLM)   │     │   (FastAPI)      │     │   (Vue 3)       │
└─────────────────┘     └─────────────────┘     └─────────────────┘
         │                        │
         ▼                        ▼
    cards.json              questions.db
   (卡片数据)               (SQLite 题库)
```

---

## ✨ 特性

### AI 生成模块 (C++)
- **批量生成**：10 个固定知识点，每个生成 5 对配对卡片 = 50 张金融术语卡片
- **AI 驱动**：使用 DeepSeek LLM API 智能生成专业内容
- **严格 JSON**：`response_format: json_object` + 自愈解析，处理不稳定的 API 响应
- **指数退避重试**：默认 3 次重试 (1s → 2s → 4s)，应对网络抖动
- **断点续跑**：cards.json 既是结果也是 checkpoint，崩溃后自动跳过已完成的
- **审核流程**：支持 `pending / approved / rejected / needs_revision` 四种状态
- **发布过滤**：只将审核通过 (approved) 的卡片发布到生产环境
- **真题导入**：支持从 PDF 解析真题并入库（`tools/parse_real_exam.py`）
- **Few-shot 扩题**：AI 扩题时自动抽取同章节真题作为示例，生成更贴近真实考试的题目

### 后端 API 服务 (FastAPI)
- **RESTful API**：完整的题库查询、随机抽题、在线判分接口
- **AI 扩题功能**：支持动态生成新题目（POST /expand）
- **CORS 支持**：允许前端跨域访问
- **类型安全**：使用 Pydantic 进行数据验证
- **数据库集成**：直接操作 SQLite 题库
- **子进程调用**：通过 subprocess 调用 C++ 核心模块

### 前端答题界面 (Vue 3)
- **交互式答题**：在线刷题，即时反馈
- **章节筛选**：按知识点分类练习
- **随机抽题**：模拟考试模式
- **现代 UI**：基于 Vue 3 + Vite 构建

---

## 🚀 技术栈

### AI 生成模块
| 组件 | 技术 | 用途 |
|------|------|------|
| 语言 | C++17 | 核心逻辑 |
| HTTP 客户端 | libcurl | API 请求 |
| JSON 处理 | nlohmann/json | 数据序列化 |
| 数据库 | SQLite3 | 题目持久化 |
| 构建 | CMake | 编译管理 |
| AI API | DeepSeek | 内容生成 |

### 后端 API 服务
| 组件 | 技术 | 用途 |
|------|------|------|
| 语言 | Python 3.12 | API 服务 |
| 框架 | FastAPI | Web 框架 |
| 数据验证 | Pydantic v2 | 类型检查 |
| 数据库 | SQLite3 | 题库存储 |
| ASGI 服务器 | Uvicorn | HTTP 服务 |

### 前端界面
| 组件 | 技术 | 用途 |
|------|------|------|
| 框架 | Vue 3.5 | UI 组件 |
| 构建 | Vite 8 | 开发服务器 |
| 语言 | TypeScript | 类型安全 |
| HTTP 客户端 | Axios | API 请求 |

---

## 📁 项目结构

```
card-batch-demo/
├── interface/                    # AI 生成模块 (C++)
│   ├── CMakeLists.txt            # CMake 构建配置
│   ├── test.cpp                  # 主程序入口 & CLI
│   ├── provider.h / provider.cpp       # AI API 提供商配置
│   ├── knowledge_points.h / .cpp       # 知识点定义
│   ├── batch_meta.h / batch_meta.cpp   # 批次元数据管理
│   ├── retry.h / retry.cpp             # 重试策略
│   ├── checkpoint.h / checkpoint.cpp   # 断点续跑
│   ├── review.h / review.cpp           # 审核流程
│   ├── publish.h / publish.cpp         # 发布流程
│   ├── db.h / db.cpp                   # SQLite 数据库操作
│   ├── expander.h / expander.cpp       # AI 扩题模块
│   ├── view_db.sh               # 数据库查看脚本
│   └── build/                     # 构建输出目录 (gitignore)
│       ├── cards.json            # 生成的卡片数据
│       ├── published.json        # 已发布的卡片
│       ├── questions.db          # SQLite 数据库
│       └── chat_demo             # 可执行文件
│
├── tools/                         # 真题导入工具
│   └── parse_real_exam.py         # PDF 真题解析脚本
│
├── web/                          # 后端 API 服务 (FastAPI)
│   ├── main.py                   # FastAPI 应用入口
│   ├── db.py                     # 数据库操作
│   ├── requirements.txt          # Python 依赖
│   └── venv/                     # Python 虚拟环境 (gitignore)
│
├── frontend/                     # 前端答题界面 (Vue 3)
│   ├── src/
│   │   ├── main.ts               # 应用入口
│   │   └── App.vue               # 主组件
│   ├── index.html                # HTML 模板
│   ├── package.json              # npm 依赖
│   ├── vite.config.ts            # Vite 配置
│   └── node_modules/             # npm 包 (gitignore)
│
├── .gitignore
└── README.md                      # 本文件
```

---

## 🛠️ 快速开始

### 1. 环境要求

- Linux (Ubuntu/Debian)
- GCC 9+ / G++ 9+ (支持 C++17)
- CMake 3.15+
- DeepSeek API Key

### 2. 安装依赖

```bash
sudo apt update
sudo apt install -y build-essential cmake \
                    libcurl4-openssl-dev \
                    nlohmann-json3-dev \
                    libsqlite3-dev
```

### 3. 配置 API Key

```bash
# 方式一：环境变量
export DEEPSEEK_API_KEY="your-api-key-here"
export DEEPSEEK_API_BASE="https://api.deepseek.com/v1"
export DEEPSEEK_MODEL="deepseek-chat"

# 方式二：.env 文件 (推荐开发环境)
echo 'DEEPSEEK_API_KEY=your-api-key-here' > .env
echo 'DEEPSEEK_API_BASE=https://api.deepseek.com/v1' >> .env
echo 'DEEPSEEK_MODEL=deepseek-chat' >> .env
chmod 600 .env
```

### 4. 编译构建

```bash
cd interface
rm -rf build && mkdir build && cd build
cmake ..
make -j$(nproc)
```

### 5. 运行 AI 生成模块

```bash
cd interface/build

# 生成所有卡片
./chat_demo generate

# 查看审核状态
./chat_demo status

# 列出待审核卡片
./chat_demo list --status pending

# 发布审核通过的卡片
./chat_demo publish

# 查看统计信息
./chat_demo stats
```

### 6. 启动后端 API 服务

```bash
cd web

# 创建虚拟环境 (首次运行)
python3 -m venv venv
source venv/bin/activate

# 安装依赖 (首次运行)
pip install -r requirements.txt

# 启动服务
python3 -m uvicorn main:app --host 0.0.0.0 --port 8001 --reload
```

访问 API 文档: http://localhost:8001/docs

**API 端点:**
| 方法 | 路径 | 功能 |
|------|------|------|
| GET | `/chapters` | 获取所有章节及题目数 |
| GET | `/questions` | 查询题目列表 (支持分页) |
| GET | `/random` | 随机抽一题 |
| POST | `/check` | 提交答案判分 |
| POST | `/expand` | AI 扩题 (30-60秒) |

### 7. 启动前端界面

```bash
cd frontend

# 安装依赖 (首次运行)
npm install

# 开发模式
npm run dev

# 构建生产版本
npm run build
```

访问前端: http://localhost:5173

---

## 📖 使用指南

### 命令行参数

```
Usage: chat_demo <command> [options]

Commands:
  generate           批量生成所有知识点的卡片
  status             显示当前批次状态
  list               列出卡片 (支持 --status 筛选)
  publish            发布审核通过的卡片
  stats              显示统计信息
  review             更新卡片审核状态

Options:
  --file, -f FILE    指定输出文件 (默认: cards.json)
  --model MODEL      指定 AI 模型 (默认: deepseek-chat)
  --batch BATCH_ID   指定批次 ID
  --status STATUS    筛选状态 (pending/approved/rejected)
  --yes, -y          跳过确认提示
```

### 典型工作流

```bash
# 1. 生成卡片
./chat_demo generate
# → 输出: cards.json (50 张卡片)

# 2. 人工审核 (手动编辑 cards.json 的 review 字段)
vim cards.json

# 3. 查看审核状态
./chat_demo status
# → 显示: 5 approved, 45 pending

# 4. 发布
./chat_demo publish
# → 输出: published.json (仅包含 approved 卡片)

# 5. 统计
./chat_demo stats
```

---

## 🗄️ 数据格式

### cards.json 结构

```json
{
  "groups": [
    {
      "group_id": 1,
      "topic": "股票种类与标识",
      "pairs": [
        {
          "id": 1,
          "term": "普通股",
          "definition": "享有公司经营决策权、利润分配权等基本权利的股票...",
          "review": {
            "status": "approved",
            "reviewer": "alice",
            "reviewed_at": "2026-07-21T08:15:19",
            "notes": ""
          }
        }
      ]
    }
  ],
  "meta": {
    "batch_id": "20260721-075958-461",
    "model": "deepseek-chat",
    "total_groups": 10,
    "total_pairs": 50,
    "generated_at": "2026-07-30T15:16:38"
  }
}
```

### 审核状态说明

| 状态 | 说明 | 动作 |
|------|------|------|
| `pending` | 待审核 | 需要人工检查 |
| `approved` | 审核通过 | 可发布到生产 |
| `rejected` | 已拒绝 | 不发布 |
| `needs_revision` | 需要修改 | 返回修改 |

---

## 📚 知识点列表

系统内置 10 个证券从业资格考试核心知识点：

1. 股票种类与标识
2. 沪深北三大交易所
3. 股票交易规则
4. 债券基础
5. 基金类型
6. 金融衍生品
7. 技术分析指标
8. 基本面分析指标
9. 证券公司业务
10. 证券从业法规

每个知识点自动生成 5 张配对卡片（术语 ↔ 定义），共计 50 张。

---

## 🔧 配置说明

### 环境变量

| 变量 | 默认值 | 说明 |
|------|--------|------|
| `DEEPSEEK_API_KEY` | - | **必填**，API 密钥 |
| `DEEPSEEK_API_BASE` | `https://api.deepseek.com/v1` | API 端点 |
| `DEEPSEEK_MODEL` | `deepseek-chat` | 模型名称 |
| `CARD_BATCH_OUTPUT` | `cards.json` | 输出文件名 |
| `CARD_BATCH_RETRY` | `3` | 重试次数 |
| `CARD_BATCH_DELAY` | `1000` | 基础延迟 (ms) |

### 可选：支持其他 AI 提供商

修改 `provider.cpp` 中的 `ProviderConfig`，支持任意 OpenAI 兼容的 API：

```cpp
ProviderConfig config;
config.api_base = "https://api.deepseek.com/v1";
config.api_key = std::getenv("DEEPSEEK_API_KEY");
config.model = "deepseek-chat";
```

---

## 🐛 故障排查

### 常见错误

| 错误 | 原因 | 解决方法 |
|------|------|----------|
| `API key not found` | 未设置 API Key | `export DEEPSEEK_API_KEY=your-key` |
| `JSON parse error` | API 返回非 JSON | 启用重试或检查 API |
| `Network timeout` | 网络问题 | 增加 `CARD_BATCH_RETRY` 值 |
| `build failed` | 缺少依赖 | 安装依赖库 |
| `sqlite error` | 数据库损坏 | 删除 `questions.db` 重建 |

### 调试模式

```bash
# 启用详细日志
export CARD_BATCH_DEBUG=1
./chat_demo generate
```

---

## 📝 版本历史

### v3.2.0 (2026-08-08) - 真题导入 & Few-shot 扩题

**新功能：**
- ✅ **真题 PDF 解析工具** (`tools/parse_real_exam.py`)
  - 使用 pdfplumber 从中证协真题 PDF 提取文字
  - 自动识别题号、选项、答案、解析
  - 支持多种排版格式（`A. xxx` / `A．xxx` / `(A) xxx`）
  - 支持多种答案标记（`【答案】：C` / `【233网校答案】A`）
  - 按关键词自动分类到 10 个章节
  - 已成功导入 336 道真题（法律法规 78 + 金融基础 86 + 证券分析师 40 + 投资顾问 132）

**改进：**
- 🔧 **AI 扩题引入 Few-shot 机制**
  - 新增 `getRealExamQuestions()` 数据库查询函数，随机抽取同章节真题
  - AI 生成 prompt 中加入 3 道真题作为 few-shot 示例
  - 明确要求 AI 模仿真题风格、难度和出题角度
  - 生成题目质量显著提升：题干更具体、选项更简洁、解析更准确
- 🔧 数据库题目总数从 235 题增加到 571 题（真题 336 + AI 生成 235）

**文件变更：**
- 新增：`tools/parse_real_exam.py` - 真题 PDF 解析脚本
- 修改：`interface/db.h` / `interface/db.cpp` - 添加 `getRealExamQuestions` 函数
- 修改：`interface/expander.cpp` - prompt 中加入真题 few-shot 示例
- 修改：`.gitignore` - 排除 PDF 版权文件

**使用示例：**
```bash
# 1. 导入真题 PDF
cd tools
pip install pdfplumber
python3 parse_real_exam.py "2024H1-法律法规.pdf" --year 2024 --session 2024H1

# 2. AI 扩题（自动参考真题风格）
curl -X POST http://localhost:8001/expand \
  -H "Content-Type: application/json" \
  -d '{"chapter": "证券公司业务", "count": 5, "difficulty": "medium"}'
```

### v3.1.0 (2026-08-03) - AI 扩题功能

**新功能：**
- ✅ **AI 扩题模块** (`expander.h` / `expander.cpp`)
  - 支持动态生成新题目
  - 自动去重和质量检查
  - 难度级别选择 (easy/medium/hard/mixed)
- ✅ **POST /expand API**
  - 通过后端调用 C++ 扩题功能
  - 返回详细的扩题统计 (生成数、重复数、质量差数)
  - 支持超时保护 (5分钟)
- ✅ **前端重构**
  - 新增样式文件 `styles.css`
  - 优化组件结构
  - 支持跨域 API 调用

**改进：**
- 🔧 题目数量增加到 55 道
- 🔧 数据库字段扩展 (支持更多题目属性)
- 🔧 前端支持公网访问配置

**使用示例：**
```bash
# 通过 API 扩题
curl -X POST http://localhost:8001/expand \
  -H "Content-Type: application/json" \
  -d '{"chapter": "股票种类与标识", "count": 10, "difficulty": "medium"}'
```

### v3.0.0 (2026-07-30) - 全栈应用版本

**新增模块：**
- ✅ **后端 API 服务** (FastAPI)
  - 完整的 RESTful API 接口
  - SQLite 数据库查询
  - 随机抽题功能
  - 在线判分功能
- ✅ **前端答题界面** (Vue 3)
  - 交互式答题体验
  - 章节分类练习
  - 现代化 UI 设计

**新增文件：**
- `web/` - FastAPI 后端服务
- `frontend/` - Vue 3 前端应用
- `interface/view_db.sh` - 数据库查看脚本

**改进：**
- 🔗 完整的前后端集成
- 📚 50 道证券从业真题
- 🎯 支持在线练习和模拟考试

### v2.0.0 (2026-07-30) - 生产就绪版本

**新功能：**
- ✅ SQLite 数据库持久化支持
- ✅ 完整的审核工作流（pending → approved/rejected/needs_revision）
- ✅ 发布过滤功能（仅发布 approved 卡片）
- ✅ 断点续跑能力（checkpoint 机制）
- ✅ 指数退避重试策略
- ✅ 统计分析功能
- ✅ CLI 命令行界面

**改进：**
- 🔧 更好的错误处理和日志
- 🔧 JSON 自愈解析（处理 LLM 不稳定输出）
- 🔧 模块化代码架构
- 🔧 单元测试覆盖

### v1.0.0 (2026-07-20) - 初始版本

**功能：**
- ✅ 10 个知识点的批量生成
- ✅ AI API 集成
- ✅ JSON 输出格式
- ✅ 基础重试机制

---

## 📄 许可证

本项目基于 [MIT License](LICENSE) 开源。

---

## 🤝 贡献

欢迎提交 Issue 和 Pull Request！

1. Fork 本仓库
2. 创建功能分支 (`git checkout -b feature/AmazingFeature`)
3. 提交更改 (`git commit -m 'Add some AmazingFeature'`)
4. 推送到分支 (`git push origin feature/AmazingFeature`)
5. 创建 Pull Request

---

## 📮 联系方式

- GitHub: [wanhe-hash/card-batch-demo](https://github.com/wanhe-hash/card-batch-demo)
- Issue Tracker: [https://github.com/wanhe-hash/card-batch-demo/issues](https://github.com/wanhe-hash/card-batch-demo/issues)

---

## 🙏 致谢

- [DeepSeek](https://deepseek.com/) - 提供强大的 AI API
- [nlohmann/json](https://github.com/nlohmann/json) - C++ JSON 库
- [libcurl](https://curl.se/libcurl/) - HTTP 客户端库

---

Made with ❤️ and C++17
