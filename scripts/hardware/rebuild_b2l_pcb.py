import pcbnew
from pathlib import Path

ROOT = "247f00df-a71b-4949-8fdd-d099d5f61269"
BASE = Path(r"D:\Development\AegisMem-Spice\hardware\kicad\aegismem-nucleo-carrier-rev-b2k\aegismem-nucleo-carrier.kicad_pcb")
OUT = Path(r"D:\Development\AegisMem-Spice\hardware\kicad\aegismem-nucleo-carrier-rev-b2l\aegismem-nucleo-carrier-rev-b2l.kicad_pcb")
LIB = Path(r"C:\Program Files\KiCad\10.0\share\kicad\footprints")
b = pcbnew.LoadBoard(str(BASE))

def V(x, y): return pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y))
def mm(v): return pcbnew.ToMM(v)
def xy(item):
    q = item if isinstance(item, pcbnew.VECTOR2I) else item.GetPosition()
    return (mm(q.x), mm(q.y))
def net(name):
    n = b.FindNet(name)
    if n is None:
        n = pcbnew.NETINFO_ITEM(b, name); b.Add(n)
    return n
def fps(): return {str(f.GetReference()): f for f in b.GetFootprints()}
def addfp(ref, value, lib_id, x, y, angle=0):
    lib, name = lib_id.split(":")
    f = pcbnew.FootprintLoad(str(LIB / (lib + ".pretty")), name)
    if f is None: raise RuntimeError("Missing footprint " + lib_id)
    f.SetReference(ref); f.SetValue(value); f.SetPosition(V(x, y)); f.SetOrientationDegrees(angle)
    f.SetPath(pcbnew.KIID_PATH("/" + ROOT)); b.Add(f); return f
def pad(ref, number): return next(p for p in fps()[ref].Pads() if str(p.GetNumber()) == str(number))
def setnet(ref, number, name): pad(ref, number).SetNet(net(name))
def track(name, a, z, layer=pcbnew.F_Cu, width=0.20):
    t = pcbnew.PCB_TRACK(b); t.SetStart(V(*a)); t.SetEnd(V(*z)); t.SetWidth(pcbnew.FromMM(width)); t.SetLayer(layer); t.SetNet(net(name)); b.Add(t); return t
def via(name, x, y, diameter=0.50, drill=0.30):
    v = pcbnew.PCB_VIA(b); v.SetPosition(V(x, y)); v.SetWidth(pcbnew.FromMM(diameter)); v.SetDrill(pcbnew.FromMM(drill)); v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(net(name)); b.Add(v); return v

# Remove the three old direct connector-to-MCU traces. All other B2-K routing is retained.
old_routes = [("PB6_SPARE", (55.0,17.08), (38.36,17.08)),
              ("PB7_SPARE", (55.0,19.62), (38.36,19.62)),
              ("CS_AUX_N", (55.0,22.16), (53.6,22.16)),
              ("CS_AUX_N", (53.6,22.16), (40.94,9.5))]
removed = []
for t in list(b.GetTracks()):
    if isinstance(t, pcbnew.PCB_VIA): continue
    for n, a, z in old_routes:
        if t.GetNetname() != n: continue
        p0, p1 = xy(t.GetStart()), xy(t.GetEnd())
        if ((abs(p0[0]-a[0])<0.003 and abs(p0[1]-a[1])<0.003 and abs(p1[0]-z[0])<0.003 and abs(p1[1]-z[1])<0.003) or
            (abs(p1[0]-a[0])<0.003 and abs(p1[1]-a[1])<0.003 and abs(p0[0]-z[0])<0.003 and abs(p0[1]-z[1])<0.003)):
            removed.append(t)
if len(removed) != 4: raise RuntimeError(f"Expected exactly 3 old direct tracks, found {len(removed)}")
for t in removed: b.Remove(t)

# Connector-side nodes are now distinct from the MCU-side GPIO/CS nets.
for number, name in [(3,"PB6_EXT"),(4,"PB7_EXT"),(5,"CS_AUX_EXT")]:
    next(p for p in fps()["J7"].Pads() if str(p.GetNumber()) == str(number)).SetNet(net(name))

# Series resistors sit between J7 and the NUCLEO nets. DNP pull-ups are retained per schematic.
addfp("R12", "47R", "Resistor_SMD:R_0603_1608Metric", 44.5, 17.08, 180)
addfp("R13", "47R", "Resistor_SMD:R_0603_1608Metric", 44.5, 19.62, 180)
addfp("R14", "47R", "Resistor_SMD:R_0603_1608Metric", 44.5, 22.16, 180)
addfp("R15", "4.7k DNP", "Resistor_SMD:R_0603_1608Metric", 40.5, 17.08, 90)
addfp("R16", "4.7k DNP", "Resistor_SMD:R_0603_1608Metric", 40.5, 19.62, 90)
# MISO pull-up is placed outside the memory and jumper courtyards.
addfp("R17", "47k", "Resistor_SMD:R_0603_1608Metric", 51.5, 25.5, 180)
# Bulk reservoir sits beside the expansion connector's supply pair.
addfp("C4", "4.7uF", "Capacitor_SMD:C_0805_2012Metric", 59.0, 13.27, 270)
# ESD array is placed between the connector-side traces and the local bypass capacitor.
addfp("C5", "100nF", "Capacitor_SMD:C_0603_1608Metric", 48.0, 20.0, 180)
addfp("U4", "TPD3E001DRYR", "Package_SON:Texas_USON-6_1x1.45mm_P0.5mm_SMD", 50.0, 20.5, 90)
for p in fps()["U4"].Pads():
    p.SetLocalClearance(pcbnew.FromMM(0.10)); p.SetLocalSolderMaskMargin(pcbnew.FromMM(0.0))

# Five top-side probe pads are placed in the unused left-edge service strip.
tp = [("TP5","SPI_SCK",32.0,28.081), ("TP6","SPI_MISO",26.5,28.490),
      ("TP7","SPI_MOSI",16.0,37.670), ("TP8","NOR_CS_N",10.168,30.452),
      ("TP9","FRAM_CS_N",34.0,30.904)]
for ref, name, x, y in tp: addfp(ref, name, "TestPoint:TestPoint_Pad_D1.5mm", x, y)

# Schematic-authoritative pad net assignments.
for ref, names in {
    "R12":["PB6_EXT","PB6_SPARE"], "R13":["PB7_EXT","PB7_SPARE"],
    "R14":["CS_AUX_EXT","CS_AUX_N"], "R15":["+3V3","PB6_SPARE"],
    "R16":["+3V3","PB7_SPARE"], "R17":["+3V3","SPI_MISO"],
    "C4":["+3V3","GND"], "C5":["+3V3","GND"],
    "U4":["PB6_EXT","PB7_EXT","GND","CS_AUX_EXT","unconnected","+3V3"]
}.items():
    for i, name in enumerate(names, 1):
        if name != "unconnected": setnet(ref, i, name)
for ref, name, _, _ in tp: setnet(ref, 1, name)

# Connector-side copper: each J7 pin feeds its series resistor and ESD channel.
for ref, jpin, name in [("R12",3,"PB6_EXT"),("R13",4,"PB7_EXT"),("R14",5,"CS_AUX_EXT")]:
    j = next(p for p in fps()["J7"].Pads() if str(p.GetNumber()) == str(jpin))
    track(name, xy(j), xy(pad(ref,1)), pcbnew.F_Cu, 0.20)

# MCU-side resistor outputs reconnect to the original NUCLEO routes.
for ref, pull, name, join in [("R12","R15","PB6_SPARE",(38.36,17.08)),
                              ("R13","R16","PB7_SPARE",(38.36,19.62))]:
    track(name, xy(pad(ref,2)), join, pcbnew.F_Cu, 0.20)
    track(name, xy(pad(pull,2)), (40.5,17.08 if pull=="R15" else 19.62), pcbnew.F_Cu, 0.20)
# Rebuild CS_AUX_N from J1 pin 12 to R14 pad 2. The old diagonal crossed MCU_WDI;
# this dog-leg passes to the right of its endpoint and stops before the external CS line.
cs_via = (43.675,21.40)
track("CS_AUX_N", xy(pad("R14",2)), cs_via, pcbnew.F_Cu, 0.20)
via("CS_AUX_N", *cs_via)
j1cs = xy(next(p for p in fps()["J1"].Pads() if str(p.GetNumber()) == "12"))
for a,z in [(j1cs,(40.94,11.0)),((40.94,11.0),(46.0,11.0)),
            ((46.0,11.0),(46.0,22.16)),((46.0,22.16),cs_via)]:
    track("CS_AUX_N", a, z, pcbnew.B_Cu, 0.20)
# Optional pull-ups receive +3V3 from the existing rail, routed below the MCU_WDI endpoint.
p15, p16 = xy(pad("R15",1)), xy(pad("R16",1))
v15, v16 = (40.5,18.60), (40.5,21.10)
track("+3V3", p15, v15, pcbnew.F_Cu, 0.20)
track("+3V3", p16, v16, pcbnew.F_Cu, 0.20)
via("+3V3", *v15); via("+3V3", *v16)
track("+3V3", v15, v16, pcbnew.B_Cu, 0.20)
track("+3V3", v16, (40.5,26.0), pcbnew.B_Cu, 0.20)
track("+3V3", (40.5,26.0), (46.0,26.0), pcbnew.B_Cu, 0.20)
track("+3V3", (46.0,26.0), (50.071,28.791), pcbnew.B_Cu, 0.20)

# ESD shunt channels. Tap PB6 to the left of the CS_AUX_N diagonal; PB7 stays below it.
pb6a, pb6b = (47.0,17.08), (48.7,20.775)
via("PB6_EXT", *pb6a); via("PB6_EXT", *pb6b)
track("PB6_EXT", pb6a, pb6b, pcbnew.B_Cu, 0.15)
track("PB6_EXT", pb6b, xy(pad("U4",1)), pcbnew.F_Cu, 0.15)
pb7a, pb7b = (50.0,19.62), (50.0,21.30)
via("PB7_EXT", *pb7a); via("PB7_EXT", *pb7b)
track("PB7_EXT", pb7a, pb7b, pcbnew.B_Cu, 0.15)
track("PB7_EXT", pb7b, xy(pad("U4",2)), pcbnew.F_Cu, 0.15)
cs_branch = (53.5,22.16)
via("CS_AUX_EXT", *cs_branch)
track("CS_AUX_EXT", cs_branch, xy(pad("U4",4)), pcbnew.F_Cu, 0.15)

# Local 100nF bypass. VCC is a short front-side connection; both GND pads return
# through dedicated vias to the existing B.Cu ground plane.
track("+3V3", xy(pad("U4",6)), xy(pad("C5",1)), pcbnew.F_Cu, 0.20)
c5g = xy(pad("C5",2)); c5gv = (c5g[0],20.80)
track("GND", c5g, c5gv, pcbnew.F_Cu, 0.20); via("GND", *c5gv)
u4g = xy(pad("U4",3)); u4gvia = (52.5,20.80)
track("GND", u4g, u4gvia, pcbnew.F_Cu, 0.20); via("GND", *u4gvia)

# MISO idle bias: the 47k pulls up to the existing +3V3 trunk and taps the B.Cu MISO spine.
r17p1, r17p2 = xy(pad("R17",1)), xy(pad("R17",2))
r17vcc, r17miso = (53.5,25.5), (50.0,23.0)
track("+3V3", r17p1, r17vcc, pcbnew.F_Cu, 0.20); via("+3V3", *r17vcc)
track("+3V3", r17vcc, (50.071,28.791), pcbnew.B_Cu, 0.20)
track("SPI_MISO", r17p2, r17miso, pcbnew.F_Cu, 0.20); via("SPI_MISO", *r17miso)
track("SPI_MISO", r17miso, (24.4897,23.0), pcbnew.B_Cu, 0.20)
track("SPI_MISO", (24.4897,23.0), (24.4897,28.4903), pcbnew.B_Cu, 0.20)

# Bulk reservoir is directly across J7's 3V3/GND supply pair.
track("+3V3", xy(pad("C4",1)), xy(next(p for p in fps()["J7"].Pads() if str(p.GetNumber()) == "1")), pcbnew.F_Cu, 0.25)
track("GND", xy(pad("C4",2)), xy(next(p for p in fps()["J7"].Pads() if str(p.GetNumber()) == "2")), pcbnew.F_Cu, 0.25)

# SPI and chip-select probe pads. Pads are placed directly on existing signal copper
# or connected by short local stubs; no long probe routes pass under the NUCLEO headers.
track("SPI_SCK", xy(pad("TP5",1)), (30.4059,28.0812), pcbnew.F_Cu, 0.20)
track("SPI_MISO", xy(pad("TP6",1)), (24.4897,28.4903), pcbnew.F_Cu, 0.20)
# TP7, TP8 and TP9 are centred directly on existing F.Cu signal traces.

# Clean, legible reference placement; test-point references are documented in the test-point map.
for ref,x,y in [("R12",43.0,15.8),("R13",43.0,18.35),("R14",43.0,20.9),
                ("R15",40.5,16.0),("R16",40.5,20.8),("R17",51.5,24.5),
                ("C4",59.0,11.5),("C5",48.0,18.9),("U4",50.0,22.4)]:
    fps()[ref].Reference().SetPosition(V(x,y))
for ref,_,_,_ in tp:
    f=fps()[ref]; f.Reference().SetVisible(False); f.Value().SetVisible(False)
# Preserve the original board outline and refill the B.Cu ground plane after all copper edits.
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
OUT.parent.mkdir(parents=True, exist_ok=True)
pcbnew.SaveBoard(str(OUT), b)
print("B2-L rebuilt from B2-K with series isolation, connector-side ESD, DNP pull-ups, local bypass, bulk capacitance, MISO bias and five probe pads.")
for ref in ["R12","R13","R14","R15","R16","R17","C4","C5","U4","TP5","TP6","TP7","TP8","TP9"]:
    f=fps()[ref]
    print(ref, f.GetValue(), xy(f.GetPosition()), [(p.GetNumber(),p.GetNetname(),xy(p)) for p in f.Pads()])
