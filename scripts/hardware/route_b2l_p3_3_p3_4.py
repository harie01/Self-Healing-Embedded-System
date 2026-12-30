import math
from pathlib import Path
import pcbnew
P=Path(r"D:\Development\AegisMem-Spice\hardware\kicad\aegismem-nucleo-carrier-rev-b2l\aegismem-nucleo-carrier-rev-b2l.kicad_pcb")
b=pcbnew.LoadBoard(str(P))
def V(x,y):return pcbnew.VECTOR2I(pcbnew.FromMM(x),pcbnew.FromMM(y))
def net(n):
 x=b.FindNet(n)
 if x is None:x=pcbnew.NETINFO_ITEM(b,n);b.Add(x)
 return x
def pads():
 return {str(f.GetReference()):f for f in b.GetFootprints()}
fps=pads()
def setpos(ref,x,y,angle=None):
 f=fps[ref];f.SetPosition(V(x,y))
 if angle is not None:f.SetOrientationDegrees(angle)
def pad(ref,pn):
 return next(p for p in fps[ref].Pads() if str(p.GetNumber())==str(pn))
def xy(item):
 p=item if isinstance(item,pcbnew.VECTOR2I) else item.GetPosition();return (pcbnew.ToMM(p.x),pcbnew.ToMM(p.y))
def seg(n,a,z,layer=pcbnew.F_Cu,w=0.2):
 t=pcbnew.PCB_TRACK(b);t.SetStart(V(*a));t.SetEnd(V(*z));t.SetWidth(pcbnew.FromMM(w));t.SetLayer(layer);t.SetNet(net(n));b.Add(t);return t
def via(n,x,y,w=0.6,d=0.3):
 v=pcbnew.PCB_VIA(b);v.SetPosition(V(x,y));v.SetWidth(pcbnew.FromMM(w));v.SetDrill(pcbnew.FromMM(d));v.SetLayerPair(pcbnew.F_Cu,pcbnew.B_Cu);v.SetNet(net(n));b.Add(v);return v
def close(a,b,tol=0.03):return abs(a[0]-b[0])<tol and abs(a[1]-b[1])<tol
# Remove only the old connector-side stubs; retain the established MCU-side runs.
remove=[]
for t in list(b.GetTracks()):
 if isinstance(t,pcbnew.PCB_VIA):continue
 n=t.GetNetname();a=xy(t.GetStart());z=xy(t.GetEnd())
 if n=="PB6_SPARE" and ((close(a,(55,17.08)) and close(z,(38.36,17.08))) or (close(z,(55,17.08)) and close(a,(38.36,17.08)))):remove.append(t)
 if n=="PB7_SPARE" and ((close(a,(55,19.62)) and close(z,(38.36,19.62))) or (close(z,(55,19.62)) and close(a,(38.36,19.62)))):remove.append(t)
 if n=="CS_AUX_N" and ((close(a,(55,22.16)) and close(z,(53.6,22.16))) or (close(z,(55,22.16)) and close(a,(53.6,22.16)))):remove.append(t)
for t in remove:b.Remove(t)
# Place optional pull-ups away from the MCU-side signal escape and test pads on existing SPI/CS routes.
setpos("R15",36.0,14.0);setpos("R16",36.0,16.5)
setpos("C5",49.5,21.0)
setpos("TP5",34.0,23.5735)
setpos("TP6",26.0,28.4903)
setpos("TP7",20.0,28.4318)
setpos("TP8",22.0,42.7775)
setpos("TP9",36.0162,38.8088)
# PB6/PB7 external side: J7 -> series resistor -> MCU; ESD channels shunt on connector side.
seg("PB6_EXT",(55,17.08),(44.175,17.08))
seg("PB6_EXT",(52.0,17.08),(51.725,17.9))
seg("PB6_SPARE",(45.825,17.08),(38.36,17.08))
seg("PB6_SPARE",(36.825,14.0),(38.36,17.08))
seg("PB7_EXT",(55,19.62),(44.175,19.62))
seg("PB7_EXT",(52.0,19.62),(51.7,18.4))
seg("PB7_SPARE",(45.825,19.62),(38.36,19.62))
seg("PB7_SPARE",(36.825,16.5),(38.36,19.62))
# Optional I2C pull-up supply rail from the protected 3V3 header pin.
seg("+3V3",(55,12),(35.175,12),pcbnew.F_Cu,0.25)
seg("+3V3",(35.175,12),(35.175,14),pcbnew.F_Cu,0.25)
seg("+3V3",(35.175,14),(35.175,16.5),pcbnew.F_Cu,0.25)
# Auxiliary CS: ESD branch on connector side, series element on MCU side.
seg("CS_AUX_EXT",(55,22.16),(54.175,24.5))
seg("CS_AUX_EXT",(54.0,22.16),(52.3,18.9))
via("CS_AUX_N",53.6,22.16)
seg("CS_AUX_N",(55.825,24.5),(53.6,22.16))
# ESD-array supply and local bypass. The GND vias drop directly into the existing B.Cu ground plane.
via("+3V3",52.9,17.9)
seg("+3V3",(52.3,17.9),(52.9,17.9),pcbnew.F_Cu,0.25)
via("+3V3",48.0,21.0)
seg("+3V3",(48.725,21.0),(48.0,21.0),pcbnew.F_Cu,0.25)
seg("+3V3",(48.0,21.0),(52.9,17.9),pcbnew.B_Cu,0.25)
seg("+3V3",(52.9,17.9),(56.16,17.9),pcbnew.B_Cu,0.25)
via("GND",51.0,19.6)
seg("GND",(51.7,18.9),(51.0,19.6),pcbnew.F_Cu,0.25)
via("GND",50.9,21.6)
seg("GND",(50.275,21.0),(50.9,21.6),pcbnew.F_Cu,0.25)
# Bulk capacitance and MISO idle bias connect to the existing memory-side power and SPI nets.
seg("+3V3",(16.05,28.5),(15.5,32.98),pcbnew.F_Cu,0.25)
via("GND",18.8,28.5)
seg("GND",(17.95,28.5),(18.8,28.5),pcbnew.F_Cu,0.25)
seg("+3V3",(6.175,29.5),(16.05,28.5),pcbnew.F_Cu,0.2)
via("SPI_MISO",8.5,29.5)
seg("SPI_MISO",(7.825,29.5),(8.5,29.5),pcbnew.F_Cu,0.2)
seg("SPI_MISO",(8.5,29.5),(19.5319,29.5),pcbnew.B_Cu,0.2)
seg("SPI_MISO",(19.5319,29.5),(19.5319,33.7696),pcbnew.B_Cu,0.2)
# SPI test pads on top side: TP5/8/9 sit directly on existing F.Cu tracks.
# TP6/TP7 use a nearby via to reach their existing B.Cu bus traces.
via("SPI_MISO",24.4897,28.4903)
seg("SPI_MISO",(24.4897,28.4903),(26.0,28.4903),pcbnew.F_Cu,0.2)
via("SPI_MOSI",22.0082,28.4318)
seg("SPI_MOSI",(22.0082,28.4318),(20.0,28.4318),pcbnew.F_Cu,0.2)
# Fill the ground plane after adding the local return vias.
filler=pcbnew.ZONE_FILLER(b);filler.Fill(b.Zones())
pcbnew.SaveBoard(str(P),b)
print("Routed B2-L P3-3/P3-4 signal, bias, bypass, testpoint and ground-return connections.")
print("Removed obsolete J7 direct routes:",len(remove))
print("Footprints:",len(list(b.GetFootprints())),"tracks:",len(list(b.GetTracks())))
