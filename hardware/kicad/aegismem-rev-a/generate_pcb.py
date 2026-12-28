import pcbnew
import xml.etree.ElementTree as ET
from pathlib import Path

OUT = Path(r"D:\Development\AegisMem-KiCad\Self-Healing-Embedded-System\hardware\kicad\aegismem-rev-a")
LIBROOT = Path(r"C:\Program Files\KiCad\10.0\share\kicad\footprints")
MOUNT = [(11,11),(85,11),(85,65),(11,65)]
placements = {
    "U1":(43,32), "U2":(23,19), "U3":(23,42), "U4":(57,19),
    "J1":(75,29), "J2":(75,44), "J3":(12,49), "J4":(37,19), "J5":(37,44),
    "R1":(31,15), "R2":(31,17.5), "R8":(31,20),
    "R3":(31,39), "R4":(31,41.5), "R9":(31,44),
    "R5":(51,29), "R6":(62,23), "R10":(47,41),
    "R11":(50,49), "R12":(58,49), "R13":(66,49), "R14":(18,55),
    "C1":(48,35), "C2":(25,14), "C3":(25,36.5), "C4":(63,14),
    "C5":(23,55), "C6":(38,29), "C7":(38,32), "C8":(38,35), "C9":(52,33),
    "D1":(50,53), "D2":(58,53), "D3":(66,53), "SW1":(79,53),
    "TP1":(20,61), "TP2":(27,61), "TP3":(34,61), "TP4":(41,61),
    "TP5":(48,61), "TP6":(55,61), "TP7":(62,61), "TP8":(69,61), "TP9":(76,61)
}
orientations = {"J1":90, "J2":90}
board = pcbnew.BOARD()
board.GetDesignSettings().SetCopperLayerCount(4)
board.GetDesignSettings().SetBoardThickness(pcbnew.FromMM(1.6))
root = ET.parse(str(OUT / "aegismem-rev-a.xml")).getroot()
comps = {}
for comp in root.findall("./components/comp"):
    ref = comp.get("ref")
    value = comp.findtext("value", "")
    footprint = comp.findtext("footprint", "")
    if not footprint:
        continue
    if ref not in placements:
        raise RuntimeError("No placement coordinate for " + ref)
    lib, name = footprint.split(":", 1)
    fp = pcbnew.FootprintLoad(str(LIBROOT / (lib + ".pretty")), name)
    if fp is None:
        raise RuntimeError("Footprint not found: " + footprint)
    fp.SetReference(ref)
    fp.SetValue(value)
    x, y = placements[ref]
    fp.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y)))
    if ref in orientations:
        fp.SetOrientationDegrees(orientations[ref])
    if ref in ("J1","J2"):
        ry = y + 3.4
    elif ref.startswith("TP"):
        fp.Reference().SetVisible(False)
        ry = y - 1.0
    elif ref.startswith("U"):
        ry = y - 3.6
    elif ref.startswith("J"):
        ry = y - 3.0
    else:
        ry = y - 1.25
    fp.Reference().SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(ry)))
    fp.Reference().SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(0.8), pcbnew.FromMM(0.8)))
    fp.Reference().SetTextThickness(pcbnew.FromMM(0.12))
    if ref in ("SW1","R14","J3"):
        fp.Reference().SetVisible(False)
    fp.Value().SetVisible(False)
    board.Add(fp)
    comps[ref] = fp

nets = {}
for net in root.findall("./nets/net"):
    name = net.get("name")
    ni = pcbnew.NETINFO_ITEM(board, name)
    ni.SetNetCode(int(net.get("code", "0")))
    board.Add(ni)
    nets[name] = ni
    for node in net.findall("./node"):
        ref, pin = node.get("ref"), node.get("pin")
        if ref not in comps:
            continue
        pad = next((p for p in comps[ref].Pads() if p.GetNumber() == pin), None)
        if pad is None:
            raise RuntimeError(f"Net {name}: pad {ref}.{pin} not found")
        pad.SetNet(ni)

for n, (mx, my) in enumerate(MOUNT, 1):
    fp = pcbnew.FootprintLoad(str(LIBROOT / "MountingHole.pretty"), "MountingHole_2.7mm_M2.5")
    fp.SetReference("H%d" % n)
    fp.SetValue("M2.5")
    fp.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(mx), pcbnew.FromMM(my)))
    hole_pos = {1:(13,14), 2:(80,14), 3:(80,62), 4:(13,62)}[n]
    fp.Reference().SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(hole_pos[0]), pcbnew.FromMM(hole_pos[1])))
    fp.Reference().SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(0.8), pcbnew.FromMM(0.8)))
    fp.Value().SetVisible(False)
    board.Add(fp)

corners = [(8,8),(88,8),(88,68),(8,68),(8,8)]
for a, b in zip(corners, corners[1:]):
    edge = pcbnew.PCB_SHAPE(board)
    edge.SetShape(pcbnew.SHAPE_T_SEGMENT)
    edge.SetStart(pcbnew.VECTOR2I(pcbnew.FromMM(a[0]), pcbnew.FromMM(a[1])))
    edge.SetEnd(pcbnew.VECTOR2I(pcbnew.FromMM(b[0]), pcbnew.FromMM(b[1])))
    edge.SetLayer(pcbnew.Edge_Cuts)
    edge.SetWidth(pcbnew.FromMM(0.05))
    board.Add(edge)

def txt(s, x, y, size=0.8, layer=pcbnew.F_SilkS):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y)))
    t.SetLayer(layer)
    size = max(0.8, size)
    t.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(size), pcbnew.FromMM(size)))
    t.SetTextThickness(pcbnew.FromMM(0.12))
    board.Add(t)

txt("AEGISMEM REV A", 43, 10.5, 1.2)
txt("NOR", 10, 19, 0.8)
txt("FRAM", 10, 42, 0.8)
txt("3V3 IN", 14, 56, 0.8)
txt("1=3V3 2=GND", 14, 46, 0.8)
txt("SWD", 75, 25, 0.8)
txt("UART", 75, 40, 0.8)
txt("NOR LINK", 38, 15, 0.8)
txt("FRAM LINK", 42, 48, 0.8)
txt("I-MEAS", 20, 52.5, 0.8)
txt("PWR", 48, 57, 0.8)
txt("FAULT", 55, 57, 0.8)
txt("RECOV", 63, 57, 0.8)
txt("RESET", 76, 49, 0.8)
tp_labels = ["VIN","3V3","GND","NRST","SCK","MOSI","MISO","NOR","FRAM"]
for i, (x, label) in enumerate(zip([20,27,34,41,48,55,62,69,76], tp_labels), 1):
    txt("TP%d %s" % (i,label), x-1.2, 59, 0.8)

out = OUT / "aegismem-rev-a.kicad_pcb"
pcbnew.SaveBoard(str(out), board)
print("PCB", out)
print("FOOTPRINTS", len(comps), "NETS", len(nets))
print("PADS", sum(len(list(f.Pads())) for f in comps.values()))
print("COPPER_LAYERS", board.GetDesignSettings().GetCopperLayerCount())
