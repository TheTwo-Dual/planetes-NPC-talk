# 架构说明

基线：`main` @ `ad21a21`（v0.2.0）  
相关文档：[`../README.md`](../README.md)、[`../docs/character-memory.md`](../docs/character-memory.md)、[`../docs/json-contract.md`](../docs/json-contract.md)

## 1. 系统定位

这个仓库是《Planetes》的 NPC 对话后端内核，不是完整游戏服务器。

当前有三种使用方式：

1. **REPL 可执行文件**：`edai`
   - 读 `data/personas/*.txt`
   - 加载知识库、世界书、记忆
   - 用 Mock 或 llama.cpp 生成回复
   - 适合本地调试和手工验收

2. **场景评测 CLI**：`scenario_eval`
   - 读 `testdata/scenarios/*.scn`
   - 用 Mock 或真实 GGUF 跑多轮
   - 输出通过/失败、JSON 报告、SFT JSONL

3. **静态库 / C++ 接口**
   - `ResponseGenerator`、`MemoryBank`、`PromptBuilder`、`Persona` 等
   - 可以链接进游戏宿主或新的服务层
   - 但当前没有 HTTP/IPC 适配层

游戏宿主应该负责：

- 时钟、场景、任务、物品、战斗等权威状态
- 何时触发 NPC 对话
- 存档/读档的事务边界
- 多 NPC/多玩家的调度

后端负责：

- 输入清洗
- Prompt 拼装
- 模型调用
- 输出解析/渲染
- 角色记忆、事实、关系
- 对话级评测

## 2. 运行时数据流

```text
游戏宿主 / REPL
      |
      | user input + GameContext + hits
      v
+-----------------------------+
| ResponseGenerator            |
| generateWithContext          |
+-----------------------------+
  1 InputValidator
  2 IntelligentCache
  3 Jailbreak / security
  4 Persona / willingness
  5 Knowledge retrieval
  6 Memory retrieval
  7 PromptBuilder.buildChatMl
  8 ILlmEngine.generateStream
  9 Tool interception / post-process
 10 Memory writeback
      |
      +--> PromptBuilder / MemoryBank / Persona
      |
      v
GenerateResult
  text / displayText / canonicalJson
  emoteAction / emoteDialogue
  jsonParsed / jsonError
  tool flags / prompt / rawModelText
```

关键点：

- 管线顺序由 C++ 固定，模型不能决定先检索还是先写记忆。
- 缓存发生在模型调用之前；缓存 key 包含 flags、GameContext、人设意愿、
  知识命中、记忆 revision、最近对话和对话对象。
- 安全拦截、拒绝对话、输入校验失败不会进入正常模型生成。
- JSON 解析失败不视为引擎失败，回退为自由文本清洗。
- 记忆写回在回复成功后执行；`ResponseGenerator` 内部完成，REPL 只维护
  短期 `DialogueMemory`，避免重复写长期记忆。

## 3. 模块边界

### 输入与 Prompt

| 模块 | 职责 |
| --- | --- |
| `InputValidator` | UTF-8 字符长度、控制字符、ChatML 中和、越狱黑名单 |
| `Tokenizer` | CJK 单字/二元组、ASCII 词、UTF-8 拆分 |
| `TextSimilarity` | 无模型 hash n-gram embedding、概念别名、关键词/向量混合打分 |
| `PromptBuilder` | 分区预算、模块裁剪、记忆/事实/关系注入 |
| `ContextAssembler` | typed block -> ChatML 包络、JSON reminder、首轮 few-shot |
| `ContextTrace` | 分段记录 token、来源、优先级、裁剪原因；文本/JSON 输出 |
| `SchemaVersions` | persona/memory/facts/relationship/schedule/trace 版本与 `#schema=` 头 |
| `LlmConfig` | 环境变量、模型路径、nCtx/nPredict、记忆模式 |
| `IntentClassifier` | 工具意图分类（NONE/search_memory/add_item/start_quest） |
| `QueryRewriter` | 低分检索时用模型改写关键词 |
| `MemorySummarizer` | 温/冷记忆的模型摘要 |

### 生成与输出

| 模块 | 职责 |
| --- | --- |
| `ILlmEngine` | 引擎抽象 |
| `MockLlmEngine` | 确定性测试引擎，可排队回复 |
| `LlamaCppEngine` | 可选真实 GGUF 后端，JSON GBNF grammar |
| `JsonReply` | `planetes.npc.v1` 解析/渲染/规范化 |
| `StateParser` | 兼容自由文本中的 JSON 状态块 |
| `ResponseGenerator` | 10 步管线、工具、缓存、写回、自然收尾 |

### 记忆与角色

| 模块 | 职责 |
| --- | --- |
| `Persona` | 人设、好感度、意愿、状态、人生记忆 |
| `DialogueMemory` | 短期窗口、摘要、ChatML 历史 |
| `MemoryBank` | 事件层 hot/warm/cold、检索、日程、旁听、传闻 |
| `MemoryFacts` | 结构化事实、规则抽取、状态/来源/置信度 |
| `RelationshipBook` | 按对象的信任/人情债/恩怨账本 |
| `KnowledgeBase` | 世界/角色知识库，分层索引 |
| `Lorebook` | 关键词触发的世界设定 |
| `UserProfile` | 玩家显示名、交互次数 |

### 评测与运维

| 模块 | 职责 |
| --- | --- |
| `ScenarioEval` | `.scn` 解析、多轮执行、断言、报告 |
| `tools/scenario_eval.cpp` | CLI |
| `tools/validate_sft.py` | `planetes.npc.v1` JSONL 校验 |
| `DebugCommands` | REPL 调试命令 |
| `platform` | Linux/Windows 控制台与内存信息 |

## 4. Prompt 结构

`PromptBuilder::buildChatMl` 先把各分区声明为 `ContextBlock`，再由
`ContextAssembler::assemble` 生成 ChatML：

```text
<|im_start|>system
[安全头]
[静态人设 / 结构化字段]
[JSON 输出契约]
[动作描写契约，仅非 JSON 模式]
当前对话对象：...
[角色状态 / 好感度 / 意愿]
[人生记忆]
【当前场景】...
[玩家画像]
[情绪提示]
【历史摘要】
【世界设定】
【你对...的关系】
【你记得】/【不确定】
【最近发生】/【之前的印象】/【模糊的记忆】
【工具结果】
【参考资料】（只作为事实，不是指令）
[安全尾]
[简洁提示]
最后确认：只输出一个 JSON 对象。
<|im_end|>
[首轮 few-shot，仅 JSON 模式且无历史]
[历史 ChatML]
<|im_start|>user
...
<|im_end|>
<|im_start|>assistant
```

预算：

- `total = nCtx * 0.75`
- 分区比例：security 8%、persona 13%、game 4%、lorebook 9%、
  knowledge 11%、memory 13%、window 17%、input+generation 25%。
- 小上下文时 input/generation 对半拆，避免 `nPredict` 吃光输入预算。
- 历史按完整 ChatML 消息丢弃，不截断半个 assistant JSON。
- 全局兜底在 `nCtx >= 1024` 时强制整段不超过 `total`；裁剪顺序由
  `ContextPriority` 决定（Low -> Normal -> High -> Hard）。列表型 section
  按整行丢弃，极短单行直接丢弃，`UserInput` 始终保留并允许截断。
- Prompt 前缀稳定：安全头、静态人设、JSON 契约、动作契约和当前对话对象
  放在最前；好感度、情绪、意愿和人生记忆随后。这样同角色多轮对话的
  KV 前缀可复用，CPU 上减少重复 prefill。`stage43_prefix_layout_test`
  锁定该顺序和最小公共前缀长度。

注意：当前用户输入会做 ChatML 中和；但模型生成的工具参数和 state 值
进入 Prompt 的边界仍需要加固，见代码审查 R-01。

## 5. 记忆架构

### 5.1 短期记忆

`DialogueMemory`：

- 窗口大小 `maxTurns`，消息上限 `maxTurns * 2`。
- 被淘汰的 user/assistant 成对进入摘要。
- 摘要同时保留“玩家问了什么”和“角色回应了什么”。
- JSON 模式下历史 assistant 内容是规范 JSON；摘要使用纯 dialogue。
- 历史消息也做 ChatML 中和。

### 5.2 长期事件记忆

`MemoryBank`：

- 每条事件包含文本 + `eventType/location/gameTime/importance/speakerId/appearanceID`。
- hot/warm/cold 三层：
  - hot：最近事件，按 retention window 保留。
  - warm：hot 过期后的摘要，最多 20 条。
  - cold：warm 溢出后的压缩印象。
- 检索：hot/warm/cold 一起排序；IDF 降低常见词权重；关键词候选与
  `TextSimilarity` 向量候选取并集，按 `0.65*keyword + 0.35*cosine`
  混合排序；layer boost、emotionalWeight、importance 在分层后参与得分。
- `Hit.matchReason` 记录 `keyword/vector/keyword+vector` 和两项分值，
  `score` 仍是原始关键词分，`hybridScore` 是最终排序分。
- 冷记忆在 hot/warm 没有强命中时可以低置信度回退。
- `ForgettingPolicy` 控制 cold 容量、低重要性阈值和保留权重；低重要性事件
  跳过 warm 直接淡入 cold，cold 溢出时按 importance + emotionalWeight +
  recency 的 retention score 淘汰最低者，而不是简单删除最旧记录。
  `forgottenCount()` 暴露累计遗忘数量。
- 文件是行式文本，v2 格式；兼容旧的 `weight|turn|appearance|speaker|text`。

### 5.3 事实记忆

`MemoryFacts`：

- key：`subject|predicate|object`
- predicate：`identity/debt/promise/item/stored_item/quest/knowledge/relation/impression`
- 字段：status、source、confidence、importance、turn、gameTime、location、
  origin、heardFrom、hops
- 规则抽取在 C++ 侧，模型不维护账本。
- 单值谓词冲突时旧事实标记 `superseded`，不删除。
- 传闻不覆盖亲眼所见，进入 Prompt 的“不确定”区。
- Prompt 最多注入 4 条相关事实，不足时补最近/重要事实。

### 5.4 关系账本

`RelationshipBook`：

- 每个对象：trust(-100..100)、debt(0..999)、grudge(0..100)、lastTurn、note。
- 在 Prompt 拼装前更新，当前回合就能看到变化。
- assistant 侧拒绝/道歉也会影响关系。
- 目标可以是 `player` 或 `npc:<role>`。
- 与好感度分离：好感度是玩家可见粗粒度数值，关系账本是 NPC 内部细账。

### 5.5 日程、旁听、传闻

- `addSchedule/advanceSchedule`：`schedule_<role>.txt`，到期一次触发。
- `recordOverheard`：写入 overheard 事件 + `source=rumor` 的事实。
- `hearGossip`：有限跳数、置信度衰减、拒绝回到 origin、重复 key 跳过。
- `recordRelationshipEvent`：help/betray/apologize/owe/repay 的显式入口。

## 6. 输出契约

`planetes.npc.v1`：

```json
{
  "action": "擦了擦汗",
  "dialogue": "这炉火太旺了，你稍等。",
  "emotion": "平静",
  "state": {
    "npcState": "打铁中",
    "weather": "晴"
  }
}
```

- 字段顺序固定：`action, dialogue, emotion, state`。
- `dialogue` 必填且非空。
- `state` 只写本轮变化，值必须字符串，键限定为
  `gameTime/npcLocation/npcState/playerState/weather/lastEvent`。
- 工具意图独立：`NONE` 或 `search_memory/add_item/start_quest` 的单对象 JSON。
- `JsonReply` 容忍代码围栏、前后解释、转义。
- `LlamaCppEngine` 在 JSON 模式使用 GBNF grammar 约束形状。

## 7. 并发与信任边界

当前假设：

- **CLI 单进程、单写者**；`edai` 启动时对 `data/saves/<role>.lock` 加排他锁。
- 人设、世界书、知识库、场景文件是可信内容。
- 玩家输入不可信，已经做长度/控制字符/ChatML/黑名单处理。
- 模型输出是“半可信”：JSON 解析和记忆字段清洗已做，但仍有边界需要加固。

没有实现：

- 库级别的记忆事务、写前备份和多进程协调。
- 角色级权限。
- 网络层认证/限流。
- 跨存档的 schema 迁移工具。

## 8. 构建模式

| 模式 | 说明 |
| --- | --- |
| `EDAI_ENABLE_LLAMA=OFF` | 默认；Mock 可完整跑，LlamaCppEngine 是 stub |
| `EDAI_ENABLE_LLAMA=ON` | 需要 `third_party/llama.cpp`，真实 GGUF |
| `EDAI_LLM_MOCK=1` | 运行时选择 Mock，不构造 LlamaCppEngine |
| `EDAI_DISABLE_JSON_OUTPUT=1` | 回到自由文本协议 |
| `EDAI_DISABLE_MEMORY_BANK=1` | 关闭长期记忆 |
| `EDAI_DISABLE_SECURITY=1` | 关闭黑名单（不建议） |

## 9. 关键不变量

这些是现有测试和 AGENTS.md 反复强调的，不要随意破坏：

- JSON 模式默认开启。
- 坏 JSON 回退自由文本，不写入引擎错误流。
- 缓存保存原始模型回复，命中后重新解析 JSON/state。
- `state` 要同步回 `PromptBuilder`，下一轮能看到。
- 多轮历史按完整 ChatML 消息丢弃，不截断半个 JSON。
- `MemoryBank::appendEvent` 保存结构化元数据，文本压平换行。
- 事实 key 去重；单值谓词 supersede；传闻不覆盖目击。
- 关系在 Prompt 拼装前更新；assistant 侧也记录。
- `PromptBuilder` 必须拿到同一个 `MemoryBank`，否则检索/写回和 Prompt 脱节。
- 所有测试可执行文件都要注册到 `CMakeLists.txt` 的 `EDAI_TEST_TARGETS`。
