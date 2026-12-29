#!/usr/bin/env python3
"""Verify NUCLEO-L432KC connector and J7 expansion pad nets."""
from pathlib import Path
import pcbnew

pcb = Path(__file__).with_name("aegismem-nucleo-carrier.kicad_pcb")
board = pcbnew.LoadBoard(str(pcb))
fps = {fp.GetReference(): fp for fp in board.GetFootprints()}
expected_nucleo = {
    ("J1", "3"): "NRST", ("J1", "4"): "GND",
    ("J1", "6"): "FRAM_CS_MCU", ("J1", "7"): "PB7_SPARE",
    ("J1", "8"): "PB6_SPARE", ("J1", "9"): "WDI",
    ("J1", "12"): "CS_AUX_N",
    ("J2", "2"): "GND", ("J2", "3"): "NRST",
    ("J2", "6"): "SPI_MOSI", ("J2", "7"): "SPI_MISO",
    ("J2", "8"): "SPI_SCK", ("J2", "9"): "NOR_CS_MCU",
    ("J2", "11"): "RECOVERED_LED_N", ("J2", "12"): "FAULT_LED_N",
    ("J2", "14"): "+3V3",
}
expected_j7 = {
    ("J7", "1"): "+3V3",
    ("J7", "2"): "GND",
    ("J7", "3"): "PB6_SPARE",
    ("J7", "4"): "PB7_SPARE",
    ("J7", "5"): "CS_AUX_N",
}

def check_mapping(expected: dict[tuple[str, str], str]) -> list[str]:
    errors = []
    for (ref, pin_no), expected_net in expected.items():
        fp = fps.get(ref)
        pad = next((p for p in fp.Pads() if p.GetNumber() == pin_no), None) if fp else None
        actual = pad.GetNetname() if pad else None
        if actual != expected_net:
            errors.append(f"{ref}.{pin_no}: expected {expected_net}, got {actual}")
    return errors

errors = check_mapping(expected_nucleo) + check_mapping(expected_j7)
if errors:
    print("FAIL: carrier connector/expansion pin map")
    print("\n".join(errors))
    raise SystemExit(1)
print(f"PASS: {len(expected_nucleo)} NUCLEO connector assignments match ST UM1956 Rev 6")
print(f"PASS: {len(expected_j7)} J7 expansion pins match the documented pin order")
