# Card Batch Demo - 证券考题批量生成系统

![License](https://img.shields.io/badge/license-MIT-blue.svg)
![C++](https://img.shields.io/badge/C%2B%2B-17-green.svg)
![Build](https://img.shields.io/badge/build-CMake-orange.svg)

一个基于 C++ 的证券从业资格考试题目批量生成系统，使用 LLM (Large Language Model) 自动生成学习卡片，支持人工审核和发布流程。

---

## ✨ 特性

- **批量生成**：10 个固定知识点，每个生成 5 对配对卡片 = 50 张金融术语卡片
- **AI 驱动**：使用 DeepSeek LLM API 智能生成专业内容
- **严格 JSON**：`response_format: json_object` + 自愈解析，处理不稳定的 API 响应
- **指数退避重试**：默认 3 次重试 (1s → 2s → 4s)，应对网络抖动
- **断点续跑**：cards.json 既是结果也是 checkpoint，崩溃后自动跳过已完成的
- **审核流程**：支持 `pending / approved / rejected / needs_revision` 四种状态
- **发布过滤**：只将审核通过 (approved) 的卡片发布到生产环境
- **SQLite 存储**：题目持久化到本地数据库，支持统计分析
- **环境变量配置**：API Key 通过环境变量注入，安全且灵活

---

## 🚀 技术栈

| 组件 | 技术 | 用途 |
|------|------|------|
| 语言 | C++17 | 核心逻辑 |
| HTTP 客户端 | libcurl | API 请求 |
| JSON 处理 | nlohmann/json | 数据序列化 |
| 数据库 | SQLite3 | 题目持久化 |
| 构建 | CMake | 编译管理 |
| AI API | DeepSeek | 内容生成 |

---

## 📁 项目结构

```
card-batch-demo/
├── interface/                    # 主代码目录
│   ├── CMakeLists.txt            # CMake 构建配置
│   ├── README.md                 # 详细文档
│   ├── test.cpp                  # 主程序入口 & CLI
│   ├── provider.h / provider.cpp       # AI API 提供商配置
│   ├── knowledge_points.h / .cpp       # 知识点定义
│   ├── batch_meta.h / batch_meta.cpp   # 批次元数据管理
│   ├── retry.h / retry.cpp             # 重试策略
│   ├── checkpoint.h / checkpoint.cpp   # 断点续跑
│   ├── review.h / review.cpp           # 审核流程
│   ├── publish.h / publish.cpp         # 发布流程
│   ├── db.h / db.cpp                   # SQLite 数据库操作
│   └── build/                     # 构建输出目录 (gitignore)
│       ├── cards.json            # 生成的卡片数据
│       ├── published.json        # 已发布的卡片
│       ├── questions.db          # SQLite 数据库
│       └── chat_demo             # 可执行文件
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

### 5. 运行

```bash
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
