#!/usr/bin/env python3
"""Build and execute AegisMem's model-driven SPI NOR/FRAM virtual-board HIL test."""
from __future__ import annotations
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GCC_CANDIDATES = [
    shutil.which("gcc"),
    r"C:\msys64\ucrt64\bin\gcc.exe",
]
gcc = next((p for p in GCC_CANDIDATES if p and Path(p).is_file()), None)
if not gcc:
    raise SystemExit("ERROR: GCC not found; install is not attempted. Set PATH or configure GCC_CANDIDATES.")

sources = [
    "tools/hil/virtual_board_hil.c",
    "firmware/src/w25q16rv.c",
    "firmware/src/mb85rs64v.c",
    "firmware/src/mb85rc64ta.c",
    "firmware/src/aegismem_phys_hal.c",
    "c_core/src/aegismem_ecc.c",
    "c_core/src/aegismem_journal.c",
    "c_core/src/aegismem_engine.c",
    "c_core/src/aegismem_sim_hal.c",
]
with tempfile.TemporaryDirectory(prefix="aegismem_virtual_hil_") as tmp:
    exe = Path(tmp) / ("virtual_board_hil.exe" if os.name == "nt" else "virtual_board_hil")
    cmd = [
        gcc, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
        "-pedantic", "-Wshadow", "-Wconversion",
        "-Ifirmware/include", "-Ic_core/include", "-o", str(exe), *sources,
    ]
    print("=== Build model-driven virtual board HIL ===")
    built = subprocess.run(cmd, cwd=ROOT, check=False)
    if built.returncode:
        raise SystemExit(built.returncode)
    print("=== Execute compiled firmware drivers against stateful virtual SPI devices ===")
    run = subprocess.run([str(exe)], cwd=ROOT, check=False)
    raise SystemExit(run.returncode)
