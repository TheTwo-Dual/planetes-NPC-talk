# 运行与运维手册

基线：`main` @ `ad21a21`（v0.2.0）

## 1. 环境要求

- C++17 编译器（GCC 11+ / Clang 14+ / MinGW）
- CMake 3.16+
- Linux/macOS 或 Windows
- 真实模型可选：llama.cpp + GGUF
- 训练可选：Python 3.10+、NVIDIA GPU（见 `training/README.md`）

当前归档环境的说明：

- `build_linux`、`build_san`、`build_warn` 等目录是本地构建产物，已被
  `.gitignore` 忽略，不随交接版本提交。
- 归档时 `cmake`/`ctest` 不在当前 shell 的 PATH；验证是通过
  `build_linux/CTestTestfile.cmake` 里的命令等价执行的。
- 新接手环境请先安装 CMake，再按下面命令重新构建，不要依赖旧二进制。

## 2. 构建

### 2.1 默认构建（Mock，无 llama.cpp）

```bash
cmake -B build_linux -DEDAI_ENABLE_LLAMA=OFF
cmake --build build_linux -j4
```

产物：

```text
build_linux/edai
build_linux/scenario_eval
build_linux/*_test
```

### 2.2 Windows / MinGW

```bash
cmake -B build -DEDAI_ENABLE_LLAMA=OFF -G "MinGW Makefiles"
cmake --build build -j1
```

### 2.3 真实 llama.cpp

把 llama.cpp 放到：

```text
third_party/llama.cpp
```

然后：

```bash
cmake -B build_llama -DEDAI_ENABLE_LLAMA=ON
cmake --build build_llama -j4
```

注意：

- `third_party/llama.cpp` 被 `.gitignore` 忽略，需要自行拉取。
- CMake 会强制 CPU-only、关闭 CUDA/Vulkan/OpenMP/CURL/server，
  这是为了 Win7/MinGW 兼容。
- 当前交接没有完成真实 GGUF 的构建/运行验收。

### 2.4 警告构建

```bash
cmake -B build_warn -DEDAI_ENABLE_LLAMA=OFF \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"
cmake --build build_warn -j4
```

本次硬化后，`build_warn` 全量构建 0 warnings。

### 2.5 Sanitizer 构建

```bash
cmake -B build_san -DEDAI_ENABLE_LLAMA=OFF \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g"
cmake --build build_san -j4
```

## 3. 运行

### 3.1 Mock REPL

```bash
EDAI_LLM_MOCK=1 ./build_linux/edai
```

Mock 模式不会构造 `LlamaCppEngine`，不会尝试加载 GGUF。

### 3.2 真实模型

```bash
EDAI_MODEL_PATH=models/Qwen2.5-0.5B-Instruct-Q4_K_M.gguf \
  ./build_linux/edai
```

如果模型未就绪，程序会打印警告并回退到模板回复。

### 3.3 常用环境变量

| 变量 | 作用 |
| --- | --- |
| `EDAI_LLM_MOCK=1` | 使用 Mock 引擎 |
| `EDAI_MODEL_PATH` | 主模型 GGUF 路径 |
| `EDAI_ROUTER_MODEL_PATH` | 系统任务/意图/摘要专用模型 |
| `EDAI_PERSONA_PATH` | 启动人设，默认 `data/personas/mayor.txt` |
| `EDAI_N_CTX` | 上下文长度 |
| `EDAI_N_PREDICT` | 最大生成 token |
| `EDAI_N_THREADS` | CPU 线程 |
| `EDAI_N_GPU_LAYERS` | GPU 层数 |
| `EDAI_MEMORY_MODE` | `WINDOW_ONLY` / `WINDOW_WITH_SUMMARY` |
| `EDAI_DISABLE_JSON_OUTPUT=1` | 关闭纯 JSON 输出 |
| `EDAI_DISABLE_EMOTE=1` | 关闭动作描写 |
| `EDAI_DISABLE_CACHE=1` | 关闭回复缓存 |
| `EDAI_DISABLE_MEMORY_BANK=1` | 关闭长期记忆 |
| `EDAI_DISABLE_SECURITY=1` | 关闭越狱黑名单（不建议） |
| `EDAI_DEBUG_PROMPT=1` | 打印完整 Prompt 到 stderr |
| `EDAI_DEBUG_LLM_RAW=1` | 打印模型原始输出 |

### 3.4 REPL 调试命令

```text
/help
/persona list
/persona show <name>
/persona <name>
/persona edit <name> <field> <value>
/persona create <name> <personality>
/persona delete <name>
/lore list
/lore <keyword>
/memory search <query>
/memory dump
/memory hot
/memory warm
/memory cold
/memory compress
/memory summary_test <text>
/memory clear
/state
/state show
/state willingness
/state willingness set <n>
/state willingness reset
/state set affection <n>
/state set status <value>
/game
/game set <key> <value>
/game clear
/cache clear
/query rewrite <text>
/emote on|off
/json on|off
```

注意：`/persona edit` 会调用 `Persona::save`，当前会把运行时
`affection/state` 写进 persona 文件（见代码审查 R-05）。

## 4. 测试

### 4.1 CTest

```bash
ctest --test-dir build_linux --output-on-failure
```

当前分支（`roadmap/p2-hybrid-forgetting`）：

```text
58 / 58 passed
```

### 4.2 单测

```bash
./build_linux/stage26_json_output_test
./build_linux/stage29_memory_facts_test
./build_linux/stage30_relationship_test
./build_linux/stage32_schedule_gossip_test
./build_linux/stage41_priority_budget_test
./build_linux/stage42_roadmap_p2_test
```

### 4.3 场景 eval

```bash
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios \
  --json-report /tmp/scenario_report.json
```

当前结果：

```text
24 scenarios / 24 passed
144 checks / 144 passed
```

`--json-report` 的每个 turn 现在包含 `contextTrace`，字段与
`contextTraceToJson()` 一致：`schema/nCtx/budget*/promptTokens/inputTokens/
trimmedEntries/hardCap/sections[]`。

### 4.4 SFT 导出与校验

```bash
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios \
  --sft-jsonl /tmp/planetes_sft.jsonl

python3 tools/validate_sft.py /tmp/planetes_sft.jsonl
```

当前结果：

```text
38 rows, bad 0
```

### 4.5 Sanitizer

```bash
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1 \
ctest --test-dir build_san --output-on-failure
```

当前分支（`roadmap/p2-hybrid-forgetting`）：

```text
58 / 58 passed
```

## 5. 数据与文件位置

| 文件 | 位置 | 说明 |
| --- | --- | --- |
| 人设 | `data/personas/<role>.txt` | 静态配置 |
| 运行状态 | `data/saves/<role>.state` | affection/state/willingness/mood |
| 事件记忆 | `memory_bank_<role>.txt` | 原始事件 |
| hot/warm/cold | `memory_bank_<role>.{hot,warm,cold}.txt` | 分层视图 |
| 事实 | `memory_facts_<role>.txt` | 结构化事实 |
| 关系 | `relationship_<role>.txt` | trust/debt/grudge |
| 日程 | `schedule_<role>.txt` | dueTurn/fired/... |
| 缓存 | `cache.dat` | 原始模型回复缓存 |
| 玩家画像 | `data/user_profile.txt` | 显示名/交互次数 |
| 世界书 | `data/lorebook.txt` | keyword=lore |
| 知识库 | `data/knowledge/**` | 世界/角色知识 |

这些运行文件在仓库根目录或 `data/` 下，已被 `.gitignore` 忽略。
不要把它们提交到版本库。

## 6. 常见问题

### 6.1 `cmake: command not found`

安装 CMake，或使用已有构建目录里的二进制做临时验证。正式接手环境
必须能重新构建，不能只依赖旧 `build_*`。

### 6.2 模型加载失败

检查：

- `EDAI_MODEL_PATH` 是否指向真实 GGUF。
- 是否用 `EDAI_ENABLE_LLAMA=ON` 构建。
- 模型是否超过内存/显存。
- `EDAI_N_CTX` 是否过大。

模型失败不会让程序崩溃，会回退模板回复。

### 6.3 中文乱码

- Linux 终端使用 UTF-8。
- Windows 控制台由 `platform::setUtf8Console()` 设置代码页 65001。
- 输入/记忆文件都按 UTF-8 处理。

### 6.4 记忆没有变化

检查：

- `EDAI_DISABLE_MEMORY_BANK` 是否被设置。
- `ResponseGenerator` 是否调用了 `setMemoryBank`。
- `PromptBuilder` 是否拿到同一个 bank（`setMemoryBank` 会同步）。
- 是否命中缓存；缓存命中仍会写回，但 assistant 侧关系更新会跳过。

### 6.5 测试互相污染

测试会在 `testdata/` 下生成临时文件；`.gitignore` 已覆盖大部分。
如果出现奇怪失败，先清理：

```bash
rm -rf build_linux/testdata
rm -f testdata/memory_facts_*.txt testdata/relationship_*.txt
rm -f testdata/schedule_*.txt testdata/stage4_cache.dat
```

然后重新跑。

### 6.6 场景 eval 失败但单测通过

先看 JSON 报告里的 `failures[].detail`：

```bash
python3 - <<'PY'
import json
r = json.load(open('/tmp/scenario_report.json'))
for s in r['scenarios']:
    if not s['ok']:
        print(s['name'], s['failures'])
PY
```

常见原因：

- 场景里 `mock_reply` 队列数量不对。
- `expect_*` 写错。
- persona 相对路径不对。
- 记忆/关系断言在上一轮已经改变。

## 7. 集成建议

如果要把后端接进游戏：

1. 不要让游戏逻辑依赖 `edai` 的 REPL。
2. 直接链接 `response_generator`、`memory_bank`、`llm` 等静态库。
3. 每个 NPC 一个 `MemoryBank`，但不要让多个线程同时写同一个角色。
4. 游戏宿主维护权威 `GameContext`，每轮通过
   `ResponseGenerator::setGameContext` 注入。
5. 存档时把记忆文件、事实文件、关系文件、日程文件一起纳入事务。
6. 对 `GenerateResult` 的 `displayText`、`canonicalJson`、`securityBlocked`、
   `jsonParsed` 做明确处理。
7. 如果需要网络服务，先加单写者队列和请求超时，再暴露 HTTP。

## 8. 备份与迁移

最小备份集：

```text
data/personas/
data/saves/
memory_bank_<role>*.txt
memory_facts_<role>.txt
relationship_<role>.txt
schedule_<role>.txt
data/user_profile.txt
```

`data/saves/<role>.lock` 只是运行时排他锁，不需要备份；确认没有 `edai`
进程运行后可以删除。

迁移前：

1. 停止写入（确认没有其他 `edai` 进程持有角色锁）。
2. 复制上述文件。
3. 用同一版本代码加载一次，确认没有格式错误。
4. 再升级代码。

当前没有自动 schema 迁移工具；事实文件支持 11/14 字段读取，
事件层支持 v2 和旧格式，但更早的格式需要人工检查。
