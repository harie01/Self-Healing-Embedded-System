#!/usr/bin/env python3
"""Verify that the committed AegisMem STEP assembly contains seated carrier connectors.

This checks the exported CAD assembly structure and connector placement only.
It does not prove physical NUCLEO mating fit or electrical/mechanical qualification.
"""
from __future__ import annotations

from collections import Counter
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parent
STEP = ROOT / "release" / "aegismem-nucleo-carrier-rev-b2m.step"
EXPECTED_CONNECTOR_ORIGINS = {
    (13.0, -9.5, 1.595),   # J1: NUCLEO socket row
    (13.0, -24.74, 1.595), # J2: NUCLEO socket row
    (40.0, -30.0, 1.595),  # J5: jumper header
    (46.0, -30.0, 1.595),  # J6: jumper header
    (55.0, -12.0, 1.595),  # J7: I2C1 / R1 chip select
    (66.0, -25.5, 1.595),  # J8: SPI1 mezzanine header
}
TOLERANCE_MM = 0.01


def fail(message: str) -> None:
    print(f"FAIL: {message}", file=sys.stderr)
    raise SystemExit(1)


def close(a: float, b: float) -> bool:
    return abs(a - b) <= TOLERANCE_MM


def main() -> None:
    if not STEP.is_file():
        fail(f"missing STEP assembly: {STEP}")
    text = STEP.read_text(encoding="ascii", errors="strict")

    products = Counter(re.findall(r"=\s*PRODUCT\('([^']+)'", text))
    required_products = {
        "PinSocket_1x15_P2.54mm_Vertical": 2,
        "PinHeader_1x02_P2.54mm_Vertical": 1,
        "PinHeader_1x02_P254mm_Vertical": 1,
        "PinHeader_1x05_P2.54mm_Vertical": 1,
        "PinHeader_1x05_P254mm_Vertical": 1,
        "PinHeader_1x04_P2.54mm_Vertical": 1,
    }
    for name, minimum in required_products.items():
        if products[name] < minimum:
            fail(f"STEP model {name}: expected at least {minimum}, found {products[name]}")

    root_shape = re.search(
        r"SHAPE_REPRESENTATION\('',\(([\s\S]*?)\),#\d+\s*\);", text
    )
    if not root_shape:
        fail("could not locate the root assembly shape representation")
    placement_ids = re.findall(r"#(\d+)", root_shape.group(1))

    points = {
        match.group(1): tuple(float(value) for value in match.group(2).split(","))
        for match in re.finditer(
            r"#(\d+)\s*=\s*CARTESIAN_POINT\('',\(([^)]*)\)\)", text
        )
    }
    actual_origins: list[tuple[float, float, float]] = []
    for placement_id in placement_ids:
        placement = re.search(
            rf"#{placement_id}\s*=\s*AXIS2_PLACEMENT_3D\('',#(\d+),#\d+,#\d+\)",
            text,
        )
        if placement and placement.group(1) in points:
            actual_origins.append(points[placement.group(1)])

    missing = []
    for expected in EXPECTED_CONNECTOR_ORIGINS:
        if not any(
            all(close(actual[i], expected[i]) for i in range(3))
            for actual in actual_origins
        ):
            missing.append(expected)
    if missing:
        fail(f"connector origins missing or not seated at the PCB top datum: {missing}")

    if "aegismem-nucleo-carrier_PCB" not in products:
        fail("carrier PCB body is missing from the STEP assembly")

    print("PASS: AegisMem carrier STEP assembly")
    print("  PCB body: present")
    print("  J1/J2 1x15 female sockets: 2 present")
    print("  J5/J6 1x2 jumper headers: models present")
    print("  J7 1x5 I2C1/R1-CS header: model present")
    print("  J8 1x4 SPI1 header: model present")
    print("  Connector footprint origins: all six at Z=1.595 mm")
    print("  Scope: STEP structure/placement only; mating fit remains unverified")


if __name__ == "__main__":
    main()
