#!/usr/bin/env python3
"""Validate planetes.npc.v1 SFT JSONL without third-party dependencies."""

import argparse
import json
import sys
from typing import Any, List, Sequence, Tuple

SCHEMA = "planetes.npc.v1"
EMOTIONS = {
    "平静", "高兴", "温和", "担忧", "忧虑", "悲伤", "愤怒", "恐惧", "惊讶",
    "厌恶", "疲惫", "冷淡", "谨慎", "豪爽", "为难", "疑惑", "沉重", "不悦",
    "回避", "惋惜", "尴尬",
}
STATE_KEYS = ("gameTime", "npcLocation", "npcState", "playerState", "weather",
              "lastEvent")
STATE_LIMITS = {
    "gameTime": 100,
    "npcLocation": 100,
    "npcState": 100,
    "playerState": 100,
    "weather": 100,
    "lastEvent": 200,
}
INTENT_ARGS = {
    "search_memory": "query",
    "add_item": "item",
    "start_quest": "quest",
}


def validate_dialogue(completion: str) -> List[str]:
    errors: List[str] = []
    try:
        obj = json.loads(completion)
    except json.JSONDecodeError as exc:
        return [f"dialogue completion is not JSON: {exc}"]
    if not isinstance(obj, dict):
        return ["dialogue completion must be a JSON object"]

    expected_order = [key for key in ("action", "dialogue", "emotion", "state")
                      if key in obj]
    if list(obj.keys()) != expected_order:
        errors.append(
            "dialogue keys must be ordered action, dialogue, emotion, state "
            f"(got {list(obj.keys())})")

    for required in ("action", "dialogue"):
        if required not in obj:
            errors.append(f"dialogue completion is missing {required!r}")

    action = obj.get("action")
    if not isinstance(action, str):
        errors.append("action must be a string")
    else:
        if len(action) > 16:
            errors.append("action exceeds 16 characters")
        if "\n" in action or "\r" in action:
            errors.append("action must be a single line")

    dialogue = obj.get("dialogue")
    if not isinstance(dialogue, str):
        errors.append("dialogue must be a string")
    else:
        if not dialogue:
            errors.append("dialogue must not be empty")
        if len(dialogue) > 300:
            errors.append("dialogue exceeds 300 characters")
        if "\n" in dialogue or "\r" in dialogue:
            errors.append("dialogue must be a single line")

    emotion = obj.get("emotion")
    if emotion is not None:
        if not isinstance(emotion, str):
            errors.append("emotion must be a string")
        elif emotion not in EMOTIONS:
            errors.append(f"emotion {emotion!r} is not in the v1 vocabulary")

    state = obj.get("state")
    if state is not None:
        if not isinstance(state, dict):
            errors.append("state must be an object")
        else:
            if not state:
                errors.append("state must not be empty when present")
            expected_state_order = [key for key in STATE_KEYS if key in state]
            if list(state.keys()) != expected_state_order:
                errors.append(
                    "state keys must follow gameTime, npcLocation, npcState, "
                    f"playerState, weather, lastEvent (got {list(state.keys())})")
            for key, value in state.items():
                if key not in STATE_LIMITS:
                    errors.append(f"state key {key!r} is not in the v1 contract")
                    continue
                if not isinstance(value, str):
                    errors.append(f"state[{key!r}] must be a string")
                    continue
                if not value:
                    errors.append(f"state[{key!r}] must not be empty")
                if len(value) > STATE_LIMITS[key]:
                    errors.append(
                        f"state[{key!r}] exceeds {STATE_LIMITS[key]} characters")
                if "\n" in value or "\r" in value:
                    errors.append(f"state[{key!r}] must be a single line")

    return errors


def validate_intent(completion: str) -> List[str]:
    if completion == "NONE":
        return []
    try:
        obj = json.loads(completion)
    except json.JSONDecodeError as exc:
        return [f"intent completion is neither NONE nor JSON: {exc}"]
    if not isinstance(obj, dict):
        return ["intent completion must be NONE or a JSON object"]
    action = obj.get("action")
    if action not in INTENT_ARGS:
        return [f"intent action {action!r} is not search_memory/add_item/start_quest"]
    argument_key = INTENT_ARGS[action]
    expected_keys = ["action", argument_key]
    if list(obj.keys()) != expected_keys:
        return [
            f"intent keys must be {expected_keys} for {action} "
            f"(got {list(obj.keys())})"
        ]
    value = obj.get(argument_key)
    if not isinstance(value, str) or not value:
        return [f"intent argument {argument_key!r} must be a non-empty string"]
    if len(value) > 100:
        return [f"intent argument {argument_key!r} exceeds 100 characters"]
    if "\n" in value or "\r" in value:
        return [f"intent argument {argument_key!r} must be a single line"]
    return []


def validate_row(row: Any, line_number: int) -> List[str]:
    errors: List[str] = []
    if not isinstance(row, dict):
        return ["row must be a JSON object"]
    if row.get("schema") != SCHEMA:
        errors.append(f"schema must be {SCHEMA!r}")
    kind = row.get("kind")
    if kind not in ("dialogue", "intent"):
        errors.append("kind must be 'dialogue' or 'intent'")
    for field in ("scenario", "persona", "prompt", "completion"):
        if not isinstance(row.get(field), str) or not row.get(field):
            errors.append(f"{field} must be a non-empty string")
    prompt = row.get("prompt")
    if isinstance(prompt, str):
        if "<|im_start|>" not in prompt or "<|im_end|>" not in prompt:
            errors.append("prompt must contain ChatML <|im_start|>/<|im_end|> markers")
    completion = row.get("completion")
    if isinstance(completion, str):
        if kind == "dialogue":
            errors.extend(validate_dialogue(completion))
        elif kind == "intent":
            errors.extend(validate_intent(completion))
    return [f"line {line_number}: {error}" for error in errors]


def validate_file(path: str) -> Tuple[int, List[str]]:
    total = 0
    errors: List[str] = []
    with open(path, "r", encoding="utf-8") as handle:
        for line_number, line in enumerate(handle, 1):
            line = line.strip()
            if not line:
                continue
            total += 1
            try:
                row = json.loads(line)
            except json.JSONDecodeError as exc:
                errors.append(f"line {line_number}: invalid JSON: {exc}")
                continue
            errors.extend(validate_row(row, line_number))
    return total, errors


def main(argv: Sequence[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", help="JSONL files to validate")
    args = parser.parse_args(argv)
    failed = False
    for path in args.files:
        total, errors = validate_file(path)
        print(f"{path}: validated {total} rows, bad {len(errors)}")
        for error in errors:
            print(f"  {error}")
        failed = failed or bool(errors)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
