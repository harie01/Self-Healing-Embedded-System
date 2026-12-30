import re,uuid,csv
from pathlib import Path
import pcbnew
D=Path(r"D:\Development\AegisMem-Spice\hardware\kicad\aegismem-nucleo-carrier-rev-b2l")
SCH=D/"aegismem-nucleo-carrier-rev-b2l.kicad_sch"; PCB=D/"aegismem-nucleo-carrier-rev-b2l.kicad_pcb"
PROJECT="AegisMem NUCLEO-L432KC Carrier Rev B2-L"; u=lambda:str(uuid.uuid4())
def block_end(t,i):
 d=0;q=False;e=False
 for j in range(i,len(t)):
  c=t[j]
  if q:
   if e:e=False
   elif c=="\\":e=True
   elif c=='"':q=False
  elif c=='"':q=True
  elif c=='(':d+=1
  elif c==')':
   d-=1
   if d==0:return j+1
 raise ValueError("unbalanced S-expression")
s=SCH.read_text(encoding="utf-8").replace('(rev "B2-K")','(rev "B2-L")').replace('Carrier Rev B2-K','Carrier Rev B2-L')
# Embedded TPD3E001 symbol exactly matches the project library symbol.
libdef=r'''(symbol "AegisMem:TPD3E001"
(property "Reference" "U" (at 0 5.08 0) (effects (font (size 1 1))))
(property "Value" "TPD3E001" (at 0 -5.08 0) (effects (font (size 1 1))))
(property "Footprint" "Package_SON:Texas_USON-6_1x1.45mm_P0.5mm_SMD" (at 0 0 0) (effects (font (size 1 1)) (hide yes)))
(property "Datasheet" "https://www.ti.com/lit/ds/symlink/tpd3e001.pdf" (at 0 0 0) (effects (font (size 1 1)) (hide yes)))
(property "Description" "3-channel low-capacitance ESD protection array, 0.9-5.5V VCC" (at 0 0 0) (effects (font (size 1 1)) (hide yes)))
(property "ki_fp_filters" "USON*1x1.45mm*P0.5mm*" (at 0 0 0) (effects (font (size 1 1)) (hide yes)))
(pin_names (offset 0.5)) (exclude_from_sim no) (in_bom yes) (on_board yes)
(symbol "TPD3E001_0_1" (rectangle (start -5.08 3.81) (end 5.08 -3.81) (stroke (width 0.254) (type default)) (fill (type background))))
(symbol "TPD3E001_1_1"
(pin passive line (at -7.62 2.54 0) (length 2.54) (name "IO1" (effects (font (size 1 1)))) (number "1" (effects (font (size 1 1)))))
(pin passive line (at -7.62 0 0) (length 2.54) (name "IO2" (effects (font (size 1 1)))) (number "2" (effects (font (size 1 1)))))
(pin power_in line (at -7.62 -2.54 0) (length 2.54) (name "GND" (effects (font (size 1 1)))) (number "3" (effects (font (size 1 1)))))
(pin passive line (at 7.62 -2.54 180) (length 2.54) (name "IO3" (effects (font (size 1 1)))) (number "4" (effects (font (size 1 1)))))
(pin passive line (at 7.62 0 180) (length 2.54) (name "NC" (effects (font (size 1 1)))) (number "5" (effects (font (size 1 1)))))
(pin power_in line (at 7.62 2.54 180) (length 2.54) (name "VCC" (effects (font (size 1 1)))) (number "6" (effects (font (size 1 1)))))
)
(embedded_fonts no))'''
li=s.index("(lib_symbols"); le=block_end(s,li); s=s[:le-1]+"\n"+libdef+"\n"+s[le-1:]
items=[]
def comp(ref,val,lib,fp,x,y,pins,px,py,dnp=False,bom=True):
 ps="\n".join(f'(pin "{p}" (uuid "{u()}"))' for p in pins)
 items.append(f'''(symbol (lib_id "{lib}") (at {x} {y} 0) (unit 1) (exclude_from_sim no) (in_bom {"yes" if bom else "no"}) (on_board yes) (dnp {"yes" if dnp else "no"}) (fields_autoplaced no) (uuid "{u()}")
(property "Reference" "{ref}" (at {px} {py} 0) (effects (font (size 1 1)) (justify left)))
(property "Value" "{val}" (at {px} {py+3} 0) (effects (font (size 1 1)) (justify left)))
(property "Footprint" "{fp}" (at {x} {y} 0) (effects (font (size 1 1)) (justify left) (hide yes)))
(property "Datasheet" "" (at {x} {y} 0) (effects (font (size 1 1)) (justify left) (hide yes)))
{ps}
(instances (project "{PROJECT}" (path "/247f00df-a71b-4949-8fdd-d099d5f61269" (reference "{ref}") (unit 1)))))''')
def wire(x1,y1,x2,y2):
 items.append(f'(wire (pts (xy {x1} {y1}) (xy {x2} {y2})) (stroke (width 0) (type default)) (uuid "{u()}"))')
def label(name,x,y):
 items.append(f'(global_label "{name}" (shape input) (at {x} {y} 0) (effects (font (size 1 1)) (justify left bottom)) (uuid "{u()}"))')
def resistor(ref,value,x,y,pin1net,pin2net,dnp=False,prop_x=None):
 comp(ref,value,"Device:R","Resistor_SMD:R_0603_1608Metric",x,y,["1","2"],prop_x or x+8,y-5,dnp)
 wire(x,y-3.81,x,y-8.89); label(pin1net,x,y-8.89)
 wire(x,y+3.81,x,y+8.89); label(pin2net,x,y+8.89)
def capacitor(ref,value,fp,x,y,prop_x=None):
 comp(ref,value,"Device:C",fp,x,y,["1","2"],prop_x or x+8,y-5)
 wire(x,y-3.81,x,y-8.89); label("+3V3",x,y-8.89)
 wire(x,y+3.81,x,y+8.89); label("GND",x,y+8.89)
# P3-3: local bulk reservoir, MISO idle bias, and five individual SPI probe pads.
capacitor("C4","4.7uF","Capacitor_SMD:C_0805_2012Metric",330.2,180.34)
resistor("R17","47k",269.24,170.18,"+3V3","SPI_MISO")
for ref,y,a,b in [("R12",200.66,"PB6_EXT","PB6_SPARE"),("R13",220.98,"PB7_EXT","PB7_SPARE"),("R14",241.30,"CS_AUX_EXT","CS_AUX_N")]:
 resistor(ref,"47R",269.24,y,a,b)
# Optional I2C pull-ups are fitted DNP to avoid imposing a bus topology on general GPIO.
resistor("R15","4.7k DNP",299.72,261.62,"+3V3","PB6_SPARE",True)
resistor("R16","4.7k DNP",299.72,281.94,"+3V3","PB7_SPARE",True)
# TI TPD3E001 DRY pinout: 1=PB6, 2=PB7, 3=GND, 4=CS_AUX, 5=NC, 6=VCC.
ux,uy=330.2,220.98
comp("U4","TPD3E001DRYR","AegisMem:TPD3E001","Package_SON:Texas_USON-6_1x1.45mm_P0.5mm_SMD",ux,uy,["1","2","3","4","5","6"],340,215)
for x,y,n,dx in [
 (322.58,218.44,"PB6_EXT",-5.08),(322.58,220.98,"PB7_EXT",-5.08),
 (322.58,223.52,"GND",-5.08),(337.82,223.52,"CS_AUX_EXT",5.08),
 (337.82,218.44,"+3V3",5.08)]:
 wire(x,y,x+dx,y); label(n,x+dx,y)
items.append(f'(no_connect (at 337.82 220.98) (uuid "{u()}"))')
# Local 100nF bypass on the ESD device VCC pin.
comp("C5","100nF","Device:C","Capacitor_SMD:C_0603_1608Metric",355.6,220.98,["1","2"],362,215)
wire(355.6,217.17,355.6,212.09); label("+3V3",355.6,212.09)
wire(355.6,224.79,355.6,229.87); label("GND",355.6,229.87)
# SPI test pads, each with a short lead to a labelled net.
for ref,y,n in [("TP5",69.85,"SPI_SCK"),("TP6",90.17,"SPI_MISO"),("TP7",110.49,"SPI_MOSI"),("TP8",130.81,"NOR_CS_N"),("TP9",151.13,"FRAM_CS_N")]:
 comp(ref,n,"Connector:TestPoint","TestPoint:TestPoint_Pad_D1.5mm",389.89,y,["1"],398,y-2,bom=False)
 wire(389.89,y,389.89,y+5.08); label(n,389.89,y+5.08)
s=s.rstrip(); assert s.endswith(")"); s=s[:-1]+"\n"+"\n".join(items)+"\n)\n"; SCH.write_text(s,encoding="utf-8",newline="\n")
# Add the same symbol to the project library (only once).
lp=D/"AegisMem.kicad_sym"; sl=lp.read_text(encoding="utf-8").rstrip()
if '(symbol "TPD3E001"' not in sl:
 ext=libdef.replace('"AegisMem:TPD3E001"','"TPD3E001"',1)
 sl=sl[:-1]+"\n"+ext+"\n)\n"; lp.write_text(sl,encoding="utf-8",newline="\n")
# PCB footprints and electrical pad mapping. Routing is intentionally a separate, validated step.
b=pcbnew.LoadBoard(str(PCB)); fps={str(f.GetReference()):f for f in b.GetFootprints()}
def net(name):
 n=b.FindNet(name)
 if n is None:n=pcbnew.NETINFO_ITEM(b,name);b.Add(n)
 return n
def setpad(ref,pn,nm):
 p=next(p for p in fps[ref].Pads() if str(p.GetNumber())==str(pn));p.SetNet(net(nm));return p
def addfp(ref,val,fpname,x,y):
 lib,item=fpname.split(":")
 f=pcbnew.FootprintLoad(str(Path(r"C:\Program Files\KiCad\10.0\share\kicad\footprints")/(lib+".pretty")),item)
 if f is None:raise RuntimeError("Footprint not found: "+fpname)
 f.SetReference(ref);f.SetValue(val);f.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(x),pcbnew.FromMM(y)))
 f.SetPath(pcbnew.KIID_PATH("/247f00df-a71b-4949-8fdd-d099d5f61269"));b.Add(f);fps[ref]=f
for pn,nm in [(3,"PB6_EXT"),(4,"PB7_EXT"),(5,"CS_AUX_EXT")]:setpad("J7",pn,nm)
for ref,val,fp,x,y in [
 ("C4","4.7uF","Capacitor_SMD:C_0805_2012Metric",17,28.5),
 ("R17","47k","Resistor_SMD:R_0603_1608Metric",7,29.5),
 ("R12","47R","Resistor_SMD:R_0603_1608Metric",45,17.08),
 ("R13","47R","Resistor_SMD:R_0603_1608Metric",45,19.62),
 ("R14","47R","Resistor_SMD:R_0603_1608Metric",55,24.5),
 ("R15","4.7k DNP","Resistor_SMD:R_0603_1608Metric",39,14),
 ("R16","4.7k DNP","Resistor_SMD:R_0603_1608Metric",39,16.5),
 ("U4","TPD3E001DRYR","Package_SON:Texas_USON-6_1x1.45mm_P0.5mm_SMD",52,18.4),
 ("C5","100nF","Capacitor_SMD:C_0603_1608Metric",53.2,21),
 ("TP5","SPI_SCK","TestPoint:TestPoint_Pad_D1.5mm",8,46),
 ("TP6","SPI_MISO","TestPoint:TestPoint_Pad_D1.5mm",12,46),
 ("TP7","SPI_MOSI","TestPoint:TestPoint_Pad_D1.5mm",16,46),
 ("TP8","NOR_CS_N","TestPoint:TestPoint_Pad_D1.5mm",20,46),
 ("TP9","FRAM_CS_N","TestPoint:TestPoint_Pad_D1.5mm",24,46)]:addfp(ref,val,fp,x,y)
assign={"C4":["+3V3","GND"],"R17":["+3V3","SPI_MISO"],"R12":["PB6_EXT","PB6_SPARE"],
"R13":["PB7_EXT","PB7_SPARE"],"R14":["CS_AUX_EXT","CS_AUX_N"],"R15":["+3V3","PB6_SPARE"],
"R16":["+3V3","PB7_SPARE"],"C5":["+3V3","GND"],"TP5":["SPI_SCK"],"TP6":["SPI_MISO"],
"TP7":["SPI_MOSI"],"TP8":["NOR_CS_N"],"TP9":["FRAM_CS_N"]}
for ref,ns in assign.items():
 for i,nm in enumerate(ns,1):setpad(ref,i,nm)
for pn,nm in [(1,"PB6_EXT"),(2,"PB7_EXT"),(3,"GND"),(4,"CS_AUX_EXT"),(6,"+3V3")]:setpad("U4",pn,nm)
pcbnew.SaveBoard(str(PCB),b)
print("B2-L schematic and footprints created; PCB routing and validation remain open.")
