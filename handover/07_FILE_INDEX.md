# 文件与模块索引

基线：`main` @ `ad21a21`（v0.2.0）

## 1. 顶层目录

```text
CMakeLists.txt          构建、库、可执行文件、测试注册
README.md               项目说明、构建/运行/JSON 契约/场景 eval
AGENTS.md               仓库约定、架构不变量、测试说明
HANDOVER.md             交接入口
docs/                   设计文档
schemas/                JSON Schema
include/                公共头文件
src/                    实现
tests/                  CTest 用例
testdata/               测试数据、场景、知识库样本
tools/                  scenario_eval CLI、SFT 校验器
training/               QLoRA / LoRA 合并 / GGUF 转换
platform/               Linux/Windows 平台层
data/                   示例人设、世界书、知识库、玩家画像
legacy/                 原始归档说明
models/                 模型目录（.gitkeep，GGUF 被忽略）
```

## 2. 核心头文件

| 文件 | 作用 |
| --- | --- |
| `include/ResponseGenerator.h` | 10 步管线、GenerateResult、模式 |
| `include/PromptBuilder.h` | 分区预算、记忆/事实/关系注入、context trace |
| `include/ContextAssembler.h` | typed block -> ChatML 包络、JSON reminder、few-shot |
| `include/ContextTrace.h` | 分段 token/来源/裁剪原因 trace、文本/JSON |
| `include/SchemaVersions.h` | persona/memory/facts/relationship/schedule/trace 版本与头 |
| `include/InputValidator.h` | 输入校验、安全、ChatML 中和 |
| `include/Tokenizer.h` | CJK/ASCII tokenization、UTF-8 拆分 |
| `include/TextSimilarity.h` | 本地 hash embedding、概念别名、混合打分 |
| `include/Persona.h` | 人设、好感度、意愿、状态、人生记忆 |
| `include/DialogueMemory.h` | 短期窗口/摘要 |
| `include/MemoryBank.h` | 事件层、日程、旁听、传闻、统一入口 |
| `include/MemoryFacts.h` | 结构化事实、规则抽取、状态/来源 |
| `include/RelationshipBook.h` | trust/debt/grudge 账本 |
| `include/KnowledgeBase.h` | 分层知识库/倒排索引 |
| `include/Lorebook.h` | 世界书 |
| `include/IntelligentCache.h` | 原始回复缓存 |
| `include/JsonReply.h` | `planetes.npc.v1` 解析/渲染 |
| `include/StateParser.h` | 自由文本 JSON 状态块兼容 |
| `include/ActionParser.h` | 工具 JSON 解析 |
| `include/IntentClassifier.h` | 工具意图分类 |
| `include/QueryRewriter.h` | 检索关键词改写 |
| `include/MemorySummarizer.h` | 温/冷记忆摘要 |
| `include/ScenarioEval.h` | 场景加载/执行/断言 |
| `include/DebugCommands.h` | REPL 调试命令 |
| `include/FeatureFlags.h` | 环境开关 |
| `include/FileLock.h` | CLI 单写者文件锁 |
| `include/AtomicFile.h` | 临时文件 + fsync + rename 原子写 |
| `include/GameContext.h` | 游戏状态快照 |
| `include/ILlmEngine.h` | 引擎抽象 |
| `include/MockLlmEngine.h` | Mock 引擎 |
| `include/LlamaCppEngine.h` | 可选 llama.cpp 后端 |
| `include/LlmConfig.h` | 模型/上下文配置 |
| `include/Entity.h` | 对话对象 |
| `include/UserProfile.h` | 玩家画像 |
| `include/SentimentAnalyzer.h` | 情绪关键词 |
| `include/platform/Platform.h` | 平台抽象 |
| `include/EnhancedDialogueAI.h` | 原始归档头文件（不参与默认构建） |

## 3. 核心实现

| 文件 | 作用 |
| --- | --- |
| `src/ResponseGenerator.cpp` | 管线、缓存、工具、JSON 后处理、写回 |
| `src/PromptBuilder.cpp` | 分区声明、预算、裁剪 |
| `src/ContextAssembler.cpp` | ChatML 渲染、JSON reminder、few-shot |
| `src/InputValidator.cpp` | UTF-8 长度、控制字符、ChatML、黑名单 |
| `src/Tokenizer.cpp` | CJK unigram/bigram、ASCII 词 |
| `src/TextSimilarity.cpp` | hash n-gram embedding、cosine、keyword/vector 混合 |
| `src/Persona.cpp` | persona 加载/保存、状态、意愿、格式化 |
| `src/DialogueMemory.cpp` | 窗口、摘要、ChatML 历史 |
| `src/MemoryBank.cpp` | 事件层、检索、压缩、日程、传闻 |
| `src/MemoryFacts.cpp` | 事实存储、抽取、排序、Prompt 格式化 |
| `src/RelationshipBook.cpp` | 关系更新、持久化、Prompt 格式化 |
| `src/KnowledgeBase.cpp` | 文件加载、索引、检索 |
| `src/Lorebook.cpp` | 世界书匹配 |
| `src/IntelligentCache.cpp` | LRU + 文件持久化 |
| `src/JsonReply.cpp` | JSON 解析、转义、规范化 |
| `src/StateParser.cpp` | 状态块解析/合并 |
| `src/ActionParser.cpp` | 工具字段提取 |
| `src/IntentClassifier.cpp` | 意图 Prompt/解析 |
| `src/QueryRewriter.cpp` | 关键词改写 |
| `src/MemorySummarizer.cpp` | 摘要 Prompt/清洗 |
| `src/ScenarioEval.cpp` | `.scn` 加载、多轮执行、断言 |
| `src/DebugCommands.cpp` | REPL 命令实现 |
| `src/FeatureFlags.cpp` | 环境变量解析 |
| `src/GameContext.cpp` | 状态字段/描述/JSON |
| `src/MockLlmEngine.cpp` | 确定性 Mock |
| `src/LlamaCppEngine.cpp` | llama.cpp 适配 |
| `src/LlmConfig.cpp` | 环境配置 |
| `src/SentimentAnalyzer.cpp` | 情绪词表 |
| `src/UserProfile.cpp` | 玩家画像 |
| `src/main.cpp` | REPL 装配 |
| `platform/linux/PlatformLinux.cpp` | Linux 控制台/内存 |
| `platform/win/PlatformWin.cpp` | Windows 控制台/内存 |
| `src/EnhancedDialogueAI.cpp` | 原始归档实现（不可编译，排除） |

## 4. 测试

58 个测试源文件，59 个 CTest 用例（`scenario_eval_test` 是第 59 个）。

主要覆盖：

- `stage1_input_validator_test`：UTF-8 长度、控制字符、ChatML、安全。
- `stage1_tokenizer_test`：CJK/ASCII 分词。
- `stage2_knowledgebase_test`：知识库加载/检索。
- `stage6_*`：短期记忆、画像、情绪、缓存、Prompt 集成。
- `stage8_*`：人设、世界书、persona-lore。
- `stage9_*`：MemoryBank、记忆工具。
- `stage10_*`：状态工具、自动记忆。
- `stage11_*`：调试开关。
- `stage12_*`：分层知识库。
- `stage13_*`：人设字段。
- `stage14_15_*`：自我认知/边界。
- `stage15_*`：记忆层级。
- `stage16_*`：记忆扭曲/认错人。
- `stage17_*`：GameContext。
- `stage18_*`：安全顺序。
- `stage19_*`：自动结束。
- `stage20_*`：查询改写。
- `stage21_*`：LLM 摘要。
- `stage22_*`：动作/神态。
- `stage23_*`：性能/token 缓存。
- `stage25_*`：token 预算/工具。
- `stage26_*`：JSON 输出契约/state/缓存重解析。
- `stage27_*`：跨层记忆/摘要/缓存失效。
- `stage28_*`：事件元数据/多轮 eval。
- `stage29_*`：事实抽取/状态/Prompt。
- `stage30_*`：关系账本/事实 supersede。
- `stage31_*`：NPC 对 NPC/日程/旁听/持久化。
- `stage32_*`：日程触发/传闻多跳/来源。
- `stage33_*`：显式关系事件。
- `stage34_*`：Prompt 注入边界/缓存重检。
- `stage35_*`：跨进程文件锁。
- `stage36_*`：持久化写失败/降级上报。
- `stage37_*`：P0 schema 常量/context trace/裁剪原因。
- `stage38_*`：6 份 golden prompt 逐字节回归。
- `stage39_*`：persona/memory/layer/facts/relationship/schedule 迁移。
- `stage40_*`：ContextAssembler、trace JSON、`/context`。
- `stage41_*`：ContextPriority 全局裁剪顺序与预算上限。
- `stage42_*`：混合检索、语义召回、重要性遗忘与 cold 容量淘汰。
- `scenario_eval_test`：24 个场景 + JSON 报告 `contextTrace` 检查。
- `17_2_*`、`17_5_*`、`17_6_*`、`24_*`：工具/路由/后处理/状态解析/性能阶段测试。

## 5. 场景

`testdata/scenarios/*.scn` 共 24 个：

```text
affection_gift
forge_promise
item_grant
life_memory
lore_gods_mayor
lore_high_affection_smith
lore_low_affection_farmer
lore_magic_mayor
lore_memory_ruins_mayor
lore_quest_plow
lore_races_smith
lore_ruins_farmer
lore_stone_mayor
lore_stranger_smith
lore_sun_farmer
lore_tax_farmer
low_affection
malformed_json
memory_facts
memory_tool
mock_memory_recall
persona_boundary
quest_chain
relationship
```

场景目录还有 3 个场景专用 persona：

```text
farmer.txt
mayor.txt
smith.txt
```

## 6. Schema 与工具

| 文件 | 作用 |
| --- | --- |
| `schemas/planetes.npc.v1.schema.json` | 权威 JSON Schema |
| `schemas/npc_reply.schema.json` | 兼容视图（$ref） |
| `schemas/intent.schema.json` | 兼容视图（$ref） |
| `tools/scenario_eval.cpp` | 场景 CLI |
| `tools/validate_sft.py` | SFT JSONL 校验（无第三方依赖） |
| `docs/json-contract.md` | JSON 契约完整说明 |
| `docs/character-memory.md` | 角色记忆设计 |
| `docs/prefix-cache.md` | CPU prefill 瓶颈、辅助 KV context 与稳定前缀设计 |

## 7. 训练

| 文件 | 作用 |
| --- | --- |
| `training/README.md` | 数据导出、0.5B/1.5B QLoRA、合并、GGUF、评测 |
| `training/train_qlora.py` | QLoRA 训练，prompt mask，按场景切分 |
| `training/merge_lora.py` | LoRA 合并 |
| `training/requirements.txt` | torch/transformers/peft 等 |

当前数据量（24 场景 / 38 行）只适合验证流程，不适合正式训练。

## 8. 归档/历史文件

| 文件 | 说明 |
| --- | --- |
| `src/EnhancedDialogueAI.cpp` | 原始 Word 拆出的归档实现，`legacy_extract` 目标，默认不编译 |
| `include/EnhancedDialogueAI.h` | 同上 |
| `legacy/EXTRACT_NOTE.txt` | 原始拆分说明 |
| `Hello1.txt` | 早期工程说明书/节点记录 |
| `jieidian1.txt` | 早期节点纪要 |
| `ifndef ENHANCED.docx` | 原始文档 |
| `VERIFY_LOCAL.md` | 本地真机验证清单 |

这些不是当前运行路径的一部分。接手时不要从 `EnhancedDialogueAI.cpp`
开始读；先读 `ResponseGenerator`、`PromptBuilder`、`MemoryBank`。

## 9. 被忽略的运行产物

`.gitignore` 覆盖：

```text
build_*/
build/
cmake-build-*/
models/*.gguf
cache.dat
memory_bank_*.txt
memory_facts_*.txt
relationship_*.txt
schedule_*.txt
data/saves/
data/user_profile.txt
testdata/stage26/ ... testdata/stage40/
testdata/golden/
testdata/scenario_eval/
third_party/llama.cpp/
*.o *.a *.obj *.lib *.exe
```

交接包不应包含这些；需要时由新环境重建/重新生成。
