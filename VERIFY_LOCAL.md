# EnhancedDialogueAI 本地真机验证清单

版本覆盖：17.2 意图两阶段工具、阶段 19 自然收尾、20 查询重写、21 LLM 摘要、22 动作描写、23 C++ 性能。
目标机：Win7 SP1 + TDM-GCC 10.3；真 GGUF 仅在 Ultra 5 226V（16GB）跑 llama.cpp。
云端 Mock 已全量 `total=36 pass=36 fail=0`；本清单用于本地真机确认同样行为。

默认开关全开：`enableEmote=on` 时 REPL 关闭流式，整段按 `[动作]/[对话]` 打印。
LLM 默认（17.6）：`nCtx=8192`、`nPredict=512`、`nThreads=2`、`nGpuLayers=0`。建议 `EDAI_N_CTX=8192`。
简洁约束默认关：`EDAI_ENABLE_BREVITY_HINT=1` 才打开。KV 前缀命中 stderr：`[KV] prefix cache hit, 复用 N tokens`（真 GGUF）。


## 0. 前置：构建

Mock（先确认回归）：

```
cmake -B build -DEDAI_ENABLE_LLAMA=OFF -G "MinGW Makefiles"
cmake --build build -j1
```

真推理（本清单 17.2/19–22 的 REPL 项）：

```
cmake -B build -DEDAI_ENABLE_LLAMA=ON -G "MinGW Makefiles"
cmake --build build -j1
```

模型：`models/qwen1_5-1_8b-chat-q4_k_m.gguf`。
启动：`build\edai.exe`（Linux：`./build/edai`）。
单测：`build\stage19_auto_end_test.exe` 等，均在 `build\` 下。

每轮 REPL 对话 stderr 会出现：

```
[性能] 本次 Prompt token=X，预算=Y，裁剪了 Z 条。
```

默认 `nCtx=8192` 时预算 `Y=6144`。看不到该行：先确认 `PromptBuilder::buildChatMl` 被调用，再查 stderr 是否被重定向。


## 验证点

### 1. 17.2 意图分类器（闲聊 → NONE）

功能名：`IntentClassifier::classify` / `parseOutput`

验证命令：

```
build\17_2_two_stage_tool_test.exe
```

预期输出：

```
[PASS] parse_none
[PASS] classify_none
[PASS] classify_one_call
```

失败排查：
- `parse_none` 失败：`parseOutput("NONE")` 仍命中 JSON 扫描，检查 `ActionParser` / `MemoryBank::parseSearchMemory`。
- `classify_none` 失败：Mock 队列被污染，或 `buildPrompt` 未包含 `NONE` 规则。
- 真机 REPL 闲聊（「今天天气怎么样」）若误触发工具：看 stderr 是否出现 `[任务触发]` / `[动作触发]` / `[工具触发]`；Intent Prompt 过长或模型把闲聊判成工具。

### 2. 17.2 两阶段 start_quest

功能名：阶段一 Intent JSON → 阶段二 C++ 执行 `start_quest` → 阶段三只生成自然语言

验证命令（单测）：

```
build\17_2_two_stage_tool_test.exe
```

验证命令（真机 REPL）：

```
build\edai.exe
/persona blacksmith
/cache clear
帮我打一把剑
```

预期输出（单测）：

```
[PASS] used_quest_tool
[PASS] quest_name
[PASS] quest_log
[PASS] final_no_json
[PASS] final_speech
[PASS] two_llm_calls_quest
[PASS] role_prompt_has_tool_result
```

stderr 含 `[任务触发] 开始任务: 打造碎星剑`。
最终 `text` 为自然语言（样例：「火候刚好，这把剑我来打。」）。
角色 Prompt 含 `【工具结果】已开始任务：打造碎星剑`。

真机 REPL：stderr 出现 `[任务触发] 开始任务: ...`；玩家可见回复为自然语言。LLM 调用两次（意图一次 + 角色一次）。

失败排查：
- 只有一轮生成、无 `[任务触发]`：Intent 输出 `NONE` 或 JSON 字段不是 `quest`。真机可先 `/emote off` 减少 Prompt 干扰。
- 回复里出现 `{` / `start_quest`：阶段三 Prompt 仍含工具协议。检查 `PromptBuilder::buildChatMl` 是否把 `toolResults` 写成 `【工具结果】`，确认已去掉 `toolProtocolBlock` / `fewShotBlock`。
- 只触发日志、记忆无 `【任务】开始任务：`：`enableMemoryBank` 被关，或 `appendMemory` 失败。

### 3. 17.2 两阶段 add_item

功能名：Intent `add_item` → C++ 发物品 → 角色自然语言

验证命令：

```
build\17_2_two_stage_tool_test.exe
```

真机 REPL：

```
/persona blacksmith
/cache clear
给我一把铁剑
```

预期输出：
- 单测 `[PASS] used_action_tool` / `action_item` / `item_speech`
- stderr：`[动作触发] 当前对话对象获得了: 铁剑`
- 最终回复自然语言（样例：「拿好这把剑。」）

失败排查：
- JSON 字段必须是 `"item"`。模型写成 `"name"` 时 `parseAddItem` 不命中。
- 意图阶段消耗引擎第一次 `generate`；角色阶段用第二次。真机若只说了一句空话：看 `nPredict` 是否被意图 JSON 占满（意图走 `generate()` 非流式）。

### 4. 17.2 两阶段 search_memory

功能名：Intent `search_memory` → `MemoryBank::search` → `【工具结果】` 注入阶段三

验证命令：

```
build\17_2_two_stage_tool_test.exe
```

真机 REPL（先写入记忆再问）：

```
/persona mayor
/cache clear
这把剑就叫碎星吧
那把剑叫什么？
```

预期输出：
- 单测 stderr：`[工具触发] 正在检索记忆: 碎星`
- `recalledMemories` 含先前写入的句子
- 最终回复自然语言，含「碎星」一类内容
- 无命中时 `【工具结果】未找到相关记忆`

失败排查：
- 无 `[工具触发]`：Intent 未判 `search_memory`，或 `EDAI_DISABLE_FUNCTION_CALL=1` / `EDAI_DISABLE_MEMORY_BANK=1`。
- 有触发、角色否认：冷/温压缩过狠或检索 query 与原文分词对不上。用 `/memory dump`、`/memory search 碎星` 核对层文件。

### 5. 17.2 角色 Prompt 只走自然语言通道

功能名：`PromptBuilder::buildChatMl(..., toolResults)`

验证命令：同上 `17_2_two_stage_tool_test.exe` 第 2 段

预期输出：

```
[PASS] role_no_tool_protocol
[PASS] role_no_json_anchor
[PASS] role_no_fewshot
[PASS] tool_result_injected
```

失败排查：
- `role_no_json_anchor` 失败：system 段仍有「只输出 JSON」。17.2 后工具协议只存在于 `IntentClassifier::buildPrompt`。
- 流式泄漏 JSON：阶段一走 `engine_->generate()`，禁止把意图输出接到 `onToken`。`main.cpp` 里 `enableEmote` 时回调为空，整段打印 `displayText`。

### 6. 阶段 19 意愿 <10 具名拒绝

功能名：`Persona::refusesTalk()`（`< 10`）+ `talkRefusedReply(name)`

验证命令（单测）：

```
build\stage19_auto_end_test.exe
```

真机 REPL：

```
/state willingness set 9
你好
```

预期输出：
- 单测：`w9_refuses` / `w5_named_reply`，回复 `（农民老汉 挥了挥手）我还有点事，回头再聊。`
- 真机默认村长：`（村长 挥了挥手）我还有点事，回头再聊。`
- `GenerateMode::TalkRefused`，不调用 LLM（无新的 `[性能]` 行来自本轮拼装后的生成；本轮在步骤 4 返回）
- `/state willingness` 仍为 9（拒绝轮不扣意愿）

失败排查：
- 阈值写成 `<= 0`：旧文档。现行代码是 `< 10`；`willingness=10` 仍可聊。
- 回复仍是「（NPC 挥了挥手）」：走了无参 `talkRefusedReply()`，`ResponseGenerator` 未传 `persona->name()`。
- 仍去调 LLM：步骤 4 `refusesTalk()` 未生效，检查 `setPersona`。

### 7. 阶段 19 软/硬收尾提示 + 关键词置 0

功能名：`Persona::autoEndHint()` 经 `formatStructuredPrompt()` 注入；`applyNaturalEnd` 命中收尾词则意愿置 0

验证命令：

```
build\stage19_auto_end_test.exe
```

真机 REPL：

```
/state willingness set 40
还能再聊会儿吗
```

预期输出：
- `w=80`：Prompt 含「你心情不错」，无收尾提示
- `w=40`：Prompt 含「主动找理由结束对话」
- `w=15` 或 `w=10`：Prompt 含「直接用一两句话收尾」
- `w=40` 且模型回复含「再见 / 回头聊 / 先走了 / 改天 / 该去干活 / 天色不早」之一：stderr `[对话结束] NPC 主动结束了对话`，意愿变为 0
- `w>=60` 即使回复含这些词，意愿保持不变

失败排查：
- Prompt 无提示：`autoEndHint()` 未拼进 `formatStructuredPrompt()`。
- 有词不置 0：`applyNaturalEnd` 未在 LLM/模板回退路径调用，或意愿已被判定 `>=60`。
- 关键词误伤闲聊：词表只有上列 6 个；「改天」出现在正常介绍里也会置 0，属现行设计。

### 8. 阶段 19 `/state willingness reset`

功能名：调试指令把意愿拉回 100

验证命令：

```
/state willingness set 12
/state willingness reset
/state willingness
/help
```

预期输出：

```
已设置对话意愿=12
已设置对话意愿=100
对话意愿=100
```

`/help` 含 `/state willingness reset`。

失败排查：
- 「当前无已加载角色」：`personaLoaded=false`。先确认启动已加载 `data/personas/mayor.txt`。
- `/help` 无此行：`DebugCommands::helpText()` 未同步。

### 9. 阶段 20 错字查询重写

功能名：`QueryRewriter::search`，`top1 score < 3` 才 LLM 重写

验证命令（单测）：

```
build\stage20_query_rewrite_test.exe
```

真机 REPL：

```
/cache clear
摩法学院在哪
```

预期输出：
- 单测：`typo_rewritten`，关键词 `魔法学院 位置 路线`，stderr `[查询重写] 触发重写 query=[摩法学院在哪] keywords=[魔法学院 位置 路线]`
- 真机 stdout：`检索查询: ...`（仅发生重写时打印），随后 `检索[0]: score=...` 命中含「魔法」的句子
- Mock 对「摩法」固定返回 `魔法学院 位置 路线`；真模型应输出 3–5 个空格分隔关键词

失败排查：
- 无 `检索查询:`：直搜 `top1 >= 3`，或 `EDAI_DISABLE_QUERY_REWRITE` 已开，或引擎未就绪（stderr `[查询重写] 引擎未就绪，退回直接检索`）。
- 重写失败：stderr `[警告] 查询重写失败：...`（空输入 / 未配置引擎 / 空关键词）。模型回显了 Prompt 原文时 `parseKeywords` 丢弃。
- 阈值：`QueryRewriter::kScoreThreshold = 3`。

### 10. 阶段 20 高分命中跳过重写

功能名：精确命中短路

验证命令：

```
build\stage20_query_rewrite_test.exe
```

真机 REPL：

```
今天天气很好吗
```

（知识库有「村里果园以苹果闻名。」也可试 `村里苹果`）

预期输出：
- 单测 stderr：`[查询重写] 精确命中 score=N，跳过重写`（N≥3）
- 不增加 LLM 调用，无 `检索查询:` 行
- 命中句保持直搜结果（样例：「今天天气很好」）

失败排查：
- 高分仍重写：`enableRewrite=false` 未传到 `search`，或 `originalTopScore` 未取 `hits.front().score`。
- 真机「苹果」被 lorebook 命中但 KB score 仍 <3：会走重写，属分词分数问题，用 `/lore 苹果` 与检索行对照。

### 11. 阶段 20 `/query rewrite` 与开关

功能名：调试重写 + `EDAI_DISABLE_QUERY_REWRITE`

验证命令：

```
/query rewrite 摩法学院在哪
/help
```

关开关后重启：

```
set EDAI_DISABLE_QUERY_REWRITE=1
build\edai.exe
摩法学院在哪
```

预期输出：

```
重写关键词: 魔法学院 位置 路线
```

`/help` 含 `/query rewrite <text>`。
关开关后同一句无 `检索查询:`、无 `[查询重写] 触发重写`。

失败排查：
- `查询重写失败。`：`ctx.engine` 未注入（`DebugContext.engine`），或模型返回空。
- 环境变量不生效：只有 `1/true/TRUE/on/ON/yes/YES` 才关闭；`0` / `false` 保持开启。

### 12. 阶段 21 `/memory summary_test`

功能名：`MemorySummarizer` 温≤30 字、冷≤15 字

验证命令：

```
/memory summary_test 玩家说碎星剑还放在村口仓库，镇长答应今晚亲自去看一眼，顺便问问苹果园今年的收成。
```

单测：

```
build\stage21_llm_summary_test.exe
```

预期输出：

```
温摘要(N字): ...
冷摘要(M字): ...
```

N≤30，M≤15。Mock 取原文前 15 字，超长加 `...`。
`/help` 含 `/memory summary_test <text>`。

失败排查：
- `摘要失败。`：引擎未就绪。stderr 为 `[警告] 温记忆摘要失败：...` 或 `冷记忆摘要失败：...`。
- 字数超限：`parseSummary` 未走 `clampUtf8`。字数按 `Tokenizer::splitUtf8Chars` 计。

### 13. 阶段 21 分层压缩走 LLM 摘要 / 关开关回退规则

功能名：`MemoryBank::applyWarmSummary` / `applyColdSummary`

验证命令（单测，已覆盖 30 轮压缩）：

```
build\stage21_llm_summary_test.exe
```

真机 REPL（制造超过热窗的对话后）：

```
/memory compress
/memory warm
/memory cold
```

关开关：

```
set EDAI_DISABLE_LLM_SUMMARY=1
```

预期输出：
- 开 LLM：热层 = 10，温层上限 20，冷层 >0；温条 ≤30 字，冷条 ≤15 字
- 关开关：冷层规则摘要带前缀 `曾记得：`，LLM 回调不被调用
- 回调失败时 stderr `[警告] 温/冷记忆摘要失败：...`，然后回退规则截断（温截 24 字，冷 `曾记得：` + 各 12 字）

失败排查：
- 热层不是 10：`kHotWindow=10`，高权重（恐惧 0.9 / 愉悦/愤怒 0.8）多留 10 轮。
- 开了开关仍出现 `曾记得：`：`setEnableLlmSummary(true)` 未接，或回调返回空触发回退。`MemoryBank` 默认 `enableLlmSummary_=false`，由 `main.cpp` 按 flags 注入。

### 14. 阶段 22 括号动作解析与打印

功能名：`ResponseGenerator::parseEmote` / `applyEmote`；Prompt `emoteInstruction()`

验证命令：

```
build\stage22_emote_test.exe
```

真机 REPL：

```
/emote on
/persona blacksmith
/cache clear
炉火怎么样
```

预期输出（单测样例）：
原文 `（擦了擦汗）这炉火太旺了，你稍微等等。` →

```
[动作] 擦了擦汗 / [对话] 这炉火太旺了，你稍微等等。
```

Prompt 含：「你可以用括号 () 或 （） 来描写你的动作或神态」「5 字以内」「这一轮必须换一个动作」。
半角 `(点了点头)` 同样可解析。
真机：模型若输出括号，控制台为 `[动作] ... / [对话] ...`；无括号则原样打印。开 emote 时不流式。

失败排查：
- Prompt 无动作规则：`enableEmote=false`。
- 有括号但整段原样：`main.cpp` 打印了 `reply.text` 而非 `displayText`。
- 中文括号截断：UTF-8 `（` / `）` 必须按多字节匹配，禁止按单字节找 `)`。

### 15. 阶段 22 记忆只存对话

功能名：步骤 10 回写 `emoteDialogue`

验证命令：单测 `stage22_emote_test`；真机：

```
/emote on
（对话一轮带动作后）
/memory dump
```

预期输出：
- 记忆文本含「这炉火太旺了，你稍微等等。」
- 不含「擦了擦汗」、不含 `（` / `(`
- `/emote off` 后原文整段入记忆（含括号）

失败排查：
- 记忆含动作：`emitMemoryWriteback` 未按 `flags_.enableEmote` 取 `emoteDialogue`。
- 动作为空时 `emoteDialogue` 回退为整段 `text`（无括号可拆时保持原样），属现行设计。

### 16. 阶段 22 `/emote` 开关与环境变量

功能名：`FeatureFlags.enableEmote` / `EDAI_DISABLE_EMOTE`

验证命令：

```
/emote off
/emote on
/help
```

```
set EDAI_DISABLE_EMOTE=1
build\edai.exe
```

预期输出：

```
动作描写=off
动作描写=on
```

`/help` 含 `/emote on`、`/emote off`。
环境变量关闭后启动：Prompt 无括号动作规则，回复原样打印且原样入记忆。

失败排查：
- 改 `/emote` 后 Prompt 仍旧：`cmdEmote` 必须 `generator->setFlags`（会同步到 `PromptBuilder`）。
- 关 emote 后仍不流式：还需要 `enableStreaming=on`。两者同时为 on 且 emote off 才会 `onToken` 直打。

### 17. 阶段 23 Prompt token 缓存与性能日志

功能名：`PromptBuilder::estimateTokens` 缓存；`lastPromptTokens` / `lastBudgetTotal` / `lastTrimmedEntries`

验证命令：

```
build\stage23_perf_test.exe
```

真机：任意一句对话后看 stderr。

预期输出（单测）：

```
tokenize calls=1 cacheHits=1
stage23 perf: PASS
```

stderr 格式固定：

```
[性能] 本次 Prompt token=X，预算=Y，裁剪了 Z 条。
```

同一字符串第二次 `estimateTokens` 不再增加 `Tokenizer::tokenizeCallCount`。
超预算全局兜底顺序：lore → refs → window/history → memory/tool/game → userBlock → persona。

失败排查：
- 无 `[性能]`：`buildChatMl` 末尾 `std::cerr` 被重定向，或走了 TalkRefused/SecurityBlocked（未拼 Prompt）。
- `tokenize calls>1`：缓存键含地址/未 `resetTokenEstimateCache` 前的脏状态。
- 人设被先砍：兜底顺序被改回旧逻辑。硬裁剪仅 `nCtx>=1024`。

### 18. 阶段 23 知识倒排缓存 + MemoryBank 即时落盘

功能名：`KnowledgeBase` `unordered_map` 倒排 + 同 query 缓存；`MemoryBank` 保持 `ofstream` append + `flush()`

验证命令：

```
build\stage23_perf_test.exe
```

真机：对话后直接打开 `memory_bank_<角色>.txt`（默认角色 `村长` → `memory_bank_村长.txt`）。

预期输出：
- 二次 `search("碎星剑", 3)`：`lastSearchUsedCache()==true`，`invertedLookupCount` 不变
- `appendMemory` + `flush()` 后文件立刻能读到该行
- 进程正常退出时析构 `flush()`

失败排查：
- 二次仍走倒排：query 或 topK 不一致；`load*` / `clear` 必须失效缓存。
- 测试读盘为空：少了 `flush()`。层文件仍在 `compressLayers` 后 `rewriteLayerFiles`。
- 拷贝 MemoryBank：类禁拷贝，避免双份 `ofstream`。


## 建议执行顺序

1. Mock 全量：逐个跑 `build\stage*_test.exe` 与 `build\17_2_two_stage_tool_test.exe`（期望 36/36）。
2. 真机开 llama：按本清单 2→6→9→12→14 走一遍 REPL。
3. 红线回归：`stage9_memory_bank_test`、`stage9_memory_tool_test`、`stage10_auto_memory_test`、`stage10_state_tool_test`、`stage17_game_context_test`、`stage18_security_order_test`、`stage19_auto_end_test`。

更完整的模块说明见 当前工作区 内的 `/Hello1.txt` 的 E/H/I/L/P 节。
