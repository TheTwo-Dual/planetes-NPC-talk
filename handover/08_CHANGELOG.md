# 变更记录（归档）

## roadmap/p2-hybrid-forgetting — 前缀缓存优化 — 2026-12-17

设计循环：提取 CPU prefill 瓶颈 -> v1 独立 router -> 反思 -> v2 辅助 KV
context + 稳定 Prompt 前缀 -> 实现与验证。设计记录见 `docs/prefix-cache.md`。

- `ILlmEngine` 新增 `generateAuxiliary()`；`LlamaCppEngine` 用共享模型权重
  创建独立的 1024-token 辅助 context，`IntentClassifier` 和 `QueryRewriter`
  不再覆盖主对话的 `cachedPromptTokens_`。
- `Persona` 拆成 `formatStablePrompt()` 与 `formatStatePrompt()`；Prompt
  顺序改为安全头/静态人设/JSON 契约/动作契约/对话对象在前，好感度、意愿、
  人生记忆在后。人生记忆仍可按 query 排序，但不再打断静态前缀。
- `ContextTrace` 新增 `PersonaState` section，总数 20 -> 21。
- 新增 `tests/stage43_prefix_layout_test.cpp`：锁定 Prompt 顺序、状态/记忆
  位于契约与对话对象之后，并要求两次不同状态的 Prompt 公共前缀 >= 800
  字符。
- 更新 4 份 golden prompt；`stage37` 的 section 数改为 21。
- 真实模型实测（Index-1.9B，4 threads，n_ctx=4096）：
  - 普通多轮 `memory_facts`：主 KV 复用 386/387 -> 580/581 tokens；
    场景仍为 14/14 checks。
  - 工具多轮：辅助调用使用 `[KV] aux prefix cache hit`，主 KV 复用从 7
    tokens 提升到 580 tokens。
  - `low_affection` / `item_grant` 的失败检查与基线一致，未观察到重排导致
    的新增回归；`persona_boundary` 可复现通过。
- 验证：CTest 59/59，ASan/UBSan 59/59，场景 24/24 + 144/144，
  SFT 38 行 0 bad，`-Wall -Wextra -Wpedantic` 0 warnings。

## roadmap/p2-hybrid-forgetting — 2026-12-17

路线图 P2-2 + P2-4：同时落地混合检索和记忆压缩/遗忘。

- 新增 `include/TextSimilarity.h` / `src/TextSimilarity.cpp`：无模型、
  确定性的 hash CJK/ASCII n-gram embedding，加一小张概念别名表；
  提供 cosine、关键词/向量混合打分和 `matchReason`。
- `KnowledgeBase::search` 与 `MemoryBank::searchLayer` 从纯关键词候选改为
  “关键词 + 向量”并集，按 `0.65*keyword + 0.35*cosine` 排序；
  `Hit.score` 保持原始关键词分，新增 `keywordScore/semanticScore/
  hybridScore/matchReason`，排序仍可解释。
- `MemoryBank::search` 在分层排序后叠加 layer/emotional/importance boost；
  cold 低置信度回退同时识别强关键词和强向量命中。
- `MemoryBank::ForgettingPolicy`：可配置 cold 容量、低重要性阈值和
  importance/emotional/recency 权重；低重要性事件跳过 warm 直接淡入 cold；
  cold 溢出按 retention score 淘汰最低者，并累计 `forgottenCount()`。
- 新增 `tests/stage42_roadmap_p2_test.cpp`：覆盖 embedding 稳定性、
  跨语言概念别名、知识库精确/语义/混合命中、记忆语义召回、
  高重要性保留、低重要性遗忘和 cold 容量淘汰。
- `DebugCommands /memory compress` 输出累计遗忘数量。
- `scenario_eval` 的失败详情改为按 UTF-8 边界截断，避免真实模型的长
  Prompt 在 JSON 报告中产生非法字节。
- 验证：CTest 58/58，ASan/UBSan 58/58，场景 24/24 + 144/144，
  SFT 38 行 0 bad，`-Wall -Wextra -Wpedantic` 0 warnings。

## framework/p2-context-budget — 2026-12-17

框架升级 P2：把 `hardCap` 的全局兜底从固定 if/else 顺序改成按
`ContextPriority` 裁剪，保证预算真正生效，同时优先保留玩家输入。

- `PromptBuilder` 全局兜底按 Low -> Normal -> High -> Hard 逐段裁剪；
  同级内先处理排在前面的 section。
- 列表型 section（lore、references、memory、fact、relationship、
  history summary、persona 字段）按整行丢弃，避免留下半截条目。
- 单行 section 预算低于 8 token 时直接丢弃，避免出现 `【当…` 这种无意义片段；
  `UserInput` 例外，始终保留并允许截断。
- 新增 `include/ContextTrace.h::contextPriorityRank()` 作为优先级排序锚点。
- 新增 `tests/stage41_priority_budget_test.cpp`：验证优先级顺序、低优先级
  先被裁剪、用户输入不接收 global trim、Prompt 不超预算。
- `stage37` 更新为允许 references 被整段丢弃；`hard_cap` golden 更新为
  预算内版本（Documented P2 behavior change）。
- 验证：CTest 57/57，ASan/UBSan 57/57，场景 24/24 + 144/144，
  SFT 38 行 0 bad，默认构建 0 warnings。

## framework/p1-context-assembler — 2026-12-17

框架升级 P1：把 Prompt 拼装收口到 `ContextAssembler`，并补齐可观测性、
回归测试和文件版本头。Prompt 字节保持不变。

- 新增 `include/ContextAssembler.h` / `src/ContextAssembler.cpp`：
  `ContextBlock` 声明分区，`renderSystemBlocks()` 负责空块/前缀/后缀，
  `assemble()` 负责 ChatML 包络、JSON reminder 和首轮 few-shot。
- `PromptBuilder::buildChatMl` 改为声明 18 个 typed system block，再交给
  `ContextAssembler`；persona/partner 即使为空也保留换行。
- 新增 `tests/stage38_golden_prompt_test.cpp` 和 `testdata/golden/`：
  full、chitchat、emote、no_history_json、empty_persona、hard_cap
  六份 golden prompt 逐字节比较。
- 新增 `contextTraceToJson()`；`scenario_eval --json-report` 每个 turn
  写入 `contextTrace`。
- 新增 `DebugCommands /context [json]`；`ResponseGenerator::lastContextTrace()`
  转发内部 builder 的 trace。
- `SchemaVersions.h` 增加 `#schema=<name>.v<n>` 头、`parseHeader`/`accepts`；
  Persona、Persona state、MemoryBank、memory layer、MemoryFacts、
  RelationshipBook、schedule 的新写入都带头。
- 新增 `tests/stage39_schema_migration_test.cpp`：旧文件加载、头写入、重载、
  未来版本拒绝。
- 新增 `tests/stage40_context_assembler_test.cpp`：typed block、ChatML、
  JSON 规则、trace 文本/JSON、`/context`。
- 验证：CTest 56/56，ASan/UBSan 56/56，场景 24/24 + 144/144，
  SFT 38 行 0 bad，默认构建 0 warnings。

## framework/p0-context-trace — 2026-12-17

框架升级 P0：只增加可观测性和 schema 锚点，不改变 Prompt 输出。

- 新增 `include/ContextTrace.h`：按 section 记录 `kind`、`priority`、
  `source`、`rawTokens`/`finalTokens`、`rawLines`/`finalLines`、
  `included` 和 `trimReason`。
- `PromptBuilder::lastContextTrace()` 暴露最近一次拼装的 trace；覆盖
  safety、persona、life memory、JSON/emote、scene、profile、emotion、
  summary、lore、relationship、fact、memory、tool、references、history、
  input 共 20 个 section（后续新增 PersonaState，当前为 21 个）。
- 新增 `include/SchemaVersions.h`：persona v1、memory event layers v2、
  facts v1、relationship ledger v1、context trace v1。
- 新增 `tests/stage37_p0_contract_test.cpp`：覆盖 schema 常量、空/禁用
  原因、输入截断、参考资料裁剪和 token 总数。
- 修复 `LlamaCppEngine` 在 `EDAI_ENABLE_LLAMA=OFF` 下的未使用 grammar
  警告，`-Wall -Wextra -Wpedantic` 构建回到 0 warnings。
- 验证：CTest 53/53，ASan/UBSan 53/53，场景 24/24 + 144/144，
  SFT 38 行 0 bad；`stage4` 等 Prompt 输出与 P0 前构建逐字节一致。

## hardening/p0-p1 — 2026-12-17

基于 `v0.2.0-handover`（`b741eb5`）的硬化分支。

- Prompt 注入边界：工具参数、`state`、知识/关系/事实块统一中和。
- 安全顺序：缓存命中先重检；被拦截输入不再写入长期记忆。
- 持久化：`AtomicFile` 临时文件 + `fsync` + `rename`。
- 并发：CLI 对 `data/saves/<role>.lock` 加非阻塞排他锁。
- 可观测性：`GenerateResult::persistenceDegraded` 上报记忆写回失败。
- 上限：缓存加载、cold 层、事实层增加硬上限。
- 测试：新增 `stage34_prompt_injection_test`、`stage35_file_lock_test`、
  `stage36_persistence_health_test`；CTest 52/52，ASan/UBSan 52/52。

## v0.2.0 — 2026-12-17

交接基线：`ad21a21`（Merge PR #1: Release v0.2.0）  
功能提交：`e5acd88`（Harden dialogue pipeline and unify NPC JSON contract）  
版本提交：`98cf3d0`（Release v0.2.0）

### 对话管线与安全

- 输入长度改为 UTF-8 字符计数，中文不再按字节误判超长。
- 统一 ChatML 特殊 token 中和：
  - `InputValidator`
  - `PromptBuilder`
  - `IntentClassifier`
  - `DialogueMemory`
  - `MemoryBank`
  - `MemoryFacts`
  - `RelationshipBook`
- JSON `state` 回写 `PromptBuilder`，下一轮 Prompt 能看到状态变化。
- 中文 NPC speaker ID 保留，不再被 ASCII role 规则丢掉。
- assistant 侧关系事件记录：NPC 拒绝/道歉也会影响关系账本。
- 记忆字段统一清洗，避免 `|`/换行/ChatML 破坏行式存储。

### JSON 契约

- 新增 `planetes.npc.v1` 规范标识。
- 新增权威 schema：
  - `schemas/planetes.npc.v1.schema.json`
- 新增兼容视图：
  - `schemas/npc_reply.schema.json`
  - `schemas/intent.schema.json`
- 新增 `docs/json-contract.md`。
- 新增 `tools/validate_sft.py`，无第三方依赖。
- 字段顺序固定：`action, dialogue, emotion, state`。
- `state` 规范键：`gameTime/npcLocation/npcState/playerState/weather/lastEvent`。
- 工具意图独立：`NONE/search_memory/add_item/start_quest`。

### 记忆与关系

- 事件记忆保存 `eventType/location/gameTime/importance/speakerId/appearanceID`。
- hot/warm/cold 统一检索，IDF + importance + layer boost。
- 事实层支持来源、状态、置信度、传闻 provenance。
- 关系账本按对象记录 trust/debt/grudge。
- 日程、旁听、多跳传闻、显式关系事件已落地。
- 人生记忆 `life_memory` 注入 Prompt。

### 测试与评测

- CTest：49 个用例。
- 场景：24 个 `.scn`，144 个检查。
- SFT：38 行（32 dialogue / 6 intent），校验 0 bad。
- 新增/加强：
  - 事实抽取/状态/冲突
  - 关系账本/assistant 侧
  - 日程/旁听/传闻
  - JSON 输出/缓存重解析/state 同步
  - 跨层记忆/摘要/缓存失效

### 工程

- 项目版本从 `0.1.0` 升到 `0.2.0`。
- 新增/更新交接文档与归档。
- `legacy_extract` 仍保留原始归档代码，默认不编译。

### 发布说明

- PR #1：`https://github.com/TheTwo-Dual/planetes-NPC-talk/pull/1`
- 合并提交：`ad21a21`
- 原 `v0.2.0` release tag 指向 `release/v0.2.0` 的 `98cf3d0`。
- 交接版本使用新的 handover tag/release 指向交接提交，避免移动旧 tag。

## v0.1.0 — 初始版本

- 原始可构建 MVP。
- Qwen2.5-0.5B/1.5B GGUF 支持（可选）。
- Mock 引擎。
- 基础人设、知识库、世界书、短期记忆。
- 早期 JSON 输出/动作描写。
- 详细历史见 `Hello1.txt`、`jieidian1.txt` 和 Git 历史。
