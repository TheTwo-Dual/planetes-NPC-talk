# 交接检查清单

基线：`main` @ `ad21a21`（v0.2.0）  
交接包：`v0.2.0-handover` release + 文档压缩包

## 1. 接手第一天

- [ ] 能独立完成默认构建（`EDAI_ENABLE_LLAMA=OFF`）。
- [ ] 能运行 `EDAI_LLM_MOCK=1 ./build_linux/edai`。
- [ ] 能跑完 56 个 CTest 用例。
- [ ] 能跑完 24 个场景、144 个检查。
- [ ] 能导出并校验 38 行 SFT。
- [ ] 知道真实模型尚未验收，不把 Mock 全绿当成模型质量。
- [ ] 知道 `legacy_extract` 不是当前实现。

## 2. 代码与数据

- [ ] 已读 `handover/02_ARCHITECTURE.md`。
- [ ] 已读 `handover/03_CODE_REVIEW.md`，尤其是 R-01/R-02/R-03。
- [ ] 已读 `handover/05_DATA_AND_MEMORY.md`。
- [ ] 知道运行文件在仓库根目录/`data/`，且被 `.gitignore` 忽略。
- [ ] 知道 `data/saves/<role>.state` 与 persona 配置的边界（R-05）。
- [ ] 知道事实/关系/日程文件的最小备份集。

## 3. 构建环境

- [ ] CMake 3.16+ 可用。
- [ ] C++17 编译器可用。
- [ ] 当前目录可写（测试会生成临时文件）。
- [ ] 如果要真实模型：`third_party/llama.cpp` 已拉取，GGUF 路径正确。
- [ ] 如果要训练：有 GPU 环境，按 `training/README.md` 操作。
- [ ] 没有把 `models/*.gguf`、`cache.dat`、记忆文件提交进 Git。

## 4. 发布/版本

- [ ] 确认当前 `main` 是交接提交。
- [ ] 确认交接 tag/release 指向交接提交，而不是旧 `release/v0.2.0` 分支。
- [ ] 确认交接 release 附带了文档压缩包。
- [ ] 不移动旧 `v0.2.0` tag；如需修正发布记录，发新 tag。
- [ ] 记录 release URL 和 commit SHA。

## 5. 已知未完成项

- [ ] 真实 Qwen2.5-0.5B/1.5B GGUF 质量/延迟验收。
- [ ] `EDAI_ENABLE_LLAMA=ON` 在当前环境的完整构建。
- [ ] Windows/MinGW/Win7 回归。
- [~] 多进程并发/崩溃恢复：CLI 已加单写者锁，崩溃恢复未做。
- [x] cold 层/事实层硬上限。
- [x] Prompt 安全边界统一（R-01）。
- [x] 原子持久化 + CLI 单写者锁（R-02）。
- [x] 缓存加载上限（R-03）。
- [x] Prompt 拼装收口到 `ContextAssembler` + 6 份 golden prompt。
- [x] ContextTrace 接入 `/context` 与 `scenario_eval --json-report`。
- [x] persona/memory/facts/relationship/schedule schema 头与迁移测试。
- [ ] CI。
- [ ] 安装包/发行包。
- [ ] HTTP/IPC 接口。

## 6. 建议的验收命令

```bash
# 构建
cmake -B build_linux -DEDAI_ENABLE_LLAMA=OFF
cmake --build build_linux -j4

# 测试
ctest --test-dir build_linux --output-on-failure

# 场景
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios \
  --json-report /tmp/scenario_report.json

# SFT
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios \
  --sft-jsonl /tmp/planetes_sft.jsonl
python3 tools/validate_sft.py /tmp/planetes_sft.jsonl

# Sanitizer（可选）
cmake -B build_san -DEDAI_ENABLE_LLAMA=OFF \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g"
cmake --build build_san -j4
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1 \
ctest --test-dir build_san --output-on-failure
```

## 7. 交接确认

| 项目 | 负责人 | 日期 | 备注 |
| --- | --- | --- | --- |
| 代码/构建 |  |  |  |
| 测试/评测 |  |  |  |
| 数据/记忆 |  |  |  |
| 发布/版本 |  |  |  |
| 真实模型验收 |  |  | 未完成 |
| 游戏集成 |  |  | 未完成 |

## 8. 备注

- 本交接只对当前 Mock/场景/规范链路负责。
- 真实模型效果、生产并发、安全对抗需要单独验收。
- 发现新问题时，先写进 `03_CODE_REVIEW.md` 或 issue，再决定是否修。
