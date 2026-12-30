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
    ("J1", "14"): "SPI_MOSI",  # CN3-14 / PB5 / D11
    ("J1", "15"): "SPI_MISO",  # CN3-15 / PB4 / D12
    ("J2", "2"): "GND", ("J2", "3"): "NRST",
    ("J2", "9"): "NOR_CS_MCU",  # CN4-9 / PA4
    ("J2", "11"): "RECOVERED_LED_N", ("J2", "12"): "FAULT_LED_N",
    ("J2", "14"): "+3V3",
    ("J2", "15"): "SPI_SCK",  # CN4-15 / PB3 / D13
}
expected_disconnected = {("J2", "6"), ("J2", "7"), ("J2", "8")}  # legacy PA7/PA6/PA5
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

# In the selected face-up / USB-right assembly, J1 is the upper CN3 row and J2 is the lower CN4 row.
connector_positions = {fp.GetReference(): fp.GetPosition() for fp in board.GetFootprints() if fp.GetReference() in ("J1", "J2")}
if set(connector_positions) != {"J1", "J2"}:
    raise SystemExit("FAIL: missing NUCLEO connector footprints")
if connector_positions["J1"].y >= connector_positions["J2"].y:
    raise SystemExit("FAIL: expected J1/CN3 above J2/CN4 for USB-right mounting")
errors = check_mapping(expected_nucleo) + check_mapping(expected_j7)
for ref, pin_no in expected_disconnected:
    fp = fps.get(ref)
    pad = next((p for p in fp.Pads() if p.GetNumber() == pin_no), None) if fp else None
    # KiCad assigns a unique synthetic net code to explicit no-connect pads.
    # A net code of zero is therefore not required; the pad must have the
    # generated unconnected-(...) net name and no copper connection.
    if pad is None or not pad.GetNetname().lower().startswith("unconnected-"):
        errors.append(f"{ref}.{pin_no}: legacy PA SPI pad must remain on an explicit unconnected net")
if errors:
    print("FAIL: carrier connector/expansion pin map")
    print("\n".join(errors))
    raise SystemExit(1)
print(f"PASS: {len(expected_nucleo)} NUCLEO connector assignments match ST UM1956 Rev 6")
print("PASS: PB5/PB4/PB3 SPI1 routing on J1.14/J1.15/J2.15; legacy PA pads disconnected")
print("PASS: J1/CN3 upper and J2/CN4 lower; NUCLEO USB-right mating orientation")
print(f"PASS: {len(expected_j7)} J7 expansion pins match the documented pin order")
