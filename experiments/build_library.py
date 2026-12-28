#!/usr/bin/env python3
from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / "c_core"
OUTPUT = CORE / ("libaegismem.dll" if os.name == "nt" else "libaegismem.so")
SOURCES = [
    CORE / "src" / "aegismem_ecc.c",
    CORE / "src" / "aegismem_sim_hal.c",
    CORE / "src" / "aegismem_journal.c",
    CORE / "src" / "aegismem_engine.c",
    CORE / "src" / "aegismem_cli.c",
]


def main() -> int:
    compiler = os.environ.get("CC") or shutil.which("gcc")
    if not compiler:
        print("gcc was not found; set CC to a C99 compiler.", file=sys.stderr)
        return 2
    command = [
        compiler, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
        "-pedantic", "-Wshadow", "-Wconversion", "-shared",
        f"-I{CORE / 'include'}", "-o", str(OUTPUT),
        *map(str, SOURCES),
    ]
    if os.name != "nt":
        command.insert(1, "-fPIC")
    print("Building:", OUTPUT.relative_to(ROOT))
    result = subprocess.run(command, cwd=ROOT, check=False)
    if result.returncode:
        return result.returncode
    print(f"Built {OUTPUT.stat().st_size} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
