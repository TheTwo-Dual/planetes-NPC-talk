#!/usr/bin/env python3
"""QLoRA training for Planetes scenario prompt/completion data."""

import argparse
import json
import os
import random
from typing import Dict, List, Optional, Sequence, Set

import torch
from datasets import Dataset
from peft import LoraConfig, get_peft_model, prepare_model_for_kbit_training
from transformers import (
    AutoModelForCausalLM,
    AutoTokenizer,
    BitsAndBytesConfig,
    DataCollatorForSeq2Seq,
    Trainer,
    TrainingArguments,
)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model", default="Qwen/Qwen2.5-0.5B-Instruct",
                        help="HuggingFace base model, not a GGUF file")
    parser.add_argument("--train", required=True,
                        help="JSONL exported by scenario_eval --sft-jsonl")
    parser.add_argument("--output", required=True, help="LoRA adapter output directory")
    parser.add_argument("--kind", default="dialogue",
                        help="dialogue, intent, all, or a comma-separated list")
    parser.add_argument("--val-file", default=None,
                        help="Optional separate JSONL for validation")
    parser.add_argument("--val-ratio", type=float, default=0.2,
                        help="Scenario-level validation split when --val-file is absent")
    parser.add_argument("--max-seq-len", type=int, default=1024)
    parser.add_argument("--epochs", type=float, default=3.0)
    parser.add_argument("--batch-size", type=int, default=1)
    parser.add_argument("--grad-accum", type=int, default=8)
    parser.add_argument("--lr", type=float, default=2e-4)
    parser.add_argument("--lora-r", type=int, default=16)
    parser.add_argument("--lora-alpha", type=int, default=32)
    parser.add_argument("--lora-dropout", type=float, default=0.05)
    parser.add_argument("--target-modules",
                        default="q_proj,k_proj,v_proj,o_proj,gate_proj,up_proj,down_proj")
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--no-4bit", action="store_true",
                        help="Disable 4-bit quantization (needs more VRAM)")
    parser.add_argument("--no-gradient-checkpointing", action="store_true")
    parser.add_argument("--max-samples", type=int, default=0)
    parser.add_argument("--resume", default=None)
    parser.add_argument("--dry-run", action="store_true",
                        help="Load data and tokenizer, print stats, do not train")
    return parser.parse_args()


def parse_kinds(value: str) -> Optional[Set[str]]:
    if value.strip() == "all":
        return None
    return {item.strip() for item in value.split(",") if item.strip()}


def load_jsonl(path: str, kinds: Optional[Set[str]]) -> List[Dict[str, object]]:
    rows: List[Dict[str, object]] = []
    seen = set()
    with open(path, "r", encoding="utf-8") as handle:
        for line_number, line in enumerate(handle, 1):
            line = line.strip()
            if not line:
                continue
            try:
                item = json.loads(line)
            except json.JSONDecodeError as exc:
                raise SystemExit(f"{path}:{line_number}: invalid JSON: {exc}") from exc
            kind = item.get("kind", "dialogue")
            if kinds is not None and kind not in kinds:
                continue
            prompt = item.get("prompt", "")
            completion = item.get("completion", "")
            if not prompt or not completion:
                continue
            key = (prompt, completion)
            if key in seen:
                continue
            seen.add(key)
            rows.append({
                "kind": kind,
                "scenario": item.get("scenario", "unknown"),
                "turn": item.get("turn", 0),
                "prompt": prompt,
                "completion": completion,
            })
    return rows


def split_by_scenario(rows: List[Dict[str, object]], val_ratio: float,
                      seed: int) -> tuple[List[Dict[str, object]], List[Dict[str, object]]]:
    scenarios = sorted({str(row["scenario"]) for row in rows})
    if val_ratio <= 0 or len(scenarios) < 2:
        return rows, []
    rng = random.Random(seed)
    rng.shuffle(scenarios)
    val_count = max(1, int(round(len(scenarios) * val_ratio)))
    val_count = min(val_count, len(scenarios) - 1)
    val_names = set(scenarios[:val_count])
    train_rows = [row for row in rows if str(row["scenario"]) not in val_names]
    val_rows = [row for row in rows if str(row["scenario"]) in val_names]
    return train_rows, val_rows


def encode_rows(rows: List[Dict[str, object]], tokenizer,
                max_seq_len: int) -> tuple[List[Dict[str, List[int]]], int]:
    eos = tokenizer.eos_token or "<|im_end|>"
    if "<|im_end|>" in tokenizer.get_vocab():
        eos = "<|im_end|>"
    encoded: List[Dict[str, List[int]]] = []
    skipped = 0
    for row in rows:
        prompt_ids = tokenizer(str(row["prompt"]), add_special_tokens=False)["input_ids"]
        completion = str(row["completion"])
        if not completion.endswith(eos):
            completion += eos
        completion_ids = tokenizer(completion, add_special_tokens=False)["input_ids"]
        if not prompt_ids or not completion_ids:
            skipped += 1
            continue
        if len(prompt_ids) + len(completion_ids) > max_seq_len:
            skipped += 1
            continue
        input_ids = prompt_ids + completion_ids
        encoded.append({
            "input_ids": input_ids,
            "attention_mask": [1] * len(input_ids),
            "labels": [-100] * len(prompt_ids) + completion_ids,
        })
    return encoded, skipped


def print_stats(name: str, rows: Sequence[Dict[str, object]],
                encoded: Sequence[Dict[str, List[int]]], skipped: int) -> None:
    scenarios = {str(row["scenario"]) for row in rows}
    print(f"{name}: rows={len(rows)} encoded={len(encoded)} "
          f"skipped={skipped} scenarios={len(scenarios)}")
    for scenario in sorted(scenarios):
        count = sum(1 for row in rows if str(row["scenario"]) == scenario)
        print(f"  {scenario}: {count}")


def main() -> None:
    args = parse_args()
    kinds = parse_kinds(args.kind)
    rows = load_jsonl(args.train, kinds)
    if args.max_samples > 0:
        rows = rows[:args.max_samples]
    if not rows:
        raise SystemExit("no usable training rows")

    if args.val_file:
        val_rows = load_jsonl(args.val_file, kinds)
        train_rows = rows
    else:
        train_rows, val_rows = split_by_scenario(rows, args.val_ratio, args.seed)

    tokenizer = AutoTokenizer.from_pretrained(args.model, trust_remote_code=True)
    if tokenizer.pad_token is None:
        tokenizer.pad_token = tokenizer.eos_token
    tokenizer.padding_side = "right"

    train_encoded, train_skipped = encode_rows(train_rows, tokenizer, args.max_seq_len)
    val_encoded, val_skipped = encode_rows(val_rows, tokenizer, args.max_seq_len)
    if not train_encoded:
        raise SystemExit("no training rows fit within --max-seq-len")

    print_stats("train", train_rows, train_encoded, train_skipped)
    print_stats("val", val_rows, val_encoded, val_skipped)
    if not val_encoded:
        print("warning: no validation rows; evaluation will be disabled")

    if args.dry_run:
        return

    has_cuda = torch.cuda.is_available()
    use_bf16 = has_cuda and torch.cuda.is_bf16_supported()
    compute_dtype = torch.bfloat16 if use_bf16 else torch.float16

    if args.no_4bit:
        model = AutoModelForCausalLM.from_pretrained(
            args.model,
            torch_dtype=compute_dtype if has_cuda else torch.float32,
            device_map="auto",
            trust_remote_code=True,
        )
        if not args.no_gradient_checkpointing:
            model.gradient_checkpointing_enable()
    else:
        quantization = BitsAndBytesConfig(
            load_in_4bit=True,
            bnb_4bit_quant_type="nf4",
            bnb_4bit_compute_dtype=compute_dtype,
            bnb_4bit_use_double_quant=True,
        )
        model = AutoModelForCausalLM.from_pretrained(
            args.model,
            quantization_config=quantization,
            device_map="auto",
            trust_remote_code=True,
        )
        model = prepare_model_for_kbit_training(
            model, use_gradient_checkpointing=not args.no_gradient_checkpointing)

    model.config.use_cache = False
    target_modules = [item.strip() for item in args.target_modules.split(",") if item.strip()]
    lora = LoraConfig(
        r=args.lora_r,
        lora_alpha=args.lora_alpha,
        lora_dropout=args.lora_dropout,
        bias="none",
        task_type="CAUSAL_LM",
        target_modules=target_modules,
    )
    model = get_peft_model(model, lora)
    if not args.no_gradient_checkpointing:
        model.gradient_checkpointing_enable()
        if hasattr(model, "enable_input_require_grads"):
            model.enable_input_require_grads()
    model.print_trainable_parameters()

    collator = DataCollatorForSeq2Seq(
        tokenizer=tokenizer,
        model=model,
        padding=True,
        pad_to_multiple_of=8,
        label_pad_token_id=-100,
        return_tensors="pt",
    )
    train_dataset = Dataset.from_list(train_encoded)
    eval_dataset = Dataset.from_list(val_encoded) if val_encoded else None

    training_args = TrainingArguments(
        output_dir=args.output,
        num_train_epochs=args.epochs,
        per_device_train_batch_size=args.batch_size,
        per_device_eval_batch_size=args.batch_size,
        gradient_accumulation_steps=args.grad_accum,
        learning_rate=args.lr,
        lr_scheduler_type="cosine",
        warmup_ratio=0.03,
        logging_steps=10,
        save_strategy="epoch",
        eval_strategy="epoch" if eval_dataset is not None else "no",
        save_total_limit=2,
        bf16=use_bf16,
        fp16=has_cuda and not use_bf16,
        gradient_checkpointing=not args.no_gradient_checkpointing,
        optim="paged_adamw_8bit" if (has_cuda and not args.no_4bit) else "adamw_torch",
        report_to="none",
        seed=args.seed,
        data_seed=args.seed,
        remove_unused_columns=False,
    )

    trainer = Trainer(
        model=model,
        args=training_args,
        train_dataset=train_dataset,
        eval_dataset=eval_dataset,
        data_collator=collator,
        tokenizer=tokenizer,
    )
    trainer.train(resume_from_checkpoint=args.resume)

    os.makedirs(args.output, exist_ok=True)
    model.save_pretrained(args.output)
    tokenizer.save_pretrained(args.output)
    summary = {
        "base_model": args.model,
        "kind": args.kind,
        "train_rows": len(train_encoded),
        "val_rows": len(val_encoded),
        "skipped": train_skipped + val_skipped,
        "max_seq_len": args.max_seq_len,
        "epochs": args.epochs,
        "batch_size": args.batch_size,
        "grad_accum": args.grad_accum,
        "lr": args.lr,
        "lora_r": args.lora_r,
        "lora_alpha": args.lora_alpha,
        "lora_dropout": args.lora_dropout,
    }
    with open(os.path.join(args.output, "training_summary.json"), "w",
              encoding="utf-8") as handle:
        json.dump(summary, handle, ensure_ascii=False, indent=2)
    print(f"saved LoRA adapter to {args.output}")


if __name__ == "__main__":
    main()
