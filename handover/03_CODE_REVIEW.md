# 代码审查报告

审查基线：`main` @ `ad21a21`（v0.2.0）  
审查范围：`include/`、`src/`、`platform/`、`tests/`、`tools/`、`schemas/`、`docs/`、`CMakeLists.txt`、`training/`  
审查方式：逐模块阅读 + 编译器警告 + GCC `-fanalyzer` + 全量测试 + ASan/UBSan + 场景 eval + SFT 校验

> P0 后续（`framework/p0-context-trace`）：新增 context trace 与 schema 版本。
> P1 后续（`framework/p1-context-assembler`）：ContextAssembler、6 份 golden
> prompt、trace JSON、文件 schema 头与迁移测试。
> P2 后续（`framework/p2-context-budget`）：全局兜底按 ContextPriority
> 裁剪，新增 `stage41_priority_budget_test`，`hard_cap` golden 更新为
> 预算内版本。当前 `roadmap/p2-hybrid-forgetting` 的 CTest/ASan 均为
> 58/58。下文 52 个用例是硬化基线的审查记录，
> 保留作为历史对照。

## 1. 结论

**默认构建路径没有发现阻断级（Critical）缺陷。**

当前代码的“主链路”是通的：

- 52 个 CTest 用例全部通过。
- 52 个用例在 ASan + UBSan 下全部通过。
- 24 个场景、144 个检查全部通过。
- SFT 38 行全部通过规范校验。

交接后的硬化已经修复 R-01、R-03、R-04、R-05、R-06、R-07、R-08、R-09，
并基本处理 R-02 / R-10。剩余主要风险是：

1. 记忆持久化已有原子写和 CLI 单写者锁；直接调用库的宿主仍需自己加锁（R-02）。
2. 记忆写回失败现在通过 `GenerateResult::persistenceDegraded` 上报，但调试/辅助路径仍以日志为主（R-10）。
3. 真实模型、CI、并发和长跑仍未验收（R-11 至 R-14）。

这是一份 **Alpha 交接**，不是生产验收。

## 2. 验证记录

### 2.1 编译与静态检查

默认构建源码（排除 `legacy_extract`）：

```text
g++ -std=c++17 -Iinclude -Wall -Wextra -Wpedantic -fanalyzer -fsyntax-only
结果：0 errors，0 warnings（硬化后 `hasItem` 警告已清理）
```

`src/EnhancedDialogueAI.cpp` 是原始归档代码，**不参与默认构建**：

```text
CMakeLists.txt: add_library(legacy_extract OBJECT EXCLUDE_FROM_ALL ...)
```

用 GCC 14 直接语法检查该文件会出现 12 个错误，其中包含把 `template`
当作变量名的问题。它不应被当作当前实现的一部分。

### 2.2 测试

当前归档环境里 `ctest` 不在 PATH，因此按 `build_linux/CTestTestfile.cmake`
中生成的命令逐条执行，结果等价：

```text
52 / 52 passed
```

另外用 `build_san` 的 ASan + UBSan 构建执行同样的 52 个用例：

```text
52 / 52 passed
```

### 2.3 场景与 SFT

```text
scenario_eval --mock --scenario-dir testdata/scenarios
24 scenarios / 24 passed
144 checks / 144 passed

validate_sft.py /tmp/handover_sft.jsonl
validated 38 rows, bad 0
```

### 2.4 未验证项

- 真实 Qwen2.5-0.5B/1.5B GGUF 的 JSON 遵循率、角色一致性、记忆召回、延迟。
- `EDAI_ENABLE_LLAMA=ON` 在当前环境的完整构建/运行验收。
- Windows / MinGW / Win7 回归。
- 多进程并发、崩溃恢复、长跑记忆膨胀。

## 3. 问题分级

| 编号 | 级别 | 问题 | 位置 | 状态 |
| --- | --- | --- | --- | --- |
| R-01 | Medium-High | 模型生成的工具参数/状态值进入 Prompt 前未统一中和 | `ResponseGenerator` / `PromptBuilder` / `JsonReply` | Fixed |
| R-02 | Medium | 记忆文件整文件重写，非原子、无锁、失败可能被忽略 | `MemoryBank` / `MemoryFacts` / `RelationshipBook` | Fixed for CLI（原子写 + 单写者锁；库调用方需自行加锁） |
| R-03 | Medium | 缓存文件加载对 `count/keyLen/valueLen` 无上限 | `IntelligentCache::loadFromFile` | Fixed |
| R-04 | Medium | `MemoryFacts` / `RelationshipBook` 直接构造时 role 未做路径组件清洗 | `MemoryFacts.cpp:111` / `RelationshipBook.cpp:41` | Fixed |
| R-05 | Medium | `Persona::save` 会把运行时 affection/state 写回 persona 配置 | `Persona.cpp:170-178` | Fixed |
| R-06 | Medium | 安全拦截前已把用户输入写入 MemoryBank | `main.cpp:296` | Fixed |
| R-07 | Low-Medium | 缓存检查早于越狱检测 | `ResponseGenerator.cpp:160-192` | Fixed |
| R-08 | Low | `hasItem` 设置后未使用，事实抽取可能重复生成 promise | `MemoryFacts.cpp:571-587` | Fixed |
| R-09 | Low-Medium | cold 层和事实层没有硬上限，长跑会持续增长 | `MemoryBank` / `MemoryFacts` | Fixed（cold=100，facts=256） |
| R-10 | Low | 多处文件写入返回值被忽略，持久化失败可能静默 | `MemoryBank::persistNewRecord` 等 | Partial（关键路径已检查；记忆写回失败通过 `persistenceDegraded` 上报） |
| R-11 | Low | `legacy_extract` 源文件不可编译，容易误用 | `src/EnhancedDialogueAI.cpp` | Open |
| R-12 | Low | 真实模型、CI、打包、并发均未验收 | 工程面 | Open |
| R-13 | Low | CJK token 估算偏保守，可能浪费上下文 | `MemoryBank::estimateTokens` / `Tokenizer` | Open |
| R-14 | Low | 场景 eval 默认只跑 Mock，真实模型没有固定 holdout | `CMakeLists.txt` / `training/README.md` | Open |

## 4. 重点问题详情

### R-01：模型生成内容进入 Prompt 的注入面

**级别：Medium-High**

用户输入已经在 `InputValidator::validate` 中做了：

- UTF-8 字符长度限制
- ASCII 控制字符清理
- `<|im_start|>` / `<|im_end|>` / `<|endoftext|>` 中和

`PromptBuilder` 也对最终 `userBlock` 调用了 `InputValidator::neutralizeChatMl`。
但以下内容仍然会进入 system prompt 或 ChatML 结构：

1. 工具参数
   - `IntentClassifier` 从模型输出中解析 `query/item/quest`。
   - `ResponseGenerator` 把它拼成 `toolResults`。
   - `PromptBuilder.cpp:401-405` 生成 `【工具结果】`，在 `:570-571` 注入，
     没有再次中和。

2. JSON `state`
   - `JsonReply` 把 `state` 值写入 `GameContext`。
   - `PromptBuilder.cpp:395-398` 用 `GameContext::describe()` 生成
     `【当前场景】`，没有中和。
   - `StateParser` 的自由文本兼容路径同样会把解析出的 state 写入 `GameContext`。

3. 数据文件内容
   - `persona`、`lorebook`、知识库、参考资料来自本地文件。
   - 当前把它们当可信内容；如果未来允许模组作者/玩家上传，也会成为注入面。

**影响**

- 恶意模型输出（或未来不可信数据文件）可以插入 `<|im_end|>` 等 token，
  改变 system/user/assistant 边界。
- 也可能通过 `state` 值影响后续 Prompt 的语义。

**建议**

- 在 `PromptBuilder` 的最终组装阶段，对 `gameBlock`、`toolResultBlock`、
  `refsBlock`、`loreBlock` 统一调用 `InputValidator::neutralizeChatMl`。
- 更稳妥的做法是给所有“从模型/外部进入 Prompt”的字段定义一个
  `PromptSafeText` 边界，而不是依赖每个调用方记得清洗。
- 为以下场景补回归测试：
  - 工具参数包含 `<|im_end|>`
  - state 值包含 `<|im_end|>`
  - 知识库/世界书包含特殊 token（如果未来允许不可信数据）

### R-02：记忆持久化不是事务性的

**级别：Medium**

相关位置：

- `MemoryBank::rewriteFile`：`src/MemoryBank.cpp:1397-1409`
- `MemoryBank::rewriteLayerFile`：`:1539-1559`
- `MemoryBank::persistNewRecord`：`:1427-1465`
- `MemoryFacts::flush`：`src/MemoryFacts.cpp:175-198`
- `RelationshipBook::flush`：`src/RelationshipBook.cpp:92-107`

现状（已硬化）：

- 关键持久化路径已统一走 `edai::atomicWriteFile`：临时文件 + `fsync` + `rename`。
- `edai` 启动时对 `data/saves/<role>.lock` 加非阻塞排他锁；第二个进程会退出。
- `MemoryBank::persistenceHealthy()` 汇总记忆/事实/关系的写入状态，
  `GenerateResult::persistenceDegraded` 会把失败上报给宿主。
- 仍未实现写前备份和崩溃后的自动恢复。
- 直接链接库的调用方仍需自己保证同一角色只有一个写者。

**影响**

- 原子写已避免“空文件/半截文件”，但没有写前备份，覆盖后无法回滚。
- CLI 已阻止两个进程同时写同一角色；绕过 CLI 的库调用仍可能互相覆盖。
- 磁盘满/权限变化时，关键记忆写回会通过 `persistenceDegraded` 暴露。

**后续建议**

- 增加写前备份或 journal，支持崩溃后的回滚/恢复。
- 如果未来提供 HTTP/IPC 接口，改为单写者队列或数据库。

### R-03：缓存文件加载没有长度上限

**级别：Medium**

`IntelligentCache::loadFromFile`：

- 先读 `count`。
- 再读 `keyLen`、`valueLen`。
- 直接 `std::string::assign(n, '\0')` 并 `read`。

如果 `cache.dat` 损坏或被替换，`count`/长度可以是极大值，导致：

- 巨额内存分配
- 长时间循环
- 进程 OOM

**建议**

- 对 `count` 设上限（例如 `maxEntries_`）。
- 对 `keyLen`/`valueLen` 设上限（例如 1 MB / 4 MB）。
- 用文件大小做交叉校验。
- 读取失败时丢弃缓存并重建，而不是继续。

### R-04：直接构造事实/关系对象时的路径组件

**级别：Medium**

`MemoryBank` 会用 `sanitizeRole` 把 role 变成 ASCII 安全字符串：

```text
MemoryBank::sanitizeRole -> 只保留 alnum/_/-
```

但 `MemoryFacts` 和 `RelationshipBook` 的公共构造函数直接接收 role：

```cpp
filePath_ = directory_ + "/memory_facts_" + sanitizeField(role_) + ".txt";
filePath_ = directory_ + "/relationship_" + sanitizeField(role_) + ".txt";
```

`sanitizeField` 只处理 `|`、换行和 ChatML，不处理 `/`、`\`、`..`。

**影响**

- 通过 `MemoryBank` 使用时是安全的。
- 如果未来有代码直接构造 `MemoryFacts("../../x")` 或
  `RelationshipBook("../../x")`，可以写出预期目录。
- 目前属于 API 误用风险，不是默认路径漏洞。

**建议**

- 在 `MemoryFacts`/`RelationshipBook` 内部增加 `safeFileComponent()`。
- 或者在头文件里把 role 参数注释为“必须是已清洗的 role”，并提供工厂函数。

### R-05：`Persona::save` 把运行时状态写回配置

**级别：Medium**

`Persona::save` 末尾写入：

```cpp
out << "affection=" << affection_ << "\n";
out << "state=" << currentState_ << "\n";
```

而 `AGENTS.md` 的设计是：

```text
Persona::saveState/loadState: runtime state lives in data/saves/<role>.state,
never in data/personas/*.txt.
```

`DebugCommands::cmdPersonaEdit` 在编辑当前角色时会调用 `Persona::save`，
所以一次 `/persona edit` 可能把当前好感度/状态写进人设文件。

**影响**

- 人设文件不再是纯配置。
- 下次加载会带上上次运行状态，和 `data/saves` 的 state 形成双写。
- 测试 `stage10_state_tool_test` 目前依赖 `save` 保留 state，说明这是
  历史兼容行为，不是单纯笔误。

**建议**

- 明确区分 `saveConfig` 与 `saveState`。
- `saveConfig` 不写 affection/state；如果必须保留，写入
  `initialAffection` 而不是当前值。
- 更新测试，把运行时状态只通过 `saveState/loadState` 验证。

### R-06：安全拦截前写入用户记忆

**级别：Medium**

`main.cpp:296`：

```cpp
memoryBank.appendMemory("user", checked.sanitizedInput, emotion);
```

这一步发生在 `generateWithContext` 之前。越狱检测在
`ResponseGenerator` 内部（Step 3），所以被安全拦截的输入仍然会进入
长期记忆。

**影响**

- 恶意输入会污染角色记忆，后续可能被检索出来。
- 虽然不会生成回复，但“NPC 记得玩家说过越狱话”本身可能不符合产品预期。

**建议**

- 先让 `ResponseGenerator` 返回安全结果，再决定是否写入 user 记忆。
- 或者在 `GenerateResult` 里增加 `securityBlocked`，REPL 根据它跳过写回。
- 加场景：越狱输入后 `/memory search` 不应命中该输入。

### R-07：缓存检查早于越狱检测

**级别：Low-Medium**

`ResponseGenerator::generateWithContext` 的顺序：

```text
Step 1 输入校验
Step 2 缓存检查
Step 3 越狱检测
```

缓存 key 包含 `flags_.describe()`，所以安全开关变化会换 key。
正常配置下，被拦截的输入不会进入缓存；但从防御顺序上，建议把
安全检测放在缓存之前，避免未来缓存 key 变更或旧缓存迁移造成绕过。

**建议**

- 将 Step 3 前移到 Step 2 之前。
- 或者至少在缓存命中分支里再执行一次 `checkSecurity`。

### R-08：`hasItem` 未使用

**级别：Low**

`MemoryFacts.cpp:571`：

```cpp
bool hasItem = false;
...
hasItem = true;
```

之后没有读取。编译器给出 `-Wunused-but-set-variable`。

可能意图是：物品已抽取时不要再生成 promise。当前逻辑只检查
`hasDebt`，所以“给你一把剑，下次再来”这类输入可能同时产生
`item` 和 `promise`。

**建议**

- 明确语义后使用 `hasItem`，或删除变量。
- 加一个“物品 + 下次”输入的事实抽取测试，固定预期。

### R-09：cold 层和事实层没有硬上限

**级别：Low-Medium**

- `records_` 有 `kMaxRecords = 100`。
- `warm_` 有 `kWarmMax = 20`。
- `cold_` 在 `compressLayers` 中只追加，没有上限。
- `MemoryFacts::facts_` 在 `addOrUpdate` 中只追加，没有上限。
- `RelationshipBook` 按目标增长，通常可控，但也没有上限。

长时间运行后：

- cold 文件持续增长。
- 事实文件持续增长。
- 检索/格式化成本随之增长。

**建议**

- 给 cold 层加数量上限，或按 importance/age 做二次压缩。
- 给事实层加“每角色最大事实数”，超限时优先保留 active/high-importance。
- 加长跑测试（例如 1000 轮 Mock）观察文件大小和检索延迟。

### R-10：写入失败返回值被忽略

**级别：Low**

现状（已部分硬化）：

- `MemoryBank::persistNewRecord` 会检查 `rewriteFile/rewriteLayerFiles`。
- `MemoryBank::persistenceHealthy()` 汇总记忆/事实/关系的写入状态。
- `ResponseGenerator::emitMemoryWriteback` 失败时设置
  `GenerateResult::persistenceDegraded`，`main` 会打印告警。
- 调试命令、部分辅助写路径仍以日志为主，没有统一错误码。

**影响**

- 关键对话记忆写回失败不再静默，宿主可以显示“未完整保存”。
- 辅助数据写入失败仍可能只在日志中可见。

**后续建议**

- 把剩余写路径统一为 `bool`/错误码，并补结构化日志。
- 如果宿主需要重试，给 `GenerateResult` 增加可机器读取的错误类别。

### R-11：legacy 源文件不可编译

**级别：Low**

`src/EnhancedDialogueAI.cpp` + `include/EnhancedDialogueAI.h` 是原始
Word 文档拆出来的归档代码，当前用 `legacy_extract` 目标
`EXCLUDE_FROM_ALL` 排除在默认构建之外。

GCC 14 下直接编译会出现：

- `template` 被当作变量名
- `INT_MAX` 缺少 `<climits>`
- `min(int, size_t)` 类型不匹配
- `accessCount++` 在 const 对象上

**建议**

- 移到 `legacy/` 目录，或删除，避免新人误以为它是当前实现。
- 如果保留，明确标注“仅存档，不可编译”。

### R-12：工程面缺口

**级别：Low（但交接必须知道）**

- 没有 `.github/workflows`，没有 CI。
- 没有 `install()` / 打包 / 版本化配置迁移。
- 没有 HTTP/IPC 适配层。
- 真实模型没有固定 holdout 评测。
- Windows/MinGW 路径存在，但当前环境未回归。

### R-13：CJK token 估算偏保守

**级别：Low**

`MemoryBank::estimateTokens` 对非 ASCII 字符按 2 token 计；
`PromptBuilder::estimateTokens` 使用 Tokenizer 的 unigram + bigram 总数。
对中文来说，这通常高于 Qwen 实际 token 数，属于“安全但浪费上下文”。

**建议**

- 如果接入真实模型，使用 llama.cpp tokenizer 做精确预算，或至少按模型
  实测校准一个系数。
- 在预算日志里同时输出估算值和实际 token 数，便于调参。

### R-14：场景 eval 默认只跑 Mock

**级别：Low**

`CMakeLists.txt` 的 `scenario_eval_test` 固定使用 `--mock`。
这保证 CI 无模型可跑，但不能证明真实模型质量。

**建议**

- Mock 作为 CI 必跑。
- 另建 `testdata/scenarios_holdout` 和真实模型 nightly/手动评测。
- 记录 JSON 合法率、记忆命中率、事实错误率、关系变化准确率、延迟。

## 5. 建议的修复顺序

1. [x] **R-01**：统一 Prompt 安全边界 + 回归测试。
2. [x] **R-02**：原子写 + CLI 单写者锁；剩余写前备份/恢复。
3. [x] **R-03**：缓存加载上限。
4. [x] **R-06 / R-07**：安全顺序与记忆污染。
5. [x] **R-04 / R-05**：API 路径和配置/状态分离。
6. [x] **R-08 / R-09**；[~] **R-10**：关键路径已上报 `persistenceDegraded`，辅助路径待统一。
7. [ ] **R-11 / R-12 / R-13 / R-14**：归档整理、CI、真实模型验收。

回归测试：`tests/stage34_prompt_injection_test.cpp` 覆盖 Prompt 边界、工具参数、
state、缓存重检和 `wouldBlockInput`；`stage35_file_lock_test.cpp` 覆盖单写者锁；
`stage36_persistence_health_test.cpp` 覆盖写失败降级；`stage6_cache_test` 覆盖损坏缓存上限；
`stage10/29/30` 覆盖运行时状态分离和路径组件清洗。

## 6. 审查声明

- 本报告基于当前仓库静态阅读和本地可执行验证。
- 没有做真实模型质量评估，也没有做多进程/崩溃注入测试。
- “通过”只代表当前 Mock/场景/规范链路通过，不代表生产安全或模型效果达标。
