#!/usr/bin/env python3
"""Idempotently apply the Rev B2-J C1 placement and AegisMem title correction."""
from pathlib import Path
import pcbnew

ROOT = Path(__file__).resolve().parent
PCB = ROOT / "aegismem-nucleo-carrier.kicad_pcb"
board = pcbnew.LoadBoard(str(PCB))
if board is None:
    raise SystemExit("Could not load PCB")

def mm(value):
    return pcbnew.FromMM(value)

def pos(x, y):
    return pcbnew.VECTOR2I(mm(x), mm(y))

def near(point, x, y, tol=0.02):
    return abs(point.x / 1e6 - x) < tol and abs(point.y / 1e6 - y) < tol

fps = {fp.GetReference(): fp for fp in board.GetFootprints()}
c1, u1 = fps["C1"], fps["U1"]
current = c1.GetPosition()
original_layout = near(current, 54.0, 36.5)
final_layout = near(current, 54.0, 29.0)
if not (original_layout or final_layout):
    raise SystemExit(f"Unexpected C1 position: {current.x/1e6:.3f}, {current.y/1e6:.3f} mm")

if original_layout:
    old_pads = {p.GetNumber(): p.GetPosition() for p in c1.Pads()}
    old_plus, old_gnd = old_pads["1"], old_pads["2"]
    for item in list(board.GetTracks()):
        if isinstance(item, pcbnew.PCB_VIA) or item.GetLayer() != pcbnew.F_Cu:
            continue
        start, end = item.GetStart(), item.GetEnd()
        if start == old_plus or end == old_plus or start == old_gnd or end == old_gnd:
            board.Remove(item)
    for item in list(board.GetTracks()):
        if isinstance(item, pcbnew.PCB_VIA) and item.GetNetname() == "GND" and near(item.GetPosition(), 55.408, 37.133):
            board.Remove(item)
    c1.SetPosition(pos(54.0, 29.0))

pads = {p.GetNumber(): p for p in c1.Pads()}
u1_vdd = next(p for p in u1.Pads() if p.GetNumber() == "5")
c1_vdd, c1_gnd = pads["1"], pads["2"]

def has_segment(net, a, b):
    for item in board.GetTracks():
        if isinstance(item, pcbnew.PCB_VIA) or item.GetNetname() != net or item.GetLayer() != pcbnew.F_Cu:
            continue
        s, e = item.GetStart(), item.GetEnd()
        if (near(s, a.x / 1e6, a.y / 1e6) and near(e, b.x / 1e6, b.y / 1e6)) or (near(s, b.x / 1e6, b.y / 1e6) and near(e, a.x / 1e6, a.y / 1e6)):
            return True
    return False

if not has_segment("+3V3", c1_vdd.GetPosition(), u1_vdd.GetPosition()):
    track = pcbnew.PCB_TRACK(board)
    track.SetStart(c1_vdd.GetPosition())
    track.SetEnd(u1_vdd.GetPosition())
    track.SetWidth(mm(0.20))
    track.SetLayer(pcbnew.F_Cu)
    track.SetNet(c1_vdd.GetNet())
    board.Add(track)

via_pos = pos(55.5, 29.0)
vias = [v for v in board.GetTracks() if isinstance(v, pcbnew.PCB_VIA) and v.GetNetname() == "GND" and near(v.GetPosition(), 55.5, 29.0)]
if not vias:
    via = pcbnew.PCB_VIA(board)
    via.SetPosition(via_pos)
    via.SetWidth(mm(0.60))
    via.SetDrill(mm(0.30))
    via.SetViaType(pcbnew.VIATYPE_THROUGH)
    via.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
    via.SetNet(c1_gnd.GetNet())
    board.Add(via)

if not has_segment("GND", c1_gnd.GetPosition(), via_pos):
    track = pcbnew.PCB_TRACK(board)
    track.SetStart(c1_gnd.GetPosition())
    track.SetEnd(via_pos)
    track.SetWidth(mm(0.20))
    track.SetLayer(pcbnew.F_Cu)
    track.SetNet(c1_gnd.GetNet())
    board.Add(track)

for drawing in board.GetDrawings():
    if isinstance(drawing, pcbnew.PCB_TEXT):
        if "REV B2-I" in drawing.GetText():
            drawing.SetText(drawing.GetText().replace("REV B2-I", "REV B2-J"))
        if drawing.GetText() == "TPS3828":
            drawing.SetPosition(pos(55.5, 24.5))
        if drawing.GetText() == "AEGISMEM NUCLEO-L432KC CARRIER REV B2-J":
            drawing.SetText("AEGISMEM")

try:
    board.GetTitleBlock().SetTitle("AegisMem")
    board.GetTitleBlock().SetRevision("B2-J")
except Exception:
    pass

pcbnew.ZONE_FILLER(board).Fill(board.Zones())
pcbnew.SaveBoard(str(PCB), board)
distance = ((u1_vdd.GetPosition().x - c1_vdd.GetPosition().x) ** 2 + (u1_vdd.GetPosition().y - c1_vdd.GetPosition().y) ** 2) ** 0.5 / 1e6
print(f"Rev B2-J ready; C1.1 to U1.5 = {distance:.3f} mm; footprints={len(list(board.GetFootprints()))}")
