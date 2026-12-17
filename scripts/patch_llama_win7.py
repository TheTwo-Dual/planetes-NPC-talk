#!/usr/bin/env python3
"""Lower llama.cpp Win32 version macros to Windows 7 (0x0601).

Run after cloning third_party/llama.cpp, before cmake.
Does not rewrite inference code; only compatibility macros and
optional httplib Win8 API names.
"""

from __future__ import print_function

import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                    "third_party", "llama.cpp")

WIN7 = "0x0601"
MACRO_PATTERNS = [
    (re.compile(r"(#\s*define\s+_WIN32_WINNT\s+)(0x[0-9A-Fa-f]+)"), WIN7),
    (re.compile(r"(#\s*define\s+WINVER\s+)(0x[0-9A-Fa-f]+)"), WIN7),
    (re.compile(r"(#\s*define\s+GGML_WIN_VER\s+)(0x[0-9A-Fa-f]+)"), WIN7),
]

HTTPLIB_REPLACEMENTS = [
    ("CreateFile2(", "CreateFileW("),
    ("CreateFileMappingFromApp(", "CreateFileMappingW("),
    ("MapViewOfFileFromApp(", "MapViewOfFile("),
]


def patch_file(path):
    with open(path, "r", encoding="utf-8", errors="ignore") as handle:
        original = handle.read()
    text = original
    for pattern, value in MACRO_PATTERNS:
        text = pattern.sub(lambda m: m.group(1) + value, text)
    lower = os.path.basename(path).lower()
    if "httplib" in lower:
        for old, new in HTTPLIB_REPLACEMENTS:
            text = text.replace(old, new)
    if text == original:
        return False
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)
    return True


def main():
    root = ROOT
    if len(sys.argv) > 1:
        root = sys.argv[1]
    if not os.path.isdir(root):
        print("llama.cpp not found:", root)
        print("Clone it first: git clone --branch b5600 --depth 1 https://github.com/ggml-org/llama.cpp.git third_party/llama.cpp")
        return 1

    changed = 0
    scanned = 0
    for dirpath, _, filenames in os.walk(root):
        if ".git" in dirpath.replace("\\", "/").split("/"):
            continue
        for name in filenames:
            ext = os.path.splitext(name)[1].lower()
            if ext not in (".h", ".hpp", ".c", ".cc", ".cpp", ".cmake", ".txt"):
                continue
            path = os.path.join(dirpath, name)
            scanned += 1
            if patch_file(path):
                changed += 1
                print("patched", os.path.relpath(path, root))
    print("scanned", scanned, "files, patched", changed)
    print("Win32 target is now Windows 7 (0x0601).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
