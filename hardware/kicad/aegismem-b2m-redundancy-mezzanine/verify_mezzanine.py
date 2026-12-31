#!/usr/bin/env python3
from __future__ import annotations

import math
import sys
from pathlib import Path

import pcbnew

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
MEZZ_PATH = HERE / "aegismem-b2m-redundancy-mezzanine.kicad_pcb"
CARRIER_PATH = ROOT / "hardware" / "kicad" / "aegismem-nucleo-carrier-rev-b2m" / "aegismem-nucleo-carrier.kicad_pcb"
OFFSET = (50.0, 2.0)

EXPECTED = {
    ("J1", "1"): "SPI1_SCK", ("J1", "2"): "GND",
    ("J1", "3"): "SPI1_MISO", ("J1", "4"): "SPI1_MOSI",
    ("J2", "1"): "+3V3", ("J2", "2"): "GND",
    ("J2", "3"): "I2C1_SCL", ("J2", "4"): "I2C1_SDA",
    ("J2", "5"): "FRAM1_CS_MCU",
    ("U1", "1"): "FRAM1_CS_MCU", ("U1", "2"): "SPI1_MISO",
    ("U1", "3"): "FRAM1_WP_N", ("U1", "4"): "GND",
    ("U1", "5"): "SPI1_MOSI", ("U1", "6"): "SPI1_SCK",
    ("U1", "7"): "FRAM1_HOLD_N", ("U1", "8"): "+3V3",
    ("U2", "1"): "GND", ("U2", "2"): "GND", ("U2", "3"): "GND",
    ("U2", "4"): "GND", ("U2", "5"): "I2C1_SDA",
    ("U2", "6"): "I2C1_SCL", ("U2", "7"): "GND", ("U2", "8"): "+3V3",
    ("TP1", "1"): "SPI1_SCK", ("TP2", "1"): "SPI1_MISO",
    ("TP3", "1"): "SPI1_MOSI", ("TP4", "1"): "I2C1_SCL",
    ("TP5", "1"): "I2C1_SDA", ("TP6", "1"): "FRAM1_CS_MCU",
}

def fail(message: str) -> None:
    print("FAIL:", message)
    raise SystemExit(1)

def footprint(board, ref):
    found = [fp for fp in board.GetFootprints() if str(fp.GetReference()) == ref]
    if len(found) != 1:
        fail(f"expected exactly one footprint {ref}, found {len(found)}")
    return found[0]

mezz = pcbnew.LoadBoard(str(MEZZ_PATH))
carrier = pcbnew.LoadBoard(str(CARRIER_PATH))
pcb_nets = {}
for fp in mezz.GetFootprints():
    ref = str(fp.GetReference())
    for pad in fp.Pads():
        pcb_nets[(ref, str(pad.GetNumber()))] = str(pad.GetNetname())

for key, expected in EXPECTED.items():
    actual = pcb_nets.get(key)
    if actual != expected:
        fail(f"mezzanine {key[0]}.{key[1]}: expected {expected}, found {actual}")

for ref, value in (("U1", "MB85RS64TPNF-G-AME2"), ("U2", "MB85RC64TA")):
    if str(footprint(mezz, ref).GetValue()) != value:
        fail(f"{ref} value is not {value}")
if str(footprint(mezz, "TP6").GetValue()) != "CS#":
    fail("TP6 must be labelled CS# (active low)")
if not any(z.GetLayer() == pcbnew.B_Cu and str(z.GetNetname()) == "GND" for z in mezz.Zones()):
    fail("continuous B.Cu GND plane is missing")

import csv
pin_csv = HERE / "pin-map.csv"
if not pin_csv.is_file():
    fail("mezzanine pin-map.csv is missing")
with pin_csv.open(newline="", encoding="utf-8") as stream:
    csv_rows = {(row["Reference"], row["Pad"]): row["Net"] for row in csv.DictReader(stream)}
for key, expected in EXPECTED.items():
    if csv_rows.get(key) != expected:
        fail(f"mezzanine pin-map.csv {key[0]}.{key[1]} is stale or incorrect")

bom = (HERE / "bom.csv").read_text(encoding="utf-8")
if "MB85RS64TPNF-G-AME2" not in bom or "MB85RC64TA" not in bom:
    fail("mezzanine BOM is missing one or both FRAM MPNs")
drc = (HERE / "drc-report.txt").read_text(encoding="utf-8")
if "Found 0 DRC violations" not in drc or not ("Found 0 unconnected items" in drc or "Found 0 unconnected pads" in drc):
    fail("mezzanine DRC report is not clean")

for main_ref, mezz_ref, pairs in (
    ("J7", "J2", [(1,1),(2,2),(3,3),(4,4),(5,5)]),
    ("J8", "J1", [(1,1),(2,2),(3,3),(4,4)]),
):
    mf=footprint(carrier,main_ref); df=footprint(mezz,mezz_ref)
    for mpin,dpin in pairs:
        mp=next(p for p in mf.Pads() if str(p.GetNumber())==str(mpin))
        dp=next(p for p in df.Pads() if str(p.GetNumber())==str(dpin))
        mxy=(mp.GetPosition().x/1e6,mp.GetPosition().y/1e6)
        dxy=(dp.GetPosition().x/1e6+OFFSET[0],dp.GetPosition().y/1e6+OFFSET[1])
        if math.dist(mxy,dxy)>0.01:
            fail(f"connector pad geometry mismatch: {main_ref}.{mpin} vs {mezz_ref}.{dpin}")
        if str(mp.GetNetname()) != str(dp.GetNetname()):
            fail(f"connector net mismatch: {main_ref}.{mpin} vs {mezz_ref}.{dpin}")

for main_ref, mezz_ref in (("H5","H1"),("H6","H2")):
    mp=footprint(carrier,main_ref).GetPosition()
    dp=footprint(mezz,mezz_ref).GetPosition()
    mxy=(mp.x/1e6,mp.y/1e6)
    dxy=(dp.x/1e6+OFFSET[0],dp.y/1e6+OFFSET[1])
    if math.dist(mxy,dxy)>0.01:
        fail(f"mounting-hole geometry mismatch: {main_ref} vs {mezz_ref}")

print(f"PASS: {len(EXPECTED)} mezzanine pad nets match the circuit definition.")
print("PASS: J1/J2 connector pads align to carrier J8/J7, including net names.")
print("PASS: H1/H2 mounting holes align to carrier H5/H6.")
print("PASS: B.Cu GND plane and component-value checks.")
