# Planetes NPC Dialogue Backend — 交接入口

本目录是 `planetes-NPC-talk` 的交接/归档入口。  
整理时间：2026-12-17  
交接基线：`main` @ `ad21a21`（Merge PR #1: Release v0.2.0）  
项目版本：`0.2.0`

> 这份交接面向“接手继续开发的人”，不是玩家文档。  
> 先读本文件，再按顺序读 `handover/` 下的文档。

## 30 秒结论

这是一个 **可构建、可运行、可测试的 C++17 NPC 对话后端 Alpha**。

已经打通：

- 10 步对话管线
- Mock 引擎（无 GGUF 也能跑）
- 人设、好感度、对话意愿
- 知识库、世界书、Prompt 预算
- 关键词 + 本地向量混合检索、重要性感知的记忆压缩/遗忘
- 短期对话记忆 + 长期 hot/warm/cold 事件记忆
- 结构化事实记忆
- 关系账本（信任/人情债/恩怨）
- NPC 对 NPC、日程、旁听、传闻传播
- `planetes.npc.v1` JSON 输出契约
- 场景级 eval 与 SFT 导出/校验

还没有完成：

- 真实 Qwen GGUF 的质量/延迟验收
- HTTP / 游戏引擎接口
- 多进程并发安全的记忆存储
- 真实神经 embedding / 外部向量库
- CI、安装包、发行包

一句话：**可以继续集成开发，但不要直接当成生产服务上线。**

## 交接文档

| 文件 | 内容 |
| --- | --- |
| [`handover/01_PROJECT_STATUS.txt`](handover/01_PROJECT_STATUS.txt) | 项目现状、完成度、限制、总体判断 |
| [`handover/02_ARCHITECTURE.md`](handover/02_ARCHITECTURE.md) | 架构、数据流、模块边界、运行模式 |
| [`handover/03_CODE_REVIEW.md`](handover/03_CODE_REVIEW.md) | 完整代码审查结果、问题分级、修复建议 |
| [`handover/04_OPERATIONS.md`](handover/04_OPERATIONS.md) | 构建、运行、测试、排障、集成注意事项 |
| [`handover/05_DATA_AND_MEMORY.md`](handover/05_DATA_AND_MEMORY.md) | 记忆文件、JSON 契约、SFT 数据格式 |
| [`handover/06_ROADMAP.md`](handover/06_ROADMAP.md) | 后续优先级、验收标准、风险 |
| [`handover/07_FILE_INDEX.md`](handover/07_FILE_INDEX.md) | 目录/模块/测试/场景索引 |
| [`handover/08_CHANGELOG.md`](handover/08_CHANGELOG.md) | v0.1.0 → v0.2.0 变更记录 |
| [`handover/09_HANDOVER_CHECKLIST.md`](handover/09_HANDOVER_CHECKLIST.md) | 接手检查清单、未完成项、签字项 |
| [`handover/MANIFEST.txt`](handover/MANIFEST.txt) | 交接基线、文件清单、校验和、验证记录 |

## 接手后的前 30 分钟

```bash
# 1. 构建（无 llama.cpp）
cmake -B build_linux -DEDAI_ENABLE_LLAMA=OFF
cmake --build build_linux -j4

# 2. 跑 Mock
EDAI_LLM_MOCK=1 ./build_linux/edai

# 3. 跑测试
ctest --test-dir build_linux --output-on-failure

# 4. 跑场景 eval
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios

# 5. 导出并校验 SFT
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios \
  --sft-jsonl /tmp/planetes_sft.jsonl

python3 tools/validate_sft.py /tmp/planetes_sft.jsonl
```

## 当前验证结果

在交接基线上重新执行：

| 项目 | 结果 |
| --- | --- |
| CTest（58 个用例） | **58 / 58 passed** |
| ASan + UBSan（58 个用例） | **58 / 58 passed** |
| 场景 eval（24 个 `.scn`） | **24 / 24 scenarios, 144 / 144 checks passed** |
| SFT 校验 | **38 rows, bad 0** |
| 默认构建源码编译警告 | 0 个（`-Wall -Wextra -Wpedantic`） |
| 真实 GGUF 推理 | **未验收**（当前环境没有做真实模型评测） |

## 先看这三个风险

1. **Prompt 注入边界已收紧，但仍需真实模型验证**
   工具参数、`state`、外部知识块在进入 Prompt 前统一中和；缓存命中也会重检。
   回归测试见 `tests/stage34_prompt_injection_test.cpp`。详见 R-01。

2. **记忆文件已原子写，CLI 已加单写者锁**
   临时文件 + `fsync` + `rename` 已覆盖 `MemoryBank`、`MemoryFacts`、
   `RelationshipBook`、`Persona`、`UserProfile`、`Lorebook` 和缓存。
   `edai` 启动时对 `data/saves/<role>.lock` 加非阻塞排他锁，第二个进程
   会直接退出。直接链接库的调用方仍需自己持锁。详见 R-02。

3. **缓存加载已有上限，但真实模型质量仍未验收**
   `count/keyLen/valueLen` 都有上限，损坏文件会被拒绝。详见 R-03。

## 版本与发布

- `v0.2.0` 是当前源码版本号；`v0.3.0-hardening` 是硬化发布标签。
- `framework/p0-context-trace` 分支落地 P0：context trace + schema 版本，
  Prompt 输出保持不变。
- `framework/p1-context-assembler` 分支落地 P1：`ContextAssembler` 接管
  ChatML 拼装，增加 golden prompt 回归、`/context` 调试命令、场景报告
  context trace，以及 persona/memory 文件的 schema 头与迁移测试。
- `framework/p2-context-budget` 分支落地 P2：全局兜底改为按
  `ContextPriority`（Low -> Normal -> High -> Hard）裁剪；列表整行丢弃，
  极短片段直接丢弃，`UserInput` 不会被丢弃；新增 `stage41` 回归，
  并更新 `hard_cap` golden 为预算内版本。
- PR #1 已合并到 `main`，合并提交 `ad21a21`。
- 原有 `v0.2.0` release tag 指向 `release/v0.2.0` 的 `98cf3d0`；
  交接版本会以新的 tag/release 指向 `main` 的交接提交，避免移动旧 tag。
- 交接文档压缩包随交接 release 上传。

## 交接原则

- 先保证 Mock 全绿，再谈真实模型效果。
- 先保证记忆/状态可回放，再谈“更聪明”。
- 先保证单写者/单进程安全，再谈并发。
- 任何 Prompt 注入面的修复，都要同时加回归测试。
