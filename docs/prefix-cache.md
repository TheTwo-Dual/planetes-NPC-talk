# Prefix cache 与 CPU prefill 优化设计

## 1. 问题提取

实测基线：Index-1.9B，`n_ctx=4096`，完整场景 Prompt 约 1305 tokens，
4 vCPU 下单轮约 18–20 秒。主要成本是 prefill，不是 decode。

已确认的根因按影响排序：

1. **辅助调用污染主 KV cache**
   `IntentClassifier` 与主回答共用 `LlamaCppEngine`。工具回合先跑一个短分类
   Prompt，`cachedPromptTokens_` 被覆盖，主 Prompt 只能复用 9 个 token。

2. **动态内容出现在 Prompt 前部**
   即使不开工具，`Persona` 里的好感度/情绪/对话意愿、以及按玩家输入重排的
   人生记忆也会在约 386 tokens 处打断前缀。

3. **首轮没有前缀可复用**
   首轮必须完整 prefill 1305 tokens。前缀缓存只能优化后续回合，不能优化首轮。

4. **Index 的 KV 是 F16，不是量化 KV**
   36 层、16 KV heads、head_dim 128，2048 ctx 的 KV 为 576 MiB，
   8192 ctx 为 2304 MiB，与 F16 完全一致。量化 KV 的 turboprefill 类补丁
   对当前配置没有收益。

5. **默认配置不适合 CPU**
   `n_ctx=8192` 超过 Index 训练上下文 4096；`n_threads=2` 未用满可用核心。

## 2. 设计目标

- 不换模型，保留 Index-1.9B 的中文角色表现。
- 不引入 llama-server，不改变现有 C++ API 的使用方式。
- 工具调用继续可用。
- 让后续回合的主 Prompt 前缀可复用，并让辅助调用不再驱逐主缓存。
- 保持 Prompt 内容和预算裁剪行为可解释、可测试。
- 不在本轮引入量化 KV、LoRA 或 Early-Exit；它们不与当前瓶颈匹配。

## 3. 设计 v1

1. 给 `IntentClassifier` 配独立的小模型（0.5B router），通过
   `EDAI_ROUTER_MODEL_PATH` 启用。
2. 把 Persona 的动态状态移出人设块，放到 Prompt 后部。
3. 把人生记忆移到动态状态之后，避免 query 排序打断前缀。
4. 增加 prefix reuse 日志和回归测试。

## 4. 反思 v1

- 0.5B router 依赖额外模型文件；`scenario_eval` 也不走 router 路径，
  无法覆盖工具回合的缓存问题。
- 只移人生记忆不够，Persona 内部的好感度/意愿仍会打断前缀。
- 只加日志不能防止以后辅助调用再次污染缓存。
- 直接量化 KV 在 CPU 上可能还要付反量化成本，不应作为默认优化。

## 5. 设计 v2（采用）

### 5.1 辅助 KV context

在 `ILlmEngine` 增加 `generateAuxiliary()`。`LlamaCppEngine` 用同一份模型权重
创建第二个较小的 `llama_context`（默认 1024 ctx），维护独立的
`auxCachedPromptTokens_`。`IntentClassifier` 和 `QueryRewriter` 改走辅助 context。

效果：辅助调用不再触碰主 context 的 KV cache，不需要额外模型文件，也不要求
llama-server。代价是少量额外 KV/ compute buffer，远小于再加载一份模型。

### 5.2 稳定前缀布局

把 `Persona` 拆成：

- `formatStablePrompt()`：姓名、年龄、职业、性格、语气、背景、目标、顾虑、
  关系、禁忌、知识边界。
- `formatStatePrompt()`：好感度、状态、情绪、对话意愿、结束提示。

Prompt 顺序改为：

```text
[稳定前缀]
安全头
静态 Persona
JSON 输出契约
动作契约（非 JSON 模式）
当前对话对象

[动态后缀]
Persona 状态
人生记忆（可按 query 排序）
当前场景
玩家画像
情绪
历史摘要
世界书
关系
事实
记忆
工具结果
参考资料
安全尾
简洁提示
历史
玩家输入
```

这样后续回合的前缀可以覆盖静态 Persona、JSON 契约和对话对象，而不是在
好感度/人生记忆处断掉。人生记忆仍然保留 query 排序，但它已经在动态区，
不会再影响前缀。

### 5.3 观测与测试

- 主 context 日志保持 `[KV] prefix cache hit, 复用 N tokens`。
- 辅助 context 日志使用 `[KV] aux prefix cache hit, 复用 N tokens`，便于区分。
- 新增 Prompt 布局测试：断言 Persona 状态和人生记忆位于 JSON 契约与对话对象
  之后，并断言两次不同状态的 Prompt 具有足够长的公共前缀。
- 更新 ContextTrace：新增 `PersonaState` section，总数从 20 变为 21。
- 重新生成 golden prompts，人工检查顺序与换行。

### 5.4 配置建议

- Index-1.9B：`EDAI_N_CTX=4096`。
- CPU：`EDAI_N_THREADS` 设为物理核心数（本机 4）。
- 首轮仍慢；若首轮必须更快，下一步才是压缩 Prompt 到 900 tokens 左右。

## 6. 验收标准

- 单元测试、scenario_eval Mock、ASan+UBSan、warning-clean build 全部通过。
- 真实模型多轮工具场景中，主 context 不再出现 7-token 复用。
- 真实模型多轮普通场景中，主 context 复用 token 数明显高于 386。
- 场景质量不因 Prompt 重排明显下降；至少 `memory_facts`、`persona_boundary`、
  `low_affection`、`item_grant` 通过或保持原有检查通过数。

## 7. 实现结果（2026-12-17）

Index-1.9B，4 threads，`n_ctx=4096`：

| 场景 | 改动前主 KV 复用 | 改动后主 KV 复用 |
| --- | --- | --- |
| `memory_facts` 第 2 轮 | 386 tokens | 580 tokens |
| `memory_facts` 第 3 轮 | 387 tokens | 581 tokens |
| 工具多轮第 2 轮 | 7 tokens | 580 tokens |

工具回合的辅助分类 Prompt 使用独立 context，日志为
`[KV] aux prefix cache hit, 复用 104 tokens`，不会再出现主 context 只复用
7 tokens 的情况。

Mock 验证：

```text
CTest: 59/59
ASan+UBSan: 59/59
scenario_eval: 24/24 scenarios, 144/144 checks
SFT: 38 rows, bad 0
-Wall -Wextra -Wpedantic: 0 warnings
```

质量对照：`memory_facts` 改动前后都是 14/14 checks；`low_affection` 和
`item_grant` 在基线 Index-1.9B 上原本就会漏掉期望短语，改动后失败检查相同。
`persona_boundary` 有采样波动，可复现通过。

剩余瓶颈：首轮仍要完整 prefill 约 1300 tokens。要把首轮也压下来，需要压缩
静态 Prompt（例如缩短安全头/JSON 契约）或换更小的模型；这不在本次改动范围。
