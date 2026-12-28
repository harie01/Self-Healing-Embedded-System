#!/usr/bin/env python3
from __future__ import annotations

import argparse
import os
import re
import subprocess
import tempfile
from pathlib import Path


def run(command: list[str]) -> str:
    result = subprocess.run(command, capture_output=True, text=True, check=False)
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or "Command failed: " + " ".join(command))
    return result.stdout


def main() -> int:
    parser = argparse.ArgumentParser(description="Measure target ABI structure sizes.")
    parser.add_argument("--toolchain-bin", type=Path, default=None)
    parser.add_argument("--max-engine-bytes", type=int, default=256)
    parser.add_argument("--max-map-bytes", type=int, default=128)
    args = parser.parse_args()

    suffix = ".exe" if os.name == "nt" else ""
    prefix = str(args.toolchain_bin) + "/" if args.toolchain_bin else ""
    cc = prefix + "arm-none-eabi-gcc" + suffix
    nm = prefix + "arm-none-eabi-nm" + suffix
    root = Path(__file__).resolve().parents[2]
    source = Path(__file__).with_name("target_size_probe.c")

    with tempfile.TemporaryDirectory(prefix="aegismem-size-") as temp:
        obj = Path(temp) / "target_size_probe.o"
        run([
            cc, "-std=c99", "-mcpu=cortex-m4", "-mthumb",
            "-DAEGIS_TARGET_NO_SIM",
            "-I" + str(root / "firmware" / "include"),
            "-I" + str(root / "c_core" / "include"),
            "-c", str(source), "-o", str(obj),
        ])
        symbols = run([nm, "-S", "--size-sort", str(obj)])
    sizes: dict[str, int] = {}
    for line in symbols.splitlines():
        match = re.match(r"^[0-9a-fA-F]+\s+([0-9a-fA-F]+)\s+\w\s+(\S+)$", line.strip())
        if match:
            sizes[match.group(2)] = int(match.group(1), 16)

    engine = sizes.get("aegis_target_engine_size_probe")
    fault_map = sizes.get("aegis_target_fault_map_size_probe")
    if engine is None or fault_map is None:
        raise RuntimeError("Target size probe symbols were not found in nm output.")

    print(f"Target aegis_engine_t: {engine} bytes (budget {args.max_engine_bytes})")
    print(f"Target aegis_fault_map_t: {fault_map} bytes (budget {args.max_map_bytes})")
    if engine > args.max_engine_bytes or fault_map > args.max_map_bytes:
        print("RESULT: FAIL (target structure budget exceeded)")
        return 1
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
