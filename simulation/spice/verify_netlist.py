#!/usr/bin/env python3
"""Verify that the SPICE abstraction still maps to the committed B2-J KiCad netlist."""
from __future__ import annotations
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NETLIST = ROOT / "hardware/kicad/aegismem-nucleo-carrier-rev-b2j/release/schematic.net"
FW_SOURCE = ROOT / "firmware/src/system_stm32l432.c"
BOARD_PINS = ROOT / "firmware/include/board_pins.h"

def child_blocks(text: str, section: str, child: str) -> list[str]:
    start = text.find("(" + section)
    if start < 0:
        raise ValueError(f"missing ({section}) section")
    out: list[str] = []
    depth = 0
    in_string = False
    escaped = False
    child_start = None
    i = start
    while i < len(text):
        ch = text[i]
        if in_string:
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                in_string = False
        else:
            if ch == '"':
                in_string = True
            elif ch == '(':
                if depth == 1 and text.startswith("(" + child, i):
                    child_start = i
                depth += 1
            elif ch == ')':
                depth -= 1
                if depth == 1 and child_start is not None:
                    out.append(text[child_start:i + 1])
                    child_start = None
                if depth == 0:
                    break
        i += 1
    return out

def field(block: str, key: str) -> str | None:
    m = re.search(r'\(' + re.escape(key) + r'\s+"([^"]*)"\)', block)
    return m.group(1) if m else None

def main() -> int:
    if not NETLIST.is_file():
        raise SystemExit(f"missing KiCad release netlist: {NETLIST}")
    text = NETLIST.read_text(encoding="utf-8", errors="replace")
    comps = {}
    for block in child_blocks(text, "components", "comp"):
        ref = field(block, "ref")
        val = field(block, "value")
        if ref:
            comps[ref] = val
    nets = {}
    for block in child_blocks(text, "nets", "net"):
        name = field(block, "name")
        if name:
            nodes = set(re.findall(r'\(node\s+\(ref "([^"]+)"\)\s+\(pin "([^"]+)"\)', block))
            nets[name] = nodes

    expected_components = {
        "U1": "TPS3828-33DBVR",
        "U2": "W25Q16RVCNJM",
        "U3": "MB85RS64TPNF-G-AME2",
        "R1": "10k",
        "R2": "1k",
        "C1": "100nF",
        "C2": "100nF",
        "C3": "100nF",
    }
    for ref, expected in expected_components.items():
        actual = comps.get(ref)
        if actual != expected:
            raise SystemExit(f"component mismatch {ref}: expected {expected!r}, got {actual!r}")

    expected_nodes = {
        "+3V3": {("U1", "5"), ("U2", "8"), ("U3", "8"), ("C1", "1"), ("C2", "1"), ("C3", "1")},
        "GND": {("U1", "2"), ("U2", "4"), ("U3", "4"), ("C1", "2"), ("C2", "2"), ("C3", "2")},
        "WDI": {("U1", "4"), ("R2", "1")},
        "NRST": {("U1", "1"), ("R1", "2")},
        "SPI_SCK": {("U2", "6"), ("U3", "6")},
        "SPI_MOSI": {("U2", "5"), ("U3", "5")},
        "SPI_MISO": {("U2", "2"), ("U3", "2")},
        "NOR_CS_N": {("U2", "1"), ("R3", "2")},
        "FRAM_CS_N": {("U3", "1"), ("R4", "2")},
    }
    for net, required in expected_nodes.items():
        actual = nets.get(net, set())
        missing = sorted(required - actual)
        if missing:
            raise SystemExit(f"net {net} missing expected nodes: {missing}; actual={sorted(actual)}")

    if field(text, "rev") != "B2-J":
        raise SystemExit("netlist revision is not B2-J")

    fw = FW_SOURCE.read_text(encoding="utf-8-sig")
    pins = BOARD_PINS.read_text(encoding="utf-8-sig")
    # The original NUCLEO baseline used PB3/PB4/PB5 for SPI1. B2-M
    # deliberately separates buses: SPI1 is PA5/PA6/PA7, SPI3 is PB3/PB4/PB5,
    # and both groups retain low GPIO slew. Rev-A also uses PA5/PA6/PA7.
    pa_spi_low_speed = "GPIO_OSPEEDR(GPIOA_BASE) &= ~((3UL << 10) | (3UL << 12) | (3UL << 14));"
    b2m_pb_spi3_low_speed = "GPIO_OSPEEDR(GPIOB_BASE) &= ~((3UL << 6) | (3UL << 8) | (3UL << 10) |\n                                  (3UL << 12) | (3UL << 14));"
    if fw.count(pa_spi_low_speed) < 2 or b2m_pb_spi3_low_speed not in fw:
        raise SystemExit("B2-M SPI1 PA5/PA6/PA7 and SPI3 PB3/PB4/PB5 must retain low GPIO speed")
    if not re.search(r"#define BOARD_SPI1_SCK_HZ\s+2000000U", pins) or not re.search(r"#define BOARD_SPI3_SCK_HZ\s+2000000U", pins):
        raise SystemExit("expected validated 2 MHz SPI1 and SPI3 clock profiles")

    result = {
        "status": "PASS",
        "netlist": str(NETLIST.relative_to(ROOT)).replace("\\", "/"),
        "revision": "B2-J",
        "component_checks": len(expected_components),
        "net_checks": len(expected_nodes),
        "firmware_spi_speed": "LOW (OSPEEDR=00; B2-M SPI1+SPI3)",
        "spi_clock_hz": 2000000,
        "components": expected_components,
    }
    print(json.dumps(result, indent=2))
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
