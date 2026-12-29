#!/usr/bin/env python3
"""Legacy Rev-A-only checker; active Rev B2-J checks live in the revisioned KiCad folder.

H-03: AegisMem Pin-Map Consistency Checker

Cross-checks hardware/kicad/aegismem-rev-a/pin-map.csv against:
  1. KiCad XML netlist (aegismem-rev-a.xml)
  2. Optional C firmware pin header (firmware/include/board_pins.h)

Exits 0 if all checked mappings match, 1 if any mismatch is found.
Never modifies any source file.
"""

from __future__ import annotations

import argparse
import csv
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Dict, List, Tuple


def normalize_net(name: str) -> str:
    """Normalize KiCad net names for comparison (strip leading '/', whitespace)."""
    n = name.strip()
    if n.startswith("/"):
        n = n[1:]
    return n


def parse_xml_netlist(xml_path: Path) -> Dict[Tuple[str, str], str]:
    """Return mapping of (ref, pin_num) -> normalized net name from KiCad XML."""
    tree = ET.parse(xml_path)
    root = tree.getroot()
    pin_to_net: Dict[Tuple[str, str], str] = {}
    for net in root.findall("./nets/net"):
        net_name = normalize_net(net.attrib.get("name", ""))
        for node in net.findall("node"):
            ref = node.attrib.get("ref", "").strip()
            pin = node.attrib.get("pin", "").strip()
            if ref and pin:
                pin_to_net[(ref, pin)] = net_name
    return pin_to_net


def extract_ref_and_pins(signal_field: str, pin_field: str) -> List[Tuple[str, str]]:
    """
    Parse rows like:
      'U1 PA0', '6'
      'U1 VDD / VDDA', '1,17 / 5'
      'U1 VSS / exposed pad', '16,32,33'
      'J1 SWD', '1'
    """
    m = re.match(r"^([A-Z]+\d+)\b", signal_field.strip())
    if not m:
        return []
    ref = m.group(1)
    # Split on comma or slash to collect all numeric pin tokens
    pins = re.findall(r"\d+", pin_field)
    return [(ref, p) for p in pins]


def parse_pin_map_csv(csv_path: Path) -> List[Tuple[str, str, str, str]]:
    """Return list of (ref, pin, expected_net, description)."""
    entries: List[Tuple[str, str, str, str]] = []
    with csv_path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            signal = (row.get("Signal / component") or "").strip()
            pin_str = (row.get("Pin number") or "").strip()
            net = normalize_net(row.get("Net") or "")
            func = (row.get("Function") or "").strip()
            for ref, pin in extract_ref_and_pins(signal, pin_str):
                entries.append((ref, pin, net, f"{signal} ({func})"))
    return entries


def check_firmware_header(header_path: Path) -> List[str]:
    """
    Verify firmware/include/board_pins.h declares the expected STM32L432KCU6
    physical pin numbers matching pin-map.csv.
    """
    expected_pins = {
        "BOARD_PIN_FAULT_LED_NUM": "6",
        "BOARD_PIN_RECOVERED_LED_NUM": "7",
        "BOARD_PIN_NOR_CS_NUM": "10",
        "BOARD_PIN_SPI_SCK_NUM": "11",
        "BOARD_PIN_SPI_MISO_NUM": "12",
        "BOARD_PIN_SPI_MOSI_NUM": "13",
        "BOARD_PIN_FRAM_CS_NUM": "14",
        "BOARD_PIN_WDI_NUM": "15",
        "BOARD_PIN_UART_TX_NUM": "19",
        "BOARD_PIN_UART_RX_NUM": "20",
        "BOARD_PIN_SWDIO_NUM": "23",
        "BOARD_PIN_SWCLK_NUM": "24",
        "BOARD_PIN_NRST_NUM": "4",
        "BOARD_PIN_BOOT0_NUM": "31",
    }
    text = header_path.read_text(encoding="utf-8")
    errors: List[str] = []
    for macro, exp_val in expected_pins.items():
        m = re.search(rf"#define\s+{re.escape(macro)}\s+\(?(\d+)U?\)?", text)
        if not m:
            errors.append(f"[FW MISSING] Macro {macro} not found in {header_path}")
        elif m.group(1) != exp_val:
            errors.append(
                f"[FW MISMATCH] {macro}: header has {m.group(1)}, expected {exp_val}"
            )
    return errors


def main() -> int:
    repo_root = Path(__file__).resolve().parents[2]
    default_hw = repo_root / "hardware" / "kicad" / "aegismem-rev-a"

    parser = argparse.ArgumentParser(description="Check AegisMem pin-map consistency.")
    parser.add_argument(
        "--pin-map", type=Path, default=default_hw / "pin-map.csv", help="Path to pin-map.csv"
    )
    parser.add_argument(
        "--netlist", type=Path, default=default_hw / "aegismem-rev-a.xml", help="Path to KiCad XML netlist"
    )
    parser.add_argument(
        "--fw-header",
        type=Path,
        default=repo_root / "firmware" / "include" / "board_pins.h",
        help="Optional firmware board_pins.h to cross-check",
    )
    parser.add_argument(
        "--strict-rail-names",
        action="store_true",
        help="Treat '3V3' vs '+3V3' alias as a failure instead of a warning",
    )
    args = parser.parse_args()

    if not args.pin_map.is_file():
        print(f"ERROR: pin-map file not found: {args.pin_map}", file=sys.stderr)
        return 1
    netlist_available = args.netlist.is_file()
    if not netlist_available:
        print(f"NOTICE: KiCad XML netlist is not committed: {args.netlist}")
        print("NOTICE: Running firmware package-pin checks only; net-to-pad validation is NOT performed.")

    xml_map = parse_xml_netlist(args.netlist) if netlist_available else {}
    csv_entries = parse_pin_map_csv(args.pin_map)

    errors: List[str] = []
    warnings: List[str] = []
    checked = 0

    if netlist_available:
        for ref, pin, exp_net, desc in csv_entries:
            checked += 1
            actual_net = xml_map.get((ref, pin))
            if actual_net is None:
                errors.append(f"[MISSING IN XML] {ref} pin {pin} (expected net '{exp_net}') -- {desc}")
                continue
            if actual_net == exp_net:
                continue
            # Handle common '3V3' vs '+3V3' notation drift explicitly
            if {actual_net, exp_net} == {"3V3", "+3V3"}:
                msg = f"[RAIL ALIAS] {ref} pin {pin}: pin-map.csv='{exp_net}' vs XML='{actual_net}' -- {desc}"
                if args.strict_rail_names:
                    errors.append(msg)
                else:
                    warnings.append(msg)
            else:
                errors.append(
                    f"[NET MISMATCH] {ref} pin {pin}: pin-map.csv='{exp_net}' vs XML='{actual_net}' -- {desc}"
                )

    fw_checked = False
    if args.fw_header and args.fw_header.is_file():
        fw_checked = True
        errors.extend(check_firmware_header(args.fw_header))

    print("=== AegisMem Pin-Map Consistency Report ===")
    print(f"  pin-map.csv : {args.pin_map}")
    print(f"  XML netlist : {args.netlist}")
    print(f"  Pins checked: {checked}")
    print(f"  FW header   : {args.fw_header if fw_checked else '(not present, skipped)'}")
    print(f"  Warnings    : {len(warnings)}")
    print(f"  Errors      : {len(errors)}")

    for w in warnings:
        print(f"  WARN: {w}")
    for e in errors:
        print(f"  ERR : {e}")

    if not fw_checked:
        errors.append(f"[FW MISSING] Firmware pin header not found: {args.fw_header}")
    if errors:
        print("RESULT: FAIL")
        return 1
    if not netlist_available:
        print("RESULT: PARTIAL PASS (firmware package-pin constants only; KiCad net-to-pad check unavailable)")
        return 0
    print("RESULT: PASS" + (" (with warnings)" if warnings else ""))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
