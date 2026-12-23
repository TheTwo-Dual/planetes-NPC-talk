# 角色记忆设计

这份文档说明《Planetes》NPC 的“角色记忆”怎么实现。角色记忆指 NPC 自己的人生记忆：他经历过什么、认识谁、欠了谁、答应过什么、把什么东西放在了哪里。它不是玩家互动日志，也不是聊天窗口的替代品。

Phase 1 和 Phase 2 已实现。Phase 3 已落地日程调度、旁听、有限跳数的传闻传播和 NPC 对 NPC 关系；事件/知识检索已升级为关键词 + 本地 hash 向量混合排序，真实神经 embedding 仍是后续计划。

## 1. 设计目标

- NPC 能记住自己的过去，而不是只记住“玩家刚才说了什么”。
- 事实要能区分来源：亲眼所见、听玩家说、传闻、推断。
- 事实要能带状态：仍然有效、已经完成、被拒绝、被新事实取代。
- Prompt 里只放当前最相关的 3–5 条事实，不能把整本账本塞进上下文。
- 规则抽取优先。小模型（Qwen2.5-0.5B/1.5B）不负责维护记忆账本，C++ 侧负责。
- 没有模型时也能跑。Mock 引擎下记忆链路必须可测试。

## 2. 记忆分层

| 层 | 内容 | 生命周期 | 当前状态 |
| --- | --- | --- | --- |
| 人生记忆 | 角色设定里的关键经历，例如“父亲死在北矿” | 永久，随 persona 加载 | Phase 1 已接入 Prompt |
| 事实记忆 | 债务、承诺、物品、身份、任务、已知消息 | 长期，可更新状态 | Phase 1 已实现 |
| 事件记忆 | 对话、任务、模拟事件、旁听 | 长期，hot/warm/cold 检索 | 已有 `MemoryBank` 事件层 |
| 关系记忆 | 信任、债务、恩怨、对玩家的印象 | 长期，随互动变化 | Phase 2 已实现 |

`MemoryBank` 仍然是事件记忆和检索层。`MemoryFacts` 是新增的结构化事实层。两者分开，避免把“事实”和“叙事文本”混成一锅。

## 3. Phase 1：事实记忆与任务状态

### 3.1 数据结构

`include/MemoryFacts.h`：

```cpp
struct Fact {
    std::string subject;    // player / npc / 某个人名
    std::string predicate;  // identity / debt / promise / item / stored_item / quest / knowledge / relation
    std::string object;     // 阿澈 / 三枚银币 / 碎星剑 / 北坡的墙
    std::string text;       // 给 Prompt 用的一句自然语言
    std::string status;     // active / done / declined / superseded
    std::string source;     // witnessed / heard / rumor / inferred
    double confidence;      // 0.0–1.0
    double importance;      // 0.0–1.0
    int turn;               // 产生时的回合
    std::string gameTime;
    std::string location;
};
```

事实按 `subject|predicate|object` 去重。重复出现时更新文本、置信度、时间和状态，而不是无限追加。

### 3.2 存储

- 角色级文件：`<memory_dir>/<role>.facts.txt`。
- 一行一条事实，字段用 `|` 分隔，便于人工检查。
- `MemoryBank` 负责生命周期：构造、`load`、`flush`、`switchRole`、`clear` 都同步到 `MemoryFacts`。
- 事实文件与 hot/warm/cold 事件文件分开，避免旧格式迁移问题。

### 3.3 规则抽取

`MemoryFacts::extractFromTurn(userInput, assistantReply, gameTime, location, turn, &out)` 从一轮对话里抽事实。当前规则：

| 触发 | predicate | 例子 |
| --- | --- | --- |
| “我叫…”“我的名字是…” | `identity` | 我叫阿澈 |
| “欠你…”“欠了…”“欠着…” | `debt` | 我欠你三枚银币 |
| “放你这”“留在你这”“寄放在你” | `stored_item` | 碎星剑先放你这 |
| “给你”“送你”“交给你”“递给你” | `item` | 这把铁剑给你 |
| “答应”“我会”“下次”“以后”“来取”“还你” | `promise` | 下次再给你带点好酒 |
| “听说”“据说”“有人说”“传闻” | `knowledge` | 听说北坡的墙是龙撞塌的 |
| “救过你”“骗过你”“打过你”“帮过你” | `relation` | 你救过我 |

抽取时做几件小事：

- 去掉“这把/那把/我的/先”等前缀，去掉“先/吧/了/啊”等后缀。
- “下次再给你…”是承诺，不是已发生的物品给予。
- “我没有欠你钱”不产生债务事实。
- 玩家回复“收下/收好/放心”会提高物品事实置信度；“不要/拒绝”把状态改为 `declined`。
- 传闻的 `source=rumor`、`confidence` 较低，Prompt 会放进“不确定”区。

运行时接入点在 `ResponseGenerator::emitMemoryWriteback`：回复成功后写事件记忆，并调用 `MemoryBank::recordTurnFacts` 抽取事实。`AddItem` 和 `StartQuest` 工具也会直接写事实，避免只靠文本规则漏掉游戏动作。

### 3.4 Prompt 注入

`PromptBuilder` 在记忆区之前注入事实块：

```text
【你记得】
- 玩家欠你三枚银币。（秋收前第3天黄昏，村口铁匠铺）【听玩家说】
- 玩家把碎星剑留在你这里。（秋收前第3天黄昏，村口铁匠铺）【亲眼所见】

【不确定】
- 北坡的墙是龙撞塌的。【传闻】
不要用肯定、确凿的语气重复不确定的事。
```

- 最多 4 条，按相关度和重要度排序。
- 如果当前问题没有强相关事实，会补最近的/最重要的事实，保证角色不会“突然失忆”。
- 事实块和事件记忆共用 `budget.memory`，事实先占一小块，剩余给 hot/warm/cold。
- 小上下文下保留一个记忆下限，避免冷记忆提示被事实块挤掉。

### 3.5 人生记忆

`Persona` 新增 `life_memory` 字段，可重复：

```ini
life_memory=十四岁那年，父亲死在北矿，尸首都没抬全。从那以后，我不赊账给矿工。
life_memory=灰精灵商人用假银币骗过我，我对商人很警惕。
```

这些不是运行时事实，而是角色的固定过去。`PromptBuilder::formatLifeMemories` 会按当前问题挑 3 条注入。`data/personas/*.txt` 和场景用的人设文件都已补上示例。

### 3.6 eval 断言

`.scn` 新增：

```ini
expect_fact=debt:三枚银币
expect_no_fact=debt:银币
expect_fact_status=stored_item:碎星剑:active
```

- `expect_fact`：存在匹配事实，任意状态。
- `expect_no_fact`：不存在匹配的 active 事实。
- `expect_fact_status`：存在匹配事实且状态等于给定值。
- 规格格式为 `predicate:object`，`expect_fact_status` 为 `predicate:object:status`。
- 失败信息会打印当前事实列表，方便定位是抽取错、状态错还是检索错。

新增场景：

- `testdata/scenarios/memory_facts.scn`：身份、寄存物品、债务、传闻、Prompt 注入。
- `testdata/scenarios/life_memory.scn`：人生记忆进入 Prompt。

### 3.7 代码位置

| 文件 | 作用 |
| --- | --- |
| `include/MemoryFacts.h` / `src/MemoryFacts.cpp` | 事实结构、存储、检索、规则抽取、Prompt 格式化 |
| `include/MemoryBank.h` / `src/MemoryBank.cpp` | 事件记忆与事实记忆的统一入口 |
| `src/ResponseGenerator.cpp` | 回复写回、事实抽取、工具事实 |
| `src/PromptBuilder.cpp` | 事实块和人生记忆注入 |
| `include/Persona.h` / `src/Persona.cpp` | `life_memory` 字段 |
| `include/ScenarioEval.h` / `src/ScenarioEval.cpp` | 新断言与场景级检查 |
| `tests/stage29_memory_facts_test.cpp` | 抽取、存储、检索、状态、MemoryBank 集成 |

## 4. Phase 2：关系与矛盾

Phase 2 在事实层旁边增加“人和人之间的账”。它不替代好感度：好感度是玩家可见的粗粒度数值，`RelationshipBook` 是 NPC 内部的细账。

### 4.1 关系账本

`include/RelationshipBook.h`：

```cpp
struct Relation {
    std::string target;  // player / npc:<role>
    int trust = 0;       // -100..100
    int debt = 0;        // 人情债，不是银币债务
    int grudge = 0;      // 0..100
    int lastTurn = 0;
    std::string note;    // 最近一次变化的短句
};
```

- 每个角色一个文件：`relationship_<role>.txt`，一行一个对象，字段用 `|` 分隔。
- `MemoryBank` 负责 `load` / `flush` / `switchRole` / `clear`。
- 银币债务仍然放在 `MemoryFacts` 的 `debt` 事实里；关系账本的 `debt` 表示“人情债”，两者不要混用。

规则更新（`RelationshipBook::applyTurn`）：

| 玩家说法 | 变化 |
| --- | --- |
| 谢谢 / 多谢 / 救了我 / 帮了我 / 守信 | 信任 +1 |
| 骗 / 撒谎 / 偷 / 威胁 / 食言 / 不还 | 信任 -2，恩怨 +1 |
| 对不起 / 抱歉 / 我错了 | 恩怨 -1 |
| 算我欠你 / 欠你一次 / 欠你个人情 | 人情债 +1 |
| 还你 / 还债 / 还钱 / 还清 | 人情债 -1 |
| 答应 / 我会 / 下次 / 以后 | 信任 +1 |

数值会夹在合法区间内。规则是保守的关键词匹配，宁可少记，也不把普通寒暄记成关系变化。

### 4.2 当前回合就能看到关系变化

`ResponseGenerator` 在 Prompt 拼装前调用 `MemoryBank::observePlayerTurn`：

```text
玩家输入 -> 关系账本更新 -> Prompt 拼装 -> 模型生成 -> 事实/事件写回
```

这样玩家说“谢谢你救了我”，这一轮回复就已经能看到“信任 +1”，而不是等下一轮。`MemoryBank` 用 `lastObservedTurn_` 防止重试时重复加关系。

Prompt 注入示例：

```text
【你对玩家的关系】信任+1；最近：谢谢你救了我。
```

关系块和事实块共用 `budget.memory`，关系块先占一小块。

### 4.3 矛盾与旧版本

`MemoryFacts::addOrUpdate` 对单值谓词做冲突处理：

- 单值谓词：`identity`、`debt`、`impression`。
- 同一个 `subject|predicate` 出现新 `object` 时，旧的 active 事实改为 `superseded`。
- 旧事实不删除，仍保留在文件里，供审计或“NPC 改口/记错”剧情使用。
- 只有 active 事实进入正常检索和 Prompt。

流言与事实分开：

- `source=rumor` 的新事实不会取代 `witnessed` 的旧事实。
- 同一个 key 上，传闻不能覆盖亲眼所见。
- 传闻仍然进入 `【不确定】` 区，不会升级成肯定事实。

### 4.4 对玩家的印象

每 10 回合，`MemoryBank::writeImpression` 生成一条 `impression` 事实：

```text
subject=npc
predicate=impression
object=player
text=这个旅人让我觉得可以信任，还欠着我人情。
source=inferred
```

印象由关系账本和当前 active 债务事实生成，不调用模型。`impression` 是单值谓词，新印象会取代旧印象，但旧版本保留为 `superseded`。

### 4.5 eval 断言

`.scn` 新增：

```ini
expect_trust=-1
expect_relation_debt=1
expect_grudge=0
```

- 断言检查的是本轮结束后的关系值。
- 关系更新发生在 Prompt 拼装前，所以也可以同时用 `expect_prompt_contains=【你对玩家的关系】` 检查注入。
- 场景示例：`testdata/scenarios/relationship.scn`。

### 4.6 代码位置

| 文件 | 作用 |
| --- | --- |
| `include/RelationshipBook.h` / `src/RelationshipBook.cpp` | 关系结构、持久化、规则更新、Prompt 格式化 |
| `src/MemoryBank.cpp` | `observePlayerTurn`、关系转发、定期印象 |
| `src/ResponseGenerator.cpp` | Prompt 前更新关系 |
| `src/PromptBuilder.cpp` | 关系块注入与预算 |
| `src/ScenarioEval.cpp` | `expect_trust` / `expect_relation_debt` / `expect_grudge` |
| `tests/stage30_relationship_test.cpp` | 关系、冲突、传闻、印象测试 |

## 5. Phase 3：NPC 对 NPC 与模拟事件

Phase 3 先落地三个基础入口，让运行时可以把“NPC 自己经历的事”写进记忆；完整的日程调度器和传闻传播网络不在这一阶段。

### 5.1 日程事件

`MemoryBank::recordScheduleEvent(text, gameTime, location, importance)` 写入一条事件：

```text
eventType=schedule
speakerId=<当前 NPC>
text=去市集买铁
gameTime=第2天清晨
location=市集
```

- 日程事件进入 hot/warm/cold 事件层，不走事实层。
- 玩家不在场时发生的事，NPC 仍然“经历过”；只有当前 NPC 的 `MemoryBank` 会写入。
- 调度器负责决定“什么时候发生什么”，`MemoryBank` 只负责记住已经发生的事。

### 5.2 旁听与传闻

`MemoryBank::recordOverheard(speakerId, text, topic, gameTime, location, confidence)`：

- 事件层写一条 `eventType=overheard`，文本带“旁听到 <speaker>: ...”。
- 事实层写一条 `subject=<speaker>`、`predicate=knowledge` 的事实。
- 事实的 `source=rumor`，`confidence` 由调用方传入并夹在 0.1–0.8。
- 文本写成“你听<speaker>说：...”，Prompt 会放进“不确定”区，避免 NPC 把旁听当成亲历。

`MemoryBank::hearGossip(fact, from, decay, maxHops)` 负责把一条 rumor knowledge 事实传给另一个 NPC：

- 记录 `heardFrom=from`、`origin=最初说话人`、`hops+1`。
- 每传一手 `confidence *= decay`（默认 0.75），并夹在 0.1–0.8。
- 文本去掉旧的“你听某人说：”前缀，再写成“你听<from>说：……”，避免嵌套。
- `origin` 不能把传闻传回最初说话人；`hops >= maxHops` 时停止。
- 目标 NPC 已经有同 key 事实时不重复写入，避免回传死循环。

默认 `maxHops=3`，即一手旁听 → 二手转述 → 三手转述后停止。

### 5.3 NPC 对 NPC 的关系

`RelationshipBook` 的 target 不限于 `player`：

```cpp
bank.observeTurn("npc:mayor", "谢谢你帮我修好了屋顶。");
bank.relation("npc:mayor").trust;  // +1
```

- `MemoryBank::observeTurn(target, userInput)` 按对象更新关系，并用 `lastObservedTurns_` 防止同一对象同一回合重复累计。
- `ResponseGenerator` 从 `PromptBuilder::dialoguePartner().id` 取当前对话对象；为空时回退到 `player`。
- `PromptBuilder` 注入 `【你对<target>的关系】`，所以 NPC 对玩家和 NPC 对 NPC 使用同一套账本。
- 对话生成时只注入当前 NPC 自己记得的版本，不注入“上帝视角”。

### 5.4 日程调度

`MemoryBank::addSchedule` / `advanceSchedule` 提供最小的日程调度：

- `addSchedule(dueTurn, text, gameTime, location, importance)` 持久化到 `schedule_<role>.txt`。
- `advanceSchedule(turn, playerPresent)` 触发所有到期且未触发的事件。
- 玩家不在场时，事件文本追加“（当时玩家不在场）”，但 NPC 仍然记住。
- 已触发标记会持久化，重复调用不会重复写入。

### 5.5 关系事件

`MemoryBank::recordRelationshipEvent(target, action, detail, importance)` 给游戏逻辑一个显式入口，不依赖自然语言关键词：

```cpp
bank.recordRelationshipEvent("npc:mayor", "help", "修屋顶", 0.7);
bank.recordRelationshipEvent("npc:mayor", "betray", "泄露秘密", 0.8);
```

- `action` 支持 `help` / `gift` / `rescue`、`betray` / `lie` / `threaten`、`apologize`、`owe`、`repay`。
- 同时更新关系账本、写一条 `eventType=relation` 的事件、写一条 `predicate=relation_event` 的事实。
- 事实的 `object` 带目标、动作和回合，避免同一目标的多条关系事件互相覆盖。
- 这类事实来源为 `witnessed`，因为它来自游戏逻辑确认发生的事，不是玩家口述。

### 5.6 后续工作

- 更完整的日程系统：跨场景、跨 NPC 的全局时间线。
- 传闻来源链的结构化展示：当前已有 `origin` / `heardFrom` / `hops`，还没有完整的传播图。
- 向量检索：`TextSimilarity` 已提供无模型的本地 hash 向量和概念别名，事件/知识检索按关键词 + 向量混合排序，并保留 `matchReason`。后续可在不改结构化层的前提下替换为真实 embedding 模型或外部向量库；状态、来源、冲突规则仍由结构化层决定。

### 5.7 代码位置

| 文件 | 作用 |
| --- | --- |
| `src/MemoryBank.cpp` | `observeTurn`、`recordScheduleEvent`、`recordOverheard`、`hearGossip`、`recordRelationshipEvent`、`addSchedule`、`advanceSchedule` |
| `src/RelationshipBook.cpp` | `applyTurnFor`，按对象更新关系 |
| `src/ResponseGenerator.cpp` | 用当前对话对象更新关系 |
| `src/PromptBuilder.cpp` | 按当前对话对象注入关系块 |
| `tests/stage31_phase3_memory_test.cpp` | NPC 关系、日程、旁听、持久化 |
| `tests/stage32_schedule_gossip_test.cpp` | 日程触发、传闻传播链、跳数限制、来源持久化 |
| `tests/stage33_relation_event_test.cpp` | 显式关系事件、账本变化、事实持久化 |

## 6. 不做什么

- 不把玩家互动日志直接当角色记忆。日志是事件层，事实层要经过抽取。
- 不让小模型自由写记忆账本。模型可以生成对话，但事实写入由 C++ 规则和工具负责。
- 不把传闻写成事实。来源和置信度必须保留。
- 不删除旧版本。矛盾事实保留，状态改为 `superseded`。

## 7. 验证

```bash
cmake -B build_linux -DEDAI_ENABLE_LLAMA=OFF
cmake --build build_linux -j4
ctest --test-dir build_linux --output-on-failure
```

单独跑新场景：

```bash
./build_linux/scenario_eval --scenario testdata/scenarios/memory_facts.scn --mock
./build_linux/scenario_eval --scenario testdata/scenarios/life_memory.scn --mock
./build_linux/scenario_eval --scenario testdata/scenarios/relationship.scn --mock
```

Phase 1 的验收标准：

- 玩家说“我欠你三枚银币”，下一轮 Prompt 出现这条事实。
- 玩家说“碎星剑先放你这”，NPC 能在后续对话里记得。
- “听说……”进入“不确定”区，不被当成亲眼所见。
- 事实状态可以从 `active` 改为 `done`，且不再进入 active 检索。
- 没有模型时，Mock 场景和 CTest 全绿。

Phase 2 的验收标准：

- 玩家说“谢谢你救了我”，本轮 Prompt 出现“信任+1”。
- 玩家说“你骗了我”，信任下降、恩怨上升。
- “对不起”能降低恩怨，但不会自动恢复信任。
- 单值事实出现新版本时，旧版本状态为 `superseded`，不再进入 active 检索。
- 传闻不能覆盖亲眼所见。
- 每 10 回合生成一条 `impression` 事实。

Phase 3 基础接口的验收标准：

- `recordScheduleEvent` 写入的事件带 `eventType=schedule`、地点和时间。
- `recordOverheard` 同时写入 `overheard` 事件和 `source=rumor` 的 knowledge 事实。
- 旁听事实的文本带“你听<speaker>说”，不会被当成亲眼所见。
- `observeTurn("npc:mayor", ...)` 只改 NPC 对市长的关系，不改玩家关系。
- 关系、日程和旁听事实在 `flush`/`load` 后仍然存在。

Phase 3 传播与调度的验收标准：

- `advanceSchedule` 只触发到期事件，重复调用不重复写入。
- 玩家不在场时，日程事件仍写入，并带“玩家不在场”标记。
- 传闻每传一手置信度下降，`hops` 增加，`origin` 保持不变。
- 超过 `maxHops` 不再传播，传回 `origin` 被拒绝。
- 目标 NPC 已有同一事实时不重复写入。

Phase 3 关系事件的验收标准：

- `recordRelationshipEvent("npc:mayor", "help", ...)` 提高对市长的信任。
- `betray` 降低信任并增加恩怨，`apologize` 降低恩怨。
- `owe` / `repay` 分别增加和减少人情债。
- 每次调用都写入 `eventType=relation` 的事件和 `predicate=relation_event` 的事实。
- 关系事件在 `flush`/`load` 后仍然存在。
