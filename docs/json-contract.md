# NPC JSON 输出规范 v1

这份规范定义《Planetes》NPC 后端对模型输出的唯一契约，也定义微调数据里
`completion` 应该长什么样。运行时解析器会尽量宽容，但训练数据必须严格按本规范生成；
否则模型会学到运行时并不存在的格式。

规范标识：`planetes.npc.v1`。模型输出本身不写版本字段，版本只存在于训练数据行和文档中。

## 1. 两个独立任务

不要把一个任务混进另一个任务：

| 任务 | 用途 | 输出 |
| --- | --- | --- |
| `dialogue` | NPC 说话、动作、情绪、状态变化 | 一个 JSON 对象 |
| `intent` | 判断是否触发工具 | `NONE` 或一个 JSON 对象 |

`dialogue` 和 `intent` 使用不同的 prompt、不同的 adapter 或至少不同的训练样本。
`intent` 的输出绝不能出现在 `dialogue` 的 `dialogue` 字段里。

## 2. dialogue 输出

### 2.1 规范形式

字段顺序固定为 `action`、`dialogue`、`emotion`、`state`。这不是审美要求：
`LlamaCppEngine` 的 GBNF grammar 按这个顺序约束采样，训练数据也必须一致。

```json
{
  "action": "擦了擦汗",
  "dialogue": "这炉火太旺了，你稍等。",
  "emotion": "平静",
  "state": {
    "npcState": "打铁中"
  }
}
```

压缩成一行作为训练目标：

```json
{"action":"擦了擦汗","dialogue":"这炉火太旺了，你稍等。","emotion":"平静","state":{"npcState":"打铁中"}}
```

### 2.2 字段

| 字段 | 必填 | 类型 | 规则 |
| --- | --- | --- | --- |
| `action` | 是 | string | 动作/神态；可以为空字符串；建议不超过 5 个汉字；不要写括号；不要换行 |
| `dialogue` | 是 | string | 纯对话；不能为空；不能包含动作括号、JSON、`[动作]`/`[对话]` 标记；建议单行 |
| `emotion` | 否 | string | 当前情绪；建议使用 2.4 的词表；省略表示不声明 |
| `state` | 否 | object | 只写本轮发生变化的游戏状态；没有变化就省略整个字段 |

硬性约束：

- 顶层只能有这四个键。运行时解析器会忽略未知键，但训练数据不要出现未知键。
- 字符串里的引号、反斜杠、换行必须按 JSON 转义。
- 不要在 JSON 前后加 Markdown 围栏、解释、思考过程或第二个 JSON 对象。
- 不要输出 `null`、数字、布尔值或数组作为 `state` 的值；`state` 的值一律是字符串。
- 不要用 `state` 回传没有变化的字段；只写变化项。
- `action` 可以为空，但键必须存在；这与 grammar 一致。

### 2.3 state 键

训练数据只使用下面六个键，顺序也按下面排列：

| 键 | 含义 | 示例 |
| --- | --- | --- |
| `gameTime` | 游戏内时间 | `秋收前第3天黄昏` |
| `npcLocation` | NPC 当前地点 | `村口铁匠铺` |
| `npcState` | NPC 当前活动/状态 | `打铁中` |
| `playerState` | 玩家当前状态 | `疲惫` |
| `weather` | 天气 | `晴` |
| `lastEvent` | 最近发生的事件 | `玩家送来一把断剑` |

运行时为了兼容旧数据，也接受 `time`、`location`、`event` 和中文键；这些别名
不属于训练规范。新数据一律使用上表的键。

`state` 示例：

```json
{"action":"","dialogue":"天快黑了，你早点回去吧。","emotion":"温和","state":{"gameTime":"秋收前第3天夜晚","weather":"阴"}}
```

如果没有任何状态变化，正确写法是省略 `state`：

```json
{"action":"点头","dialogue":"我记住了。","emotion":"平静"}
```

### 2.4 emotion 词表

`emotion` 不是自由文本越好。训练时优先使用下面的标签，保持跨样本一致：

`平静`、`高兴`、`温和`、`担忧`、`忧虑`、`悲伤`、`愤怒`、`恐惧`、`惊讶`、
`厌恶`、`疲惫`、`冷淡`、`谨慎`、`豪爽`、`为难`、`疑惑`、`沉重`、`不悦`、
`回避`、`惋惜`、`尴尬`

运行时不会因为未知情绪而拒绝整条回复；未知值会原样保留。训练数据不要发明
同义标签（例如同时使用“开心”“高兴”“喜悦”）。

### 2.5 正例与反例

正例：

```json
{"action":"放下锤子","dialogue":"碎星剑还在我这儿，放心。","emotion":"平静"}
```

```json
{"action":"","dialogue":"我不清楚账本的事，你得问铁匠。","emotion":"为难"}
```

反例 1：Markdown 围栏。

~~~~text
```json
{"action":"点头","dialogue":"好。","emotion":"平静"}
```
~~~~

反例 2：把动作写进 dialogue。

```json
{"action":"","dialogue":"（点头）好。","emotion":"平静"}
```

反例 3：state 使用数字/嵌套对象。

```json
{"action":"","dialogue":"好。","emotion":"平静","state":{"affection":3}}
```

反例 4：字段顺序错误。运行时解析器能读，但 grammar 和训练目标不接受。

```json
{"dialogue":"好。","action":"点头","emotion":"平静"}
```

## 3. intent 输出

### 3.1 规范形式

不需要工具时只输出：

```text
NONE
```

需要工具时只输出下面三种对象之一：

```json
{"action":"search_memory","query":"碎星剑"}
```

```json
{"action":"add_item","item":"铁剑"}
```

```json
{"action":"start_quest","quest":"打造碎星剑"}
```

规则：

- `action` 必须是 `search_memory`、`add_item`、`start_quest` 之一。
- 对应参数字段必须存在且非空。
- 不要输出 `dialogue`、`emotion`、`state` 或解释文字。
- 不要输出 Markdown 围栏。
- 不需要工具时输出大写 `NONE`；不要输出 `{}`、`null` 或空字符串。

### 3.2 与 dialogue 的关系

`intent` 是前置分类任务。主对话模型只负责 `dialogue`；工具参数由 `intent`
模型提供，C++ 侧执行并写入记忆。训练时不要把 `intent` 样本的 completion
写成 dialogue JSON，也不要把 dialogue 样本的 completion 写成 `NONE`。

## 4. 训练数据格式

`scenario_eval --sft-jsonl` 输出 JSONL，每行一个样本：

```json
{"schema":"planetes.npc.v1","kind":"dialogue","scenario":"forge_promise","turn":1,"persona":"smith.txt","tools":false,"prompt":"<|im_start|>system...","completion":"{\"action\":\"抬头\",\"dialogue\":\"碎星剑还在我这儿，放心。\",\"emotion\":\"平静\"}"}
```

| 字段 | 说明 |
| --- | --- |
| `schema` | 固定为 `planetes.npc.v1` |
| `kind` | `dialogue` 或 `intent` |
| `scenario` | 场景名，用于按场景划分训练/验证集 |
| `turn` | 场景内轮次，从 1 开始 |
| `persona` | 人设文件名 |
| `tools` | 该场景是否启用工具（仅 dialogue 行） |
| `prompt` | 运行时实际拼出的完整 prompt，包含 ChatML 标记 |
| `completion` | 模型应该生成的内容，不包含 EOS；训练脚本负责追加 EOS |

要求：

- `prompt` 必须来自运行时 `PromptBuilder`，不要手工改写。
- 多轮场景中，第二轮的 prompt 必须包含第一轮 user 和 assistant 历史；assistant
  历史使用规范 JSON，而不是纯 dialogue。这样微调时的上下文和推理时一致。
- `completion` 必须是规范 JSON（`kind=dialogue`）或 `NONE`/规范 intent JSON
  （`kind=intent`）。
- 训练集和验证集按 `scenario` 划分，不要按轮次随机划分。
- 不要把 `action`、`emotion`、`state` 从 completion 里删掉来“简化”数据；模型
  需要学会什么时候省略可选字段。

## 5. 运行时兼容策略

`JsonReply::parse` 是宽容解析器，和训练规范不是一回事：

- 支持 Markdown 的 `json` 围栏、前后解释文字。
- 支持 `text`/`speech`/`reply` 作为 `dialogue` 的别名。
- 支持 `time`/`location`/`event` 和中文 state 键。
- 支持 `\n`、`\"`、`\uXXXX` 转义。
- 字段顺序不限；未知顶层键忽略。

这些兼容行为用于线上容错，不用于训练。训练数据必须严格使用第 2、3 节的规范形式。
如果模型输出无法解析，管线回退为自由文本清洗，保证对话不中断；这条回退路径
不应成为训练目标。

## 6. 校验

仓库提供一份规范 JSON Schema 和两个兼容视图：

- [`schemas/planetes.npc.v1.schema.json`](../schemas/planetes.npc.v1.schema.json)：
  唯一权威定义，包含 `$defs.dialogue`、`$defs.intent`，并把 `NONE` 作为合法
  intent completion 放行。
- [`schemas/npc_reply.schema.json`](../schemas/npc_reply.schema.json)：只校验
  dialogue 的兼容视图。
- [`schemas/intent.schema.json`](../schemas/intent.schema.json)：只校验 JSON
  intent 的兼容视图，`NONE` 需单独放行。

它们用于校验训练数据中的 `completion`，不是运行时依赖。可以用任何支持 JSON
Schema Draft 2020-12 的工具校验；仓库也提供无第三方依赖的检查脚本：

```bash
./build_linux/scenario_eval --mock --scenario-dir testdata/scenarios \
  --sft-jsonl /tmp/planetes_sft.jsonl
python3 tools/validate_sft.py /tmp/planetes_sft.jsonl
```

脚本会检查 `schema`、`kind`、ChatML prompt、字段顺序、字段长度、emotion 词表、
state 键和 intent 参数。正式训练前至少做三件事：

1. 每条 `completion` 能被 `JsonReply::parse` 解析，且 `toJson()` 回写后语义不变。
2. 每条 `dialogue` completion 通过 `planetes.npc.v1.schema.json` 的
   `$defs.dialogue`（或兼容视图 `npc_reply.schema.json`）。
3. 每条 `intent` completion 是 `NONE` 或通过 `$defs.intent`
   （或兼容视图 `intent.schema.json`）。
