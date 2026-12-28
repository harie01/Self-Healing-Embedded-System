"""AegisMem Rev A four-layer routing.

Freerouting is restricted to F.Cu and B.Cu. In1.Cu is a dedicated GND plane
and In2.Cu a dedicated +3V3 plane, both added after signal routing.
"""
import subprocess
from pathlib import Path
import pcbnew

PROJ = Path(__file__).resolve().parent
PCB = PROJ / "aegismem-rev-a.kicad_pcb"
WORK = PROJ.parent.parent.parent.parent / "routing"
WORK.mkdir(exist_ok=True)
FREEROUTING_JAR = Path(r"D:\Development\AegisMem-KiCad\tools\freerouting.jar")
BOARD_OUTLINE = [(8,8),(88,8),(88,68),(8,68)]

board = pcbnew.LoadBoard(str(PCB))
board.GetDesignSettings().SetCopperLayerCount(4)
board.GetDesignSettings().m_TrackMinWidth = pcbnew.FromMM(0.12)
u1 = next(f for f in board.GetFootprints() if f.GetReference() == "U1")
ep = next(p for p in u1.Pads() if p.GetNumber() == "33")
cx, cy = ep.GetPosition().x, ep.GetPosition().y
gnd = board.FindNet("/GND")
v3 = board.FindNet("/+3V3")
assert gnd is not None and v3 is not None

for dx in (-1.2, 0.0, 1.2):
    for dy in (-1.2, 0.0, 1.2):
        v = pcbnew.PCB_VIA(board)
        v.SetPosition(pcbnew.VECTOR2I(cx + pcbnew.FromMM(dx), cy + pcbnew.FromMM(dy)))
        v.SetWidth(pcbnew.FromMM(0.6))
        v.SetDrill(pcbnew.FromMM(0.3))
        v.SetNet(gnd)
        board.Add(v)

enabled = board.GetEnabledLayers()
enabled.RemoveLayer(pcbnew.In1_Cu)
enabled.RemoveLayer(pcbnew.In2_Cu)
board.GetDesignSettings().SetEnabledLayers(enabled)

dsn = WORK / "aegismem-rev-a.dsn"
ses = WORK / "aegismem-rev-a.ses"
if not pcbnew.ExportSpecctraDSN(board, str(dsn)):
    raise SystemExit("DSN export failed")

cmd = ["java", "-jar", str(FREEROUTING_JAR), "-de", str(dsn), "-do", str(ses),
       "-mp", "80", "--gui.enabled=false"]
result = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
print("FREEROUTING_RC", result.returncode)
print((result.stdout + result.stderr)[-1800:])
if not ses.exists():
    raise SystemExit("Freerouting produced no SES file")
if not pcbnew.ImportSpecctraSES(board, str(ses)):
    raise SystemExit("SES import failed")

enabled = board.GetEnabledLayers()
enabled.AddLayer(pcbnew.In1_Cu)
enabled.AddLayer(pcbnew.In2_Cu)
board.GetDesignSettings().SetEnabledLayers(enabled)

# No isolated edge vias: the dedicated In1.Cu plane is continuous.
for item in list(board.GetTracks()):
    if item.Type()!=pcbnew.PCB_VIA_T and item.GetWidth()<pcbnew.FromMM(0.12):
        item.SetWidth(pcbnew.FromMM(0.12))

def add_plane(layer, net, name):
    zone = pcbnew.ZONE(board)
    zone.SetLayer(layer)
    zone.SetNet(net)
    zone.SetMinThickness(pcbnew.FromMM(0.2))
    zone.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    zone.SetThermalReliefGap(pcbnew.FromMM(0.25))
    zone.SetThermalReliefSpokeWidth(pcbnew.FromMM(0.25))
    outline = zone.Outline()
    outline.NewOutline()
    for x, y in BOARD_OUTLINE:
        outline.Append(pcbnew.FromMM(x), pcbnew.FromMM(y))
    board.Add(zone)
    print("PLANE_ADDED", name, pcbnew.LayerName(layer))

add_plane(pcbnew.In1_Cu, gnd, "GND")
add_plane(pcbnew.In2_Cu, v3, "+3V3")
filler = pcbnew.ZONE_FILLER(board)
filler.Fill(board.Zones())
pcbnew.SaveBoard(str(PCB), board)

print("ROUTED_TRACKS", len(list(board.GetTracks())))
print("VIAS", sum(1 for t in board.GetTracks() if t.Type() == pcbnew.PCB_VIA_T))
for z in board.Zones():
    polys = z.GetFilledPolysList(z.GetLayer())
    print("ZONE_RESULT", z.GetNetname(), pcbnew.LayerName(z.GetLayer()),
          "filled_polygons", polys.OutlineCount())
print("SAVED", PCB)
