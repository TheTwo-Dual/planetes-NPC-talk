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
- 向量/语义检索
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
| CTest（49 个用例，等价执行） | **49 / 49 passed** |
| ASan + UBSan（49 个用例） | **49 / 49 passed** |
| 场景 eval（24 个 `.scn`） | **24 / 24 scenarios, 144 / 144 checks passed** |
| SFT 校验 | **38 rows, bad 0** |
| 默认构建源码编译警告 | 1 个（`MemoryFacts.cpp` 未使用变量） |
| 真实 GGUF 推理 | **未验收**（当前环境没有做真实模型评测） |

## 先看这三个风险

1. **模型生成内容仍可能污染 Prompt**
   用户输入已经做了 ChatML 中和，但模型生成的工具参数和 `state` 值进入
   Prompt 前的边界还需要再收紧。详见 `03_CODE_REVIEW.md` 的 R-01。

2. **记忆文件是“单机文本 + 整文件重写”**
   没有锁、没有事务、没有原子 rename；多进程或崩溃场景可能损坏。
   详见 `03_CODE_REVIEW.md` 的 R-02。

3. **缓存文件加载没有长度上限**
   `cache.dat` 损坏或被替换时，`IntelligentCache::loadFromFile` 可能分配异常大的内存。
   详见 `03_CODE_REVIEW.md` 的 R-03。

## 版本与发布

- `v0.2.0` 是当前代码版本。
- PR #1 已合并到 `main`，合并提交 `ad21a21`。
- 原有 `v0.2.0` release tag 指向 `release/v0.2.0` 的 `98cf3d0`；
  交接版本会以新的 tag/release 指向 `main` 的交接提交，避免移动旧 tag。
- 交接文档压缩包随交接 release 上传。

## 交接原则

- 先保证 Mock 全绿，再谈真实模型效果。
- 先保证记忆/状态可回放，再谈“更聪明”。
- 先保证单写者/单进程安全，再谈并发。
- 任何 Prompt 注入面的修复，都要同时加回归测试。
