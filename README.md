# planetes-NPC-talk / EnhancedDialogueAI

《Planetes》文字 RPG 的 NPC 对话后端。当前仓库是从早期原型复活后的可构建版本：
C++17、无第三方运行时依赖、llama.cpp 可选，默认提供 Mock 引擎，方便在没有 GGUF
模型的机器上跑通完整对话链路。

> 交接/归档入口：[HANDOVER.md](HANDOVER.md)
>
> 交接文档目录：[handover/](handover/)

## 现在能做什么

- 10 步对话管线：输入校验 → 缓存 → 越狱检测 → 人设/意愿 → 意图工具 → Prompt 拼装 →
  LLM 生成 → 工具拦截 → 自然收尾 → 记忆写回。
- 分层知识库、世界书、短期窗口记忆、长期记忆库（hot/warm/cold）、LLM 摘要。
- 长期记忆以结构化事件写入：`eventType`、`location`、`gameTime`、`importance` 与说话人/外观一起保存；hot/warm/cold 是检索视图。
- 角色事实记忆：身份、债务、承诺、物品、任务和传闻独立存储，带来源与状态；Prompt 只注入最相关的 3–5 条。
- 关系账本：对每个对象分别记录信任、人情债、恩怨；关系在 Prompt 拼装前更新，玩家能立刻感到态度变化。
- NPC 对 NPC：关系按对话对象区分；日程事件和旁听事件进入 NPC 自己的记忆，旁听以“你听某人说”的不确定事实保存，并支持有限跳数的传闻传播；帮助、背叛、欠情、还情等关系事件有结构化入口。
- 人生记忆：persona 的 `life_memory` 字段按当前话题注入，不依赖玩家互动记录。
- 长期记忆跨层统一排序：hot/warm/cold 同时检索，IDF 降低常见词干扰；重要事件保留更久，冷记忆在近期只有弱命中时以低置信度回退。
- 人设字段、好感度、对话意愿、自动结束对话、动作/神态描写。
- **LLM 只输出一个 JSON 对象**，由 C++ 侧解析成对话、动作、情绪和游戏状态，再渲染给玩家。
- 调试 REPL：`/persona`、`/memory`、`/state`、`/game`、`/json`、`/emote` 等。
- 49 个 CTest 用例，Mock 模式下全绿；另有场景级 eval CLI。
- 角色记忆设计见 [docs/character-memory.md](docs/character-memory.md)。

## 构建

Linux / macOS：

```bash
cmake -B build_linux -DEDAI_ENABLE_LLAMA=OFF
cmake --build build_linux -j4
```

Windows（MinGW / TDM-GCC）：

```bash
cmake -B build -DEDAI_ENABLE_LLAMA=OFF -G "MinGW Makefiles"
cmake --build build -j1
```

需要真实 GGUF 推理时，把 llama.cpp 放到 `third_party/llama.cpp`，再打开：

```bash
cmake -B build_linux -DEDAI_ENABLE_LLAMA=ON
cmake --build build_linux -j4
```

## 运行

没有模型时，用 Mock 引擎直接跑 REPL：

```bash
EDAI_LLM_MOCK=1 ./build_linux/edai
```

有模型时：

```bash
EDAI_MODEL_PATH=models/Qwen2.5-0.5B-Instruct-Q4_K_M.gguf ./build_linux/edai
```

REPL 里输入 `/help` 查看指令。`/json on|off` 切换“纯 JSON 输出 / 传统自由文本”
两种模式，默认开启。

## LLM 输出契约

完整规范见 [docs/json-contract.md](docs/json-contract.md)，规范标识为
`planetes.npc.v1`。权威 schema 是
[schemas/planetes.npc.v1.schema.json](schemas/planetes.npc.v1.schema.json)；
[schemas/npc_reply.schema.json](schemas/npc_reply.schema.json) 和
[schemas/intent.schema.json](schemas/intent.schema.json) 只是兼容视图。
训练数据可用 `python3 tools/validate_sft.py <file.jsonl>` 校验。

角色阶段要求模型只输出一个 JSON 对象，不要 Markdown、解释或 JSON 以外的文字。
字段顺序固定为 `action`、`dialogue`、`emotion`、`state`，因为 llama.cpp 的
GBNF grammar 按这个顺序约束采样：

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

字段说明：

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `action` | 是 | 动作/神态，可为空字符串；建议 5 字以内，不写括号 |
| `dialogue` | 是 | 纯对话文本，不能为空，不写括号动作，不嵌套 JSON |
| `emotion` | 否 | 当前情绪，建议使用规范里的固定词表 |
| `state` | 否 | 只写本轮发生变化的游戏状态；没有变化就省略 |

训练数据里的 `state` 只使用 `gameTime`、`npcLocation`、`npcState`、
`playerState`、`weather`、`lastEvent`，值一律是字符串。运行时为了兼容旧数据，
也接受 `time`、`location`、`event` 和对应中文键，但这些别名不属于训练规范。

工具意图是独立任务：不需要工具时只输出 `NONE`；需要时只输出
`{"action":"search_memory","query":"..."}`、`{"action":"add_item","item":"..."}`
或 `{"action":"start_quest","quest":"..."}`，不要混入 `dialogue` 字段。

解析与渲染在 `JsonReply` / `ResponseGenerator` 中完成：

- 解析成功：`dialogue` 进入短期/长期记忆，`action + dialogue` 渲染成
  `[动作] ... / [对话] ...`（或 `（动作）对话`），`state` 合并回 `GameContext`。
- 多轮历史里的 assistant 消息在 JSON 模式下保存为规范 JSON，摘要仍使用纯 dialogue；
  这样微调数据和推理时的上下文一致。
- 解析失败：不丢弃模型输出，回退为自由文本清洗，保证对话不中断。
- 支持 Markdown 的 json 代码围栏、前后解释文字、`\n`/`\"`/`\uXXXX` 转义。

## 常用开关

环境变量：

| 变量 | 作用 |
| --- | --- |
| `EDAI_LLM_MOCK=1` | 使用 Mock 引擎，不需要 GGUF |
| `EDAI_MODEL_PATH` | 主模型路径 |
| `EDAI_PERSONA_PATH` | 启动人设文件，默认 `data/personas/mayor.txt` |
| `EDAI_DISABLE_JSON_OUTPUT=1` | 关闭纯 JSON 输出，回到自由文本 |
| `EDAI_DISABLE_EMOTE=1` | 关闭动作描写 |
| `EDAI_ENABLE_BREVITY_HINT=1` | 打开简洁回答约束 |
| `EDAI_DISABLE_CACHE=1` | 关闭回复缓存 |
| `EDAI_DISABLE_MEMORY_BANK=1` | 关闭长期记忆库 |

## 测试

```bash
ctest --test-dir build_linux --output-on-failure
```

也可以单独跑：

```bash
./build_linux/stage26_json_output_test
```

## 场景级 eval

场景脚本放在 `testdata/scenarios/*.scn`，用来跑一整段多轮对话，而不是只测单个函数。
格式是逐行的 `key=value`：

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

- `persona` 相对于场景文件所在目录解析。
- `memory=role|text` 预置长期记忆。
- `turn=` 开始一轮玩家输入；后面的 `mock_reply` / `expect_*` 都属于这一轮。
- `mock_reply` 只对 Mock 引擎生效；真实模型会忽略它。可以重复写多行，
  按顺序喂给引擎。
- `tools=true` 打开意图工具。Mock 模式下每轮会先喂 `intent_reply`，没写就喂
  `NONE`，再喂 `mock_reply`。
- `affection=30` 在场景开始时设置 NPC 好感度。
- 检查项：JSON 是否合法、可见文本包含/不包含、Prompt 是否注入指定内容、
  工具是否触发、好感度是否等于预期。

任务链场景示例：

```text
name=任务链一致性
persona=smith.txt
tools=true

turn=帮我打一把碎星剑
intent_reply={"action":"start_quest","quest":"打造碎星剑"}
mock_reply={"action":"点头","dialogue":"交给我吧，三天后来取。","emotion":"平静"}
expect_json=true
expect_quest_tool=true
expect_quest_name=打造碎星剑
expect_contains=交给我吧

turn=碎星剑打得怎么样了？
mock_reply={"action":"擦汗","dialogue":"碎星剑还在炉里，明天能好。","emotion":"平静"}
expect_json=true
expect_quest_tool=false
expect_contains=碎星剑
expect_prompt_contains=打造碎星剑
```

工具/状态检查项：

| 键 | 作用 |
| --- | --- |
| `expect_action_tool=true/false` | 是否触发 `add_item` |
| `expect_action_item=铁剑` | 获得的物品名 |
| `expect_quest_tool=true/false` | 是否触发 `start_quest` |
| `expect_quest_name=打造碎星剑` | 任务名 |
| `expect_memory_tool=true/false` | 是否触发 `search_memory` |
| `expect_tool_query=欠 银币` | 记忆检索词 |
| `expect_affection=60` | 本轮结束后的好感度 |
| `expect_trust=-1` | 本轮结束后的信任值 |
| `expect_relation_debt=1` | 本轮结束后的人情债 |
| `expect_grudge=0` | 本轮结束后的恩怨值 |

好感度场景示例：

```text
name=礼物提升好感
persona=smith.txt
affection=50

turn=这是礼物，请收下
mock_reply={"action":"收下","dialogue":"谢谢你，我收下了。","emotion":"高兴"}
expect_json=true
expect_contains=收下
expect_affection=60
expect_prompt_contains=当前好感度：60
```

已带示例场景：`forge_promise`、`persona_boundary`、`mock_memory_recall`、
`malformed_json`、`quest_chain`、`item_grant`、`memory_tool`、
`affection_gift`、`low_affection`、`memory_facts`、`life_memory`、
`relationship`，以及第一批世界观场景：
`lore_sun_farmer`、`lore_gods_mayor`、`lore_stranger_smith`、
`lore_stone_mayor`、`lore_ruins_farmer`、`lore_races_smith`、
`lore_magic_mayor`、`lore_tax_farmer`、`lore_memory_ruins_mayor`、
`lore_quest_plow`、`lore_low_affection_farmer`、`lore_high_affection_smith`。

### 机器可读报告

```bash
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios \
  --json-report /tmp/scenario_report.json
```

报告包含每个场景的 `checks/passed/failures`，以及每轮的：

- `prompt`：实际送进模型的完整 ChatML
- `raw`：模型原始输出
- `visible`：解析后给玩家看的文本
- `jsonParsed` / `jsonError`
- 工具状态、任务名、检索词、当前好感度

失败场景也会写入报告，退出码仍为 `1`，方便 CI 和本地排查。

### 微调数据导出

```bash
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios \
  --sft-jsonl /tmp/scenario_sft.jsonl
```

每行是一条 JSONL：

```json
{"kind":"dialogue","scenario":"铁匠的承诺","turn":1,"persona":"smith.txt","tools":false,"prompt":"<|im_start|>system...","completion":"{\"action\":\"抬头\",...}"}
```

- `kind=dialogue`：`prompt` 是场景运行时实际拼出的完整 ChatML，`completion`
  是该轮最后一条 `mock_reply`，也就是你手写的目标回复。
- `kind=intent`：只有 `tools=true` 的场景才有。`prompt` 是意图分类器 Prompt，
  `completion` 是 `intent_reply`；没写就是 `NONE`，所以正常闲聊也会作为负例导出。
- 只导出 `expect_json=true` 的轮次，`malformed_json` 这类故意坏输出不会进训练集。

这不是自动生成的高质量语料，而是把场景里的黄金回复整理成可训练的 prompt/completion 对。
等你微调模型时，可以拿它做 SFT 起点，再用真实模型跑 `--json-report` 对比失败项。

运行全部示例场景：

```bash
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios
```

用真实模型跑同一批场景：

```bash
./build_llama/scenario_eval \
  --model models/Qwen2.5-0.5B-Instruct-Q4_K_M.gguf \
  --workdir /tmp/scenario_eval \
  --scenario testdata/scenarios/forge_promise.scn
```

也可以把 `--scenario` 换成 `--scenario-dir testdata/scenarios` 跑整个目录。

真实模型模式下 `mock_reply` 会被忽略，检查项仍然生效，适合看人设、记忆和语气是否稳定。

微调流程、显存建议和 LoRA 合并见 `training/README.md`。

## 数据与存档

- 人设静态配置：`data/personas/*.txt`，对话不会改写这些文件。
- 人设运行时状态：`data/saves/<role>.state`，保存好感度、状态、对话意愿、情绪。
- 长期记忆：`memory_bank_<role>.txt` / `.hot.txt` / `.warm.txt` / `.cold.txt`。
  layer 文件为 v2 格式，旧 4 字段格式仍可读取。
- 角色事实：`memory_facts_<role>.txt`。
- 关系账本：`relationship_<role>.txt`。
- 日程表：`schedule_<role>.txt`。
- 回复缓存：`cache.dat`。
- 玩家画像：`data/user_profile.txt`。

以上运行时文件均已加入 `.gitignore`。

## 目录

```
include/            公共头文件
src/                实现（main.cpp 是 REPL 入口）
tests/              48 个独立测试源文件（CTest 49 个用例）
data/               人设、知识库、世界书
platform/           Linux / Windows 控制台适配
third_party/        可选的 llama.cpp
legacy/             早期原型说明，不参与默认构建
training/           QLoRA 训练、LoRA 合并、GGUF 转换说明
```

## 已知边界

- 目前是单机 REPL/库形态，不是游戏服务器；接入游戏需要再包一层 IPC/HTTP/FFI。
- JSON 契约靠 Prompt 约束，小模型仍可能输出非法 JSON；失败会回退自由文本。
- `action` 的 5 字限制只写在 Prompt 里，C++ 侧不强行截断，避免破坏语义。
- 旧的 `[动作]/[对话]` 文本协议仍保留为 `EDAI_DISABLE_JSON_OUTPUT=1` 的兼容模式。

历史真机验证清单见 `VERIFY_LOCAL.md`。
