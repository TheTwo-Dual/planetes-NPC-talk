# 训练说明

当前仓库的 C++ 部分负责推理和评测；训练在 GPU 机器上用 Python 完成。
训练用 HuggingFace 格式的 `Qwen/Qwen2.5-0.5B-Instruct`，不是 `models/*.gguf`。

## 环境

Linux + NVIDIA GPU，Python 3.10+：

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r training/requirements.txt
```

`bitsandbytes` 的 4-bit 训练需要 NVIDIA GPU。没有 GPU 时可以跑 `--dry-run`
检查数据和 tokenizer，但正式训练会很慢。

## 1. 导出数据

```bash
./build_linux/scenario_eval --mock \
  --workdir /tmp/scenario_eval \
  --scenario-dir testdata/scenarios \
  --sft-jsonl /tmp/scenario_sft.jsonl
```

每行包含 `schema`、`kind`、`prompt`、`completion`。先只用 `kind=dialogue`，确认对白
训练流程跑通，再把 `kind=intent` 加进来。

输出格式和字段约束见 [docs/json-contract.md](../docs/json-contract.md)。`completion`
必须是规范 JSON（`kind=dialogue`）或 `NONE`/规范 intent JSON（`kind=intent`）；
训练脚本会在 completion 后追加 EOS。多轮场景的 prompt 现在包含此前的 user/assistant
历史，assistant 历史使用规范 JSON，和推理时保持一致。

导出后先跑规范校验，确认字段顺序、长度、emotion 词表和 intent 参数都符合
`planetes.npc.v1`：

```bash
python3 tools/validate_sft.py /tmp/scenario_sft.jsonl
```

权威 schema 是 [schemas/planetes.npc.v1.schema.json](../schemas/planetes.npc.v1.schema.json)；
`npc_reply.schema.json` 和 `intent.schema.json` 只是兼容视图。

## 2. 0.5B QLoRA

24 GB 显存可以直接跑；16 GB 也能跑，必要时把 `--max-seq-len` 降到 768。

```bash
python training/train_qlora.py \
  --model Qwen/Qwen2.5-0.5B-Instruct \
  --train /tmp/scenario_sft.jsonl \
  --output training/out/qwen05-planetes-lora \
  --kind dialogue \
  --epochs 3 \
  --batch-size 1 \
  --grad-accum 8 \
  --max-seq-len 1024 \
  --val-ratio 0.2
```

先用 `--dry-run` 检查：

```bash
python training/train_qlora.py \
  --model Qwen/Qwen2.5-0.5B-Instruct \
  --train /tmp/scenario_sft.jsonl \
  --output /tmp/dry-run \
  --kind dialogue \
  --dry-run
```

## 3. 1.5B QLoRA

24 GB 显存建议降低 batch 或序列长度：

```bash
python training/train_qlora.py \
  --model Qwen/Qwen2.5-1.5B-Instruct \
  --train /tmp/scenario_sft.jsonl \
  --output training/out/qwen15-planetes-lora \
  --kind dialogue \
  --epochs 3 \
  --batch-size 1 \
  --grad-accum 16 \
  --max-seq-len 1536 \
  --val-ratio 0.2
```

## 4. 合并 LoRA

```bash
python training/merge_lora.py \
  --base Qwen/Qwen2.5-0.5B-Instruct \
  --adapter training/out/qwen05-planetes-lora \
  --output training/out/qwen05-planetes-merged
```

## 5. 转 GGUF

按你的 llama.cpp 目录调整路径：

```bash
python third_party/llama.cpp/convert_hf_to_gguf.py \
  training/out/qwen05-planetes-merged \
  --outfile models/qwen05-planetes-f16.gguf \
  --outtype f16

./third_party/llama.cpp/build/bin/llama-quantize \
  models/qwen05-planetes-f16.gguf \
  models/qwen05-planetes-Q4_K_M.gguf \
  Q4_K_M
```

## 6. 评测

训练场景和最终评测场景要分开，避免数据泄漏：

```bash
./build_llama/scenario_eval \
  --model models/qwen05-planetes-Q4_K_M.gguf \
  --workdir /tmp/scenario_eval_new \
  --scenario-dir testdata/scenarios_holdout \
  --json-report /tmp/new_model_report.json
```

对比微调前后：

```bash
python3 - <<'PY'
import json
for path in ["/tmp/before.json", "/tmp/new_model_report.json"]:
    report = json.load(open(path))
    print(path, report["summary"])
PY
```

## 数据量和配置

- 现在 24 个场景、38 条样本（32 dialogue / 6 intent）只适合验证流程，不适合正式训练。
- 先扩到 300–500 轮，最好 1000 轮以上。
- 训练集和 holdout 按场景划分，不要按轮次随机划分。
- 第一轮只训 `dialogue`；工具意图稳定后再训 `intent`，或使用两个独立 adapter。
- 如果 loss 很快接近 0、eval 也全对，先怀疑数据太少或评测集泄漏。

## 显存参考

| 目标 | 显存 |
| --- | --- |
| 0.5B QLoRA | 16 GB 够用 |
| 1.5B QLoRA | 24 GB 比较稳 |
| 0.5B 全参 | 16–24 GB 起 |
| 1.5B 全参 | 40 GB 以上 |

不要用当前 4 核 / 15 GB / 无 GPU 的沙箱训练。
