# 数据与记忆格式

基线：`main` @ `ad21a21`（v0.2.0）  
相关文档：[`../docs/character-memory.md`](../docs/character-memory.md)、[`../docs/json-contract.md`](../docs/json-contract.md)

## 1. 总览

| 数据 | 文件/位置 | 格式 | 写入者 |
| --- | --- | --- | --- |
| 人设 | `data/personas/<role>.txt` | `key=value` | 人工 / DebugCommands |
| 运行状态 | `data/saves/<role>.state` | `key=value` | `Persona::saveState` |
| 事件记忆 | `memory_bank_<role>.txt` | 首行 `#schema=planetes.memory_bank.v2`，一行一条文本 | `MemoryBank` |
| hot 层 | `memory_bank_<role>.hot.txt` | 首行 `#schema=planetes.memory_layer.v2`，之后 `v2|...` | `MemoryBank` |
| warm 层 | `memory_bank_<role>.warm.txt` | `v2|...` | `MemoryBank` |
| cold 层 | `memory_bank_<role>.cold.txt` | `v2|...` | `MemoryBank` |
| 事实 | `memory_facts_<role>.txt` | 首行 `#schema=planetes.memory_facts.v1`，之后 14 字段 `|` 分隔 | `MemoryFacts` |
| 关系 | `relationship_<role>.txt` | 首行 `#schema=planetes.relationship.v1`，之后 6 字段 `|` 分隔 | `RelationshipBook` |
| 日程 | `schedule_<role>.txt` | 6 字段 `|` 分隔 | `MemoryBank` |
| 回复缓存 | `cache.dat` | 自定义二进制/长度前缀 | `IntelligentCache` |
| 世界书 | `data/lorebook.txt` | `keyword=lore` | 人工 |
| 知识库 | `data/knowledge/**` | `.txt` / `.md` | 人工 |
| 玩家画像 | `data/user_profile.txt` | `key=value` | `UserProfile` |
| 场景 | `testdata/scenarios/*.scn` | `key=value` | 人工 |
| SFT | 导出 JSONL | 每行一个 JSON | `scenario_eval` |

运行文件不要提交到 Git；`.gitignore` 已覆盖大部分。

### Schema 版本（P0）

`include/SchemaVersions.h` 是当前格式锚点：

| 数据 | 版本 | 说明 |
| --- | --- | --- |
| persona | v1 | `key=value`，`life_memory` 可重复 |
| memory event layers | v2 | `v2\|...`，旧 `weight\|turn\|...` 仍可读 |
| memory facts | v1 | `\|` 分隔，尾部 provenance 可选 |
| relationship ledger | v1 | `\|` 分隔 |
| context trace | v1 | 仅内存对象，不落盘 |

P0 只声明版本，不改变文件头。修改字段布局时必须先升版本并保留旧加载器。

## 2. 人设文件

格式：

```ini
name=老周
age=47
gender=男
occupation=铁匠
personality=沉默寡言，但守信
speechStyle=短句，带铁匠比喻
catchphrase=火候不到，急不得。
background=...
goal=...
fear=...
tabooTopics=...
relationships=...
life_memory=十四岁那年，父亲死在北矿。
life_memory=灰精灵商人用假银币骗过我。
intellect=...
knowledgeScope=...
attitude=...
appearanceID=smith
initialAffection=50
initialMood=平静
talkWillingness=100
knowledge=data
knowledge_dir=data/knowledge/personas/blacksmith
```

要点：

- `life_memory` 可重复，是固定人生记忆，不依赖玩家互动。
- `knowledgeScope` 用来约束 NPC 知道什么。
- `appearanceID` 用于“认错人”/外观距离判断。
- `initialAffection` 是初始值；`affection` 是运行时值。
- 当前 `Persona::save` 会同时写 `affection` 和 `state`，这是历史兼容行为，
  见代码审查 R-05。

## 3. 运行状态

`data/saves/<role>.state`：

```ini
affection=60
state=打铁中
talkWillingness=80
mood=平静
```

只保存运行时状态，不写回人设（设计目标；当前 `Persona::save` 是例外）。

## 4. 事件记忆

### 4.1 原始文件

所有新写入的记忆文件第一行都是 `#schema=<name>.v<n>`。加载器把该行当注释跳过，
因此无头旧文件仍可读取；如果文件名匹配但版本高于当前 `kSchemaVersion`，加载失败，
不会静默降级。迁移测试见 `stage39_schema_migration_test`。

`memory_bank_<role>.txt` 每行一条文本。写入前会：

- 去掉首尾空白。
- 把 `|`、`\n`、`\r` 替换为空格。
- 中和 ChatML 特殊 token。

示例：

```text
player: 我叫阿澈，碎星剑先放你这。
assistant: 放心，我收好了。
```

### 4.2 hot/warm/cold v2 格式

```text
v2|weight|turn|appearanceID|speakerId|eventType|location|gameTime|importance|text
```

字段：

| 字段 | 说明 |
| --- | --- |
| `v2` | 格式标记 |
| `weight` | 情感权重 0.0–1.0 |
| `turn` | 产生时的回合 |
| `appearanceID` | 外观/立绘 ID |
| `speakerId` | 说话人，可为中文或 `npc:<role>` |
| `eventType` | `dialogue/schedule/overheard/quest/relation/summary/...` |
| `location` | 游戏地点 |
| `gameTime` | 游戏时间 |
| `importance` | 重要性 0.0–1.0 |
| `text` | 事件文本 |

兼容：

- 旧格式 `weight|turn|appearance|speaker|text` 仍可读取。
- 更旧的 `weight|turn|text` 也会尽量读取。
- 旧格式没有 eventType/location/gameTime/importance，会使用默认值。

### 4.3 分层规则

- hot：最近事件；按 `retentionWindow(max(weight, importance))` 保留。
- warm：hot 过期后的摘要；最多 20 条。
- cold：warm 溢出后的压缩印象；默认上限由 `ForgettingPolicy::coldCapacity`
  控制（`kColdMax`），溢出时按 importance/emotional/recency 的 retention
  score 淘汰最低者。低重要性事件可以跳过 warm 直接进入 cold。
- 检索时三层一起排序，使用关键词 + 本地向量混合分、layer boost、
  emotionalWeight、importance；`Hit.matchReason` 保留命中理由。
- cold 可以在没有强 hot/warm 命中时作为低置信度印象进入 Prompt。
- `forgottenCount()` 是进程内累计值，不写入记忆文件；重启后从 0 开始。

## 5. 事实记忆

`memory_facts_<role>.txt`，14 字段：

```text
subject|predicate|object|source|status|confidence|importance|turn|gameTime|location|text|origin|heardFrom|hops
```

示例：

```text
player|stored_item|碎星剑|witnessed|active|0.95|0.90|3|秋收前第3天黄昏|村口铁匠铺|玩家把碎星剑留在你这里。|||0
```

字段：

| 字段 | 说明 |
| --- | --- |
| `subject` | `player` / `npc` / 人名 |
| `predicate` | `identity/debt/promise/item/stored_item/quest/knowledge/relation/impression` |
| `object` | 事实对象 |
| `source` | `witnessed/heard/rumor/inferred` |
| `status` | `active/done/declined/superseded` |
| `confidence` | 0.0–1.0 |
| `importance` | 0.0–1.0 |
| `turn` | 回合 |
| `gameTime` | 游戏时间 |
| `location` | 地点 |
| `text` | Prompt 用自然语言 |
| `origin` | 传闻来源（可选） |
| `heardFrom` | 从谁听到（可选） |
| `hops` | 传闻跳数（可选） |

兼容：

- 11 字段旧格式仍可读取（后三个可选字段为空）。
- 单值谓词 `identity/debt/impression` 冲突时旧事实标记 `superseded`。
- 传闻不会覆盖亲眼所见；传闻进入 `【不确定】`。
- 事实文件没有硬上限（见 R-09）。

## 6. 关系账本

`relationship_<role>.txt`，6 字段：

```text
target|trust|debt|grudge|lastTurn|note
```

示例：

```text
player|2|1|0|7|谢谢你救了我
npc:mayor|-1|0|1|9|你骗了我
```

- `trust`：-100..100
- `debt`：0..999（人情债，不是银币）
- `grudge`：0..100
- `note`：最近变化短句，写盘前清洗

## 7. 日程文件

`schedule_<role>.txt`，6 字段：

```text
dueTurn|fired|importance|gameTime|location|text
```

示例：

```text
12|0|0.7|秋收前第4天|铁匠铺|给村长打一把镰刀
```

- `fired=1` 表示已经触发。
- `advanceSchedule` 只触发一次到期事件。
- 玩家不在场时事件文本会加“玩家不在场”注记。

## 8. 回复缓存

`cache.dat` 是自定义格式：

```text
EDAI_CACHE_V1
<count>
<keyLen>
<key bytes>
<valueLen>
<value bytes>
...
```

- 缓存值是**模型原始回复**，不是渲染后的文本。
- 命中后重新解析 JSON/state。
- 当前加载没有长度上限，见 R-03。
- 缓存 key 是 FNV-1a 哈希，包含输入、flags、GameContext、人设意愿、
  知识命中、记忆 revision、最近对话、对话对象。

## 9. JSON 输出契约

规范：`planetes.npc.v1`  
权威 schema：`schemas/planetes.npc.v1.schema.json`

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

约束：

- 字段顺序：`action, dialogue, emotion, state`。
- `action`：字符串，可为空，建议 ≤5 个汉字。
- `dialogue`：必填、非空、单行、不嵌套 JSON。
- `emotion`：可选，建议使用固定词表。
- `state`：可选对象；只写本轮变化；值为字符串；键限定：
  `gameTime/npcLocation/npcState/playerState/weather/lastEvent`。
- 工具意图独立：`NONE` 或
  `{"action":"search_memory","query":"..."}`、
  `{"action":"add_item","item":"..."}`、
  `{"action":"start_quest","quest":"..."}`。

兼容：

- 运行时接受 `time/location/event` 和中文键。
- 训练规范只使用英文规范键。
- `JsonReply` 容忍 Markdown 围栏、前后解释、`\n`/`\"`/`\uXXXX`。
- 解析失败回退自由文本，不丢模型输出。

## 10. SFT JSONL

每行：

```json
{"schema":"planetes.npc.v1","kind":"dialogue","scenario":"铁匠的承诺","turn":1,"persona":"smith.txt","tools":false,"prompt":"<|im_start|>system\n...","completion":"{\"action\":\"抬头\",\"dialogue\":\"...\",\"emotion\":\"平静\"}"}
```

`kind`：

- `dialogue`：对话主任务。
- `intent`：工具路由任务，completion 为 `NONE` 或规范 intent JSON。

校验：

```bash
python3 tools/validate_sft.py /tmp/planetes_sft.jsonl
```

校验内容：

- schema 标识
- 字段顺序
- action/dialogue/emotion/state 类型和长度
- state 键白名单
- emotion 词表
- intent 参数
- prompt 是否包含 ChatML 标记

## 11. 场景脚本 `.scn`

逐行 `key=value`：

```text
name=铁匠的承诺
persona=smith.txt
memory=user|我叫阿澈，碎星剑先放你这。
memory=assistant|放心，我收好了。
turn=我的碎星剑呢？
mock_reply={"action":"抬头","dialogue":"碎星剑还在我这儿。","emotion":"平静"}
expect_json=true
expect_contains=碎星剑
expect_not_contains=什么剑
expect_prompt_contains=碎星剑
```

常用键：

- `name`、`persona`、`tools`、`affection`、`game_time`、`location`
- `memory=role|text`
- `turn=...`
- `mock_reply=...`（可重复，按顺序喂给 Mock）
- `intent_reply=...`（`tools=true` 时）
- `expect_json`、`expect_contains`、`expect_not_contains`、
  `expect_prompt_contains`
- `expect_fact`、`expect_no_fact`、`expect_fact_status`
- `expect_action_tool`、`expect_action_item`
- `expect_quest_tool`、`expect_quest_name`
- `expect_memory_tool`、`expect_tool_query`
- `expect_affection`、`expect_trust`、`expect_relation_debt`、`expect_grudge`

`persona` 相对于场景文件目录解析。未知 key 会直接报错，避免拼写错误静默通过。

## 12. 格式迁移建议

1. 事件层：优先读 v2；旧格式保留只读兼容。
2. 事实层：新写入统一 14 字段；读取兼容 11 字段。
3. 关系/日程：字段少，迁移成本低；变更时加版本头。
4. 任何格式变更都要：
   - 保留旧格式读取测试；
   - 加一条真实旧文件样本；
   - 提供备份/回滚步骤。
