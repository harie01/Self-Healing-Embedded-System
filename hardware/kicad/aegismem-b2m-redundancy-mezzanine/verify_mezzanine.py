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

OUTRIGGER_HOLES = {"H3": (38.5, 8.0), "H4": (38.5, 40.0)}
KEEPOUT_RADIUS_MM = 3.2

for ref, expected_xy in OUTRIGGER_HOLES.items():
    hole = footprint(mezz, ref)
    actual_xy = (
        hole.GetPosition().x / 1_000_000,
        hole.GetPosition().y / 1_000_000,
    )
    if math.dist(actual_xy, expected_xy) > 0.001:
        fail(f"{ref} position mismatch: expected {expected_xy}, got {actual_xy}")
    pads = list(hole.Pads())
    if len(pads) != 1 or pads[0].GetAttribute() != pcbnew.PAD_ATTRIB_NPTH:
        fail(f"{ref} must be a single non-plated M2.5 mounting hole")
    if abs(pads[0].GetDrillSize().x / 1_000_000 - 2.7) > 0.01:
        fail(f"{ref} drill diameter must remain 2.7 mm")

expected_keepouts = {
    f"MEZZ_{ref}_COPPER_KEEPOUT" for ref in OUTRIGGER_HOLES
}
actual_keepouts = set()
for zone in mezz.Zones():
    name = str(zone.GetZoneName())
    if name not in expected_keepouts:
        continue
    actual_keepouts.add(name)
    if not zone.GetIsRuleArea():
        fail(f"{name} is not a rule area")
    layers = zone.GetLayerSet()
    if not layers.Contains(pcbnew.F_Cu) or not layers.Contains(pcbnew.B_Cu):
        fail(f"{name} must cover F.Cu and B.Cu")
    if not zone.GetDoNotAllowTracks() or not zone.GetDoNotAllowVias():
        fail(f"{name} must block tracks and vias")
    if not zone.GetDoNotAllowZoneFills() or zone.GetDoNotAllowPads():
        fail(f"{name} must block zone fills while permitting its own NPTH pad")
if actual_keepouts != expected_keepouts:
    fail(f"missing or duplicate outrigger copper keepouts: {sorted(actual_keepouts)}")

# Rule areas intentionally permit the mounting-hole NPTH pads themselves.
# Independently verify every copper pad and track remains outside the 3.2 mm
# radial exclusion envelope, including pad/track copper extents.
for ref, (cx, cy) in OUTRIGGER_HOLES.items():
    for fp in mezz.GetFootprints():
        for pad in fp.Pads():
            if pad.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH:
                continue
            pos = pad.GetPosition()
            px, py = pos.x / 1_000_000, pos.y / 1_000_000
            width = pad.GetSize().x / 1_000_000
            height = pad.GetSize().y / 1_000_000
            edge_clearance = math.dist((cx, cy), (px, py)) - math.hypot(width, height) / 2
            if edge_clearance < KEEPOUT_RADIUS_MM:
                fail(f"{ref} copper-pad clearance to {fp.GetReference()}.{pad.GetNumber()} is {edge_clearance:.3f} mm")
    for track in mezz.GetTracks():
        if isinstance(track, pcbnew.PCB_VIA):
            pos = track.GetPosition()
            distance = math.dist((cx, cy), (pos.x / 1_000_000, pos.y / 1_000_000))
            copper_radius = track.GetWidth(pcbnew.F_Cu) / 2_000_000
        else:
            start, end = track.GetStart(), track.GetEnd()
            ax, ay = start.x / 1_000_000, start.y / 1_000_000
            bx, by = end.x / 1_000_000, end.y / 1_000_000
            vx, vy = bx - ax, by - ay
            denom = vx * vx + vy * vy
            t = max(0.0, min(1.0, ((cx - ax) * vx + (cy - ay) * vy) / denom)) if denom else 0.0
            distance = math.dist((cx, cy), (ax + t * vx, ay + t * vy))
            copper_radius = track.GetWidth() / 2_000_000
        if distance - copper_radius < KEEPOUT_RADIUS_MM:
            fail(f"{ref} copper-track/via clearance is below {KEEPOUT_RADIUS_MM:.1f} mm")

# Check the projected rail envelopes against carrier top-side footprints and
# mezzanine bottom-side connector footprints. Bounding-box circumradii make
# this a conservative XY clearance screen; the final assembled STEP/fit check
# and physical inspection are still required.
RAIL_PATHS = (
    ((66.0, 4.0), (88.5, 10.0)),
    ((66.0, 44.0), (88.5, 42.0)),
)
MIN_COMPONENT_GAP_MM = 0.5


def point_to_segment(point, start, end):
    vx, vy = end[0] - start[0], end[1] - start[1]
    denom = vx * vx + vy * vy
    t = max(0.0, min(1.0, (
        (point[0] - start[0]) * vx + (point[1] - start[1]) * vy
    ) / denom)) if denom else 0.0
    return math.dist(point, (start[0] + t * vx, start[1] + t * vy))


def footprint_envelope(fp):
    bounds = fp.GetBoundingBox()
    width, height = bounds.GetWidth() / 1_000_000, bounds.GetHeight() / 1_000_000
    center = (
        (bounds.GetX() + bounds.GetWidth() / 2) / 1_000_000,
        (bounds.GetY() + bounds.GetHeight() / 2) / 1_000_000,
    )
    return center, math.hypot(width, height) / 2


min_projected_gap = math.inf
for fp in carrier.GetFootprints():
    ref = str(fp.GetReference())
    if ref in {"H1", "H2", "H3", "H4", "H5", "H6"}:
        continue
    center, radius = footprint_envelope(fp)
    for anchor, endpoint in RAIL_PATHS:
        beam_gap = point_to_segment(center, anchor, endpoint) - radius - 3.0
        boss_gap = math.dist(center, anchor) - radius - 3.6
        min_projected_gap = min(min_projected_gap, beam_gap, boss_gap)
        if beam_gap < MIN_COMPONENT_GAP_MM:
            fail(f"rail beam XY envelope conflicts with carrier {ref}: {beam_gap:.3f} mm")
        if boss_gap < MIN_COMPONENT_GAP_MM:
            fail(f"rail anchor boss XY envelope conflicts with carrier {ref}: {boss_gap:.3f} mm")

for fp in mezz.GetFootprints():
    if fp.GetLayer() != pcbnew.B_Cu or str(fp.GetReference()) in {"H1", "H2", "H3", "H4"}:
        continue
    center, radius = footprint_envelope(fp)
    for anchor, endpoint in RAIL_PATHS:
        beam_gap = point_to_segment(center, anchor, endpoint) - radius - 3.0
        boss_gap = math.dist(center, endpoint) - radius - 3.6
        min_projected_gap = min(min_projected_gap, beam_gap, boss_gap)
        if beam_gap < MIN_COMPONENT_GAP_MM:
            fail(f"rail beam XY envelope conflicts with mezzanine bottom-side {fp.GetReference()}: {beam_gap:.3f} mm")
        if boss_gap < MIN_COMPONENT_GAP_MM:
            fail(f"rail end-boss XY envelope conflicts with mezzanine bottom-side {fp.GetReference()}: {boss_gap:.3f} mm")

# Reject visible reference/value or drawing text that extends beyond the
# physical board outline. This catches the H1 reference-field clipping that
# previously appeared in the mezzanine layer artwork.
outline = mezz.GetBoardEdgesBoundingBox()
outline_min_x = outline.GetX() / 1_000_000
outline_min_y = outline.GetY() / 1_000_000
outline_max_x = (outline.GetX() + outline.GetWidth()) / 1_000_000
outline_max_y = (outline.GetY() + outline.GetHeight()) / 1_000_000
silk_layers = {pcbnew.F_SilkS, pcbnew.B_SilkS}


def verify_silkscreen_text(item, description):
    if not item.IsVisible() or item.GetLayer() not in silk_layers:
        return
    bounds = item.GetBoundingBox()
    min_x = bounds.GetX() / 1_000_000
    min_y = bounds.GetY() / 1_000_000
    max_x = (bounds.GetX() + bounds.GetWidth()) / 1_000_000
    max_y = (bounds.GetY() + bounds.GetHeight()) / 1_000_000
    margin = 0.05
    if (
        min_x < outline_min_x + margin
        or min_y < outline_min_y + margin
        or max_x > outline_max_x - margin
        or max_y > outline_max_y - margin
    ):
        fail(
            f"silkscreen text outside board outline: {description} "
            f"bounds=({min_x:.2f},{min_y:.2f})..({max_x:.2f},{max_y:.2f}) mm"
        )


for fp in mezz.GetFootprints():
    verify_silkscreen_text(fp.Reference(), f"{fp.GetReference()} reference")
    verify_silkscreen_text(fp.Value(), f"{fp.GetReference()} value")
for drawing in mezz.GetDrawings():
    if isinstance(drawing, pcbnew.PCB_TEXT):
        verify_silkscreen_text(drawing, f"board text {drawing.GetText()!r}")

print(f"PASS: {len(EXPECTED)} mezzanine pad nets match the circuit definition.")
print("PASS: J1/J2 connector pads align to carrier J8/J7, including net names.")
print("PASS: H1/H2 carrier alignment and H3/H4 outrigger mounting-hole geometry.")
print("PASS: F.Cu/B.Cu keepouts and measured pad/track/via clearances.")
if math.isfinite(min_projected_gap):
    print(f"PASS: minimum projected XY gap from rail outer edge to non-mounting footprint envelope: {min_projected_gap:.2f} mm.")
print("PASS: all visible F/B silkscreen text bounds remain inside the mezzanine outline.")
print("PASS: B.Cu GND plane and component-value checks.")
