#!/usr/bin/env python3
from __future__ import annotations

from collections import Counter
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
STEP = HERE / "release" / "aegismem-b2m-redundancy-mezzanine.step"

def fail(message: str) -> None:
    print(f"FAIL: {message}", file=sys.stderr)
    raise SystemExit(1)

def main() -> None:
    if not STEP.is_file() or STEP.stat().st_size < 20000:
        fail("mezzanine STEP assembly is missing or unexpectedly small")
    text = STEP.read_text(encoding="ascii", errors="strict")
    products = Counter(re.findall(r"=\s*PRODUCT\('([^']+)'", text))
    if not any("aegismem-b2m-redundancy-mezzanine" in name.lower() for name in products):
        fail("mezzanine PCB body is missing from STEP")
    if not any("PinSocket_1x04" in name for name in products):
        fail("SPI1 1x4 female socket model is missing from STEP")
    if not any("PinSocket_1x05" in name for name in products):
        fail("I2C1/CS 1x5 female socket model is missing from STEP")
    if "SHAPE_REPRESENTATION" not in text or "CARTESIAN_POINT" not in text:
        fail("STEP file has no assembly shape/placement data")
    metadata = json.loads((HERE / "release" / "EXPORT-METADATA.json").read_text(encoding="utf-8"))
    if metadata.get("step_export") != "no-optimize-step":
        fail("mezzanine STEP must be exported with no-optimize-step to avoid the socket model warning")
    print("PASS: B2-M mezzanine STEP board body, socket models and placement structure.")
    print("  Scope: CAD STEP structure only; physical socket mating remains unverified.")

if __name__ == "__main__":
    main()
