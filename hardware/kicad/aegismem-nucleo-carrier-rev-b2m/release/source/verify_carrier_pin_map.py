#!/usr/bin/env python3
from __future__ import annotations

import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

import pcbnew

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BOARD_PATH = HERE / "aegismem-nucleo-carrier.kicad_pcb"
SCHEMATIC_NETLIST = HERE / "main-netlist.xml"
PIN_MAP_CSV = HERE / "pin-map.csv"
HEADER = ROOT / "firmware" / "include" / "board_pins.h"

EXPECTED = {
    ("J1", "3"): "NRST",
    ("J1", "4"): "GND",
    ("J1", "6"): "FRAM_CS_MCU",
    ("J1", "7"): "I2C1_SDA",
    ("J1", "8"): "I2C1_SCL",
    ("J1", "12"): "FRAM1_CS_MCU",
    ("J1", "14"): "SPI3_MOSI",
    ("J1", "15"): "SPI3_MISO",
    ("J2", "2"): "GND",
    ("J2", "3"): "NRST",
    ("J2", "6"): "SPI1_MOSI",
    ("J2", "7"): "SPI1_MISO",
    ("J2", "8"): "SPI1_SCK",
    ("J2", "9"): "NOR_CS_MCU",
    ("J2", "11"): "RECOVERED_LED_N",
    ("J2", "12"): "FAULT_LED_N",
    ("J2", "14"): "+3V3",
    ("J2", "15"): "SPI3_SCK",
    ("J7", "1"): "+3V3",
    ("J7", "2"): "GND",
    ("J7", "3"): "I2C1_SCL",
    ("J7", "4"): "I2C1_SDA",
    ("J7", "5"): "FRAM1_CS_MCU",
    ("J8", "1"): "SPI1_SCK",
    ("J8", "2"): "GND",
    ("J8", "3"): "SPI1_MISO",
    ("J8", "4"): "SPI1_MOSI",
}

MACROS = {
    "BOARD_PIN_SPI_SCK_PORT": "BOARD_PORT_B",
    "BOARD_PIN_SPI_SCK_BIT": "3U",
    "BOARD_PIN_SPI_SCK_NUM": "26U",
    "BOARD_PIN_SPI_MISO_PORT": "BOARD_PORT_B",
    "BOARD_PIN_SPI_MISO_BIT": "4U",
    "BOARD_PIN_SPI_MISO_NUM": "27U",
    "BOARD_PIN_SPI_MOSI_PORT": "BOARD_PORT_B",
    "BOARD_PIN_SPI_MOSI_BIT": "5U",
    "BOARD_PIN_SPI_MOSI_NUM": "28U",
    "BOARD_PIN_SPI1_PORT": "BOARD_PORT_A",
    "BOARD_PIN_SPI1_SCK_BIT": "5U",
    "BOARD_PIN_SPI1_SCK_NUM": "11U",
    "BOARD_PIN_SPI1_MISO_BIT": "6U",
    "BOARD_PIN_SPI1_MISO_NUM": "12U",
    "BOARD_PIN_SPI1_MOSI_BIT": "7U",
    "BOARD_PIN_SPI1_MOSI_NUM": "13U",
    "BOARD_PIN_FRAM1_CS_PORT": "BOARD_PORT_A",
    "BOARD_PIN_NOR_CS_PORT": "BOARD_PORT_A",
    "BOARD_PIN_NOR_CS_BIT": "4U",
    "BOARD_PIN_FRAM_CS_PORT": "BOARD_PORT_B",
    "BOARD_PIN_FRAM_CS_BIT": "0U",
    "BOARD_PIN_FRAM1_CS_BIT": "8U",
    "BOARD_PIN_I2C_SCL_PORT": "BOARD_PORT_B",
    "BOARD_PIN_I2C_SCL_BIT": "6U",
    "BOARD_PIN_I2C_SDA_PORT": "BOARD_PORT_B",
    "BOARD_PIN_I2C_SDA_BIT": "7U",
    "BOARD_NUCLEO_SPI_SB16_MUST_BE_OPEN": "1U",
    "BOARD_NUCLEO_SPI_SB18_MUST_BE_OPEN": "1U",
    "BOARD_NUCLEO_SPI_SCK_LED_SB15_SHARED": "1U",
    "BOARD_SPI1_BR_BITS": "0U",
    "BOARD_SPI1_SCK_HZ": "2000000U",
    "BOARD_SPI3_BR_BITS": "0U",
    "BOARD_SPI3_SCK_HZ": "2000000U",
    "BOARD_I2C1_TIMINGR": "0x00000E14UL",
    "BOARD_I2C1_SCL_HZ": "100000U",
}

def fail(message: str) -> None:
    print("FAIL:", message)
    raise SystemExit(1)

board = pcbnew.LoadBoard(str(BOARD_PATH))
pcb_nets = {}
for fp in board.GetFootprints():
    ref = str(fp.GetReference())
    for pad in fp.Pads():
        pcb_nets[(ref, str(pad.GetNumber()))] = str(pad.GetNetname())

if not SCHEMATIC_NETLIST.is_file():
    fail("main schematic netlist is missing; export it from the B2-M schematic")
xml = ET.parse(SCHEMATIC_NETLIST).getroot()
sch_nets = {}
for net in xml.find("nets"):
    for node in net.findall("node"):
        sch_nets[(node.attrib["ref"], node.attrib["pin"])] = net.attrib["name"]

for key, expected in EXPECTED.items():
    pcb_net = pcb_nets.get(key)
    sch_net = sch_nets.get(key)
    if pcb_net != expected:
        fail(f"PCB {key[0]}.{key[1]}: expected {expected}, found {pcb_net}")
    if sch_net != expected:
        fail(f"Schematic {key[0]}.{key[1]}: expected {expected}, found {sch_net}")

header = HEADER.read_text(encoding="utf-8")
match = re.search(r"#if defined\(AEGIS_BOARD_B2M\)(.*?)#elif", header, re.S)
if not match:
    fail("B2M board pin block not found in board_pins.h")
block = match.group(1)
for name, expected in MACROS.items():
    m = re.search(rf"^\s*#define\s+{re.escape(name)}\s+(\S+)", block + header, re.M)
    if not m or m.group(1) != expected:
        fail(f"board_pins.h {name}: expected {expected}, found {m.group(1) if m else 'missing'}")

for stale in ("PB6_SPARE", "PB7_SPARE", "CS_AUX_N", "SPI_MOSI", "SPI_MISO", "SPI_SCK", "B2-J"):
    if stale in (HERE / "aegismem-nucleo-carrier.kicad_sch").read_text(encoding="utf-8"):
        fail(f"stale B2-J schematic label remains: {stale}")

text_items = [d.GetText() for d in board.GetDrawings() if isinstance(d, pcbnew.PCB_TEXT)]
if "SB15+SB16+SB18 OPEN (SPI3/I2C1)" not in text_items:
    fail("carrier silkscreen is missing the SB15/SB16/SB18 open instruction")

# Ensure visible reference/value fields and board text are not clipped by
# either board edge. Copper-only release plots intentionally omit these labels.
outline = board.GetBoardEdgesBoundingBox()
outline_min_x = outline.GetX() / 1_000_000
outline_min_y = outline.GetY() / 1_000_000
outline_max_x = (outline.GetX() + outline.GetWidth()) / 1_000_000
outline_max_y = (outline.GetY() + outline.GetHeight()) / 1_000_000
silk_layers = {pcbnew.F_SilkS, pcbnew.B_SilkS}


def verify_silkscreen_bounds(item, label):
    if not item.IsVisible() or item.GetLayer() not in silk_layers:
        return
    bounds = item.GetBoundingBox()
    min_x = bounds.GetX() / 1_000_000
    min_y = bounds.GetY() / 1_000_000
    max_x = (bounds.GetX() + bounds.GetWidth()) / 1_000_000
    max_y = (bounds.GetY() + bounds.GetHeight()) / 1_000_000
    margin = 0.05
    if (min_x < outline_min_x + margin or min_y < outline_min_y + margin
            or max_x > outline_max_x - margin or max_y > outline_max_y - margin):
        fail(f"carrier silkscreen text outside board outline: {label}")


for fp in board.GetFootprints():
    verify_silkscreen_bounds(fp.Reference(), f"{fp.GetReference()} reference")
    verify_silkscreen_bounds(fp.Value(), f"{fp.GetReference()} value")
for drawing in board.GetDrawings():
    if isinstance(drawing, pcbnew.PCB_TEXT):
        verify_silkscreen_bounds(drawing, f"board text {drawing.GetText()!r}")

if not PIN_MAP_CSV.is_file():
    fail("pin-map.csv is missing")
import csv
with PIN_MAP_CSV.open(newline="", encoding="utf-8") as stream:
    csv_rows = {(row["Reference"], row["Pad"]): row["Net"] for row in csv.DictReader(stream)}
for key, expected in EXPECTED.items():
    if csv_rows.get(key) != expected:
        fail(f"pin-map.csv {key[0]}.{key[1]} is stale or incorrect")
drc = (HERE / "drc-report.txt").read_text(encoding="utf-8")
erc = (HERE / "erc-report.txt").read_text(encoding="utf-8")
if "Found 0 DRC violations" not in drc or not ("Found 0 unconnected items" in drc or "Found 0 unconnected pads" in drc):
    fail("carrier DRC report is not clean")
if "ERC messages: 0  Errors 0  Warnings 0" not in erc:
    fail("carrier schematic ERC report is not clean")
print(f"PASS: {len(EXPECTED)} connector pin assignments match PCB and schematic.")
print(f"PASS: {len(MACROS)} B2-M firmware pin/bus macros match the carrier routing.")
print("PASS: solder-bridge warning and stale-label checks.")
print("PASS: all visible F/B silkscreen text bounds remain inside the carrier outline.")
