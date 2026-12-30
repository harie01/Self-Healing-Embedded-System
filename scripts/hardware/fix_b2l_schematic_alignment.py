import re,uuid
from pathlib import Path
D=Path(r"D:\Development\AegisMem-Spice\hardware\kicad\aegismem-nucleo-carrier-rev-b2l")
p=D/"aegismem-nucleo-carrier-rev-b2l.kicad_sch"; s=p.read_text(encoding="utf-8")
u=lambda:str(uuid.uuid4())
def end(t,i):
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
# Reposition only the top-level symbol instance's first (at ...), not its property fields.
centers={"R12":(269.24,208.28),"R13":(269.24,220.98),"R14":(269.24,233.68),
         "R15":(299.72,245.11),"R16":(299.72,255.27),"R17":(269.24,267.97),
         "U4":(330.2,220.98),"C5":(355.6,220.98)}
for m in list(re.finditer(r'\(symbol(?=\s|\))',s)):
 i=m.start(); j=end(s,i); b=s[i:j]
 r=re.search(r'\(property "Reference" "([^"]+)"',b)
 if r and r.group(1) in centers:
  x,y=centers[r.group(1)]
  b=re.sub(r'\(at\s+[-\d.]+\s+[-\d.]+\s+0\)',f'(at {x} {y} 0)',b,count=1)
  s=s[:i]+b+s[j:]
# Remove stale label/no-connect blocks by descending offsets so indices remain valid.
stale={(266.19,210),(273.81,210),(266.19,220),(273.81,220),(266.19,230),(273.81,230),
       (266.19,260),(273.81,260),(296.19,240),(303.81,240),(296.19,250),(303.81,250),
       (322.38,217.46),(322.38,220),(322.38,222.54),(337.62,222.54),(337.62,217.46),
       (355.6,216.19),(355.6,223.81),(337.62,220)}
remove=[]
for tag in ("global_label","no_connect"):
 for m in re.finditer(r'\('+tag+r'(?=\s|\))',s):
  i=m.start(); j=end(s,i); b=s[i:j]
  a=re.search(r'\(at\s+([-\d.]+)\s+([-\d.]+)',b)
  if a and (round(float(a.group(1)),2),round(float(a.group(2)),2)) in stale:remove.append((i,j))
for i,j in sorted(remove,reverse=True):s=s[:i]+s[j:]
def lab(n,x,y):
 return f'(global_label "{n}" (shape input) (at {x} {y} 0) (effects (font (size 1 1)) (justify left bottom)) (uuid "{u()}"))'
labels=[]
for y,a,b in [(208.28,"PB6_EXT","PB6_SPARE"),(220.98,"PB7_EXT","PB7_SPARE"),
              (233.68,"CS_AUX_EXT","CS_AUX_N"),(267.97,"+3V3","SPI_MISO")]:
 labels += [lab(a,269.24,y-3.81),lab(b,269.24,y+3.81)]
for y,n in [(245.11,"PB6_SPARE"),(255.27,"PB7_SPARE")]:
 labels += [lab("+3V3",299.72,y-3.81),lab(n,299.72,y+3.81)]
labels += [lab("PB6_EXT",322.58,218.44),lab("PB7_EXT",322.58,220.98),
           lab("GND",322.58,223.52),lab("CS_AUX_EXT",337.82,223.52),
           lab("+3V3",337.82,218.44),lab("+3V3",355.6,217.17),lab("GND",355.6,224.79)]
s=s.rstrip(); assert s.endswith(")")
s=s[:-1]+"\n"+"\n".join(labels)+f'\n(no_connect (at 337.82 220.98) (uuid "{u()}"))\n)\n'
p.write_text(s,encoding="utf-8",newline="\n")
# Register the physical TI part in the project symbol library.
lp=D/"AegisMem.kicad_sym"; lib=lp.read_text(encoding="utf-8").rstrip()
if '(symbol "TPD3E001"' not in lib:
 sym=r'''(symbol "TPD3E001"
(property "Reference" "U" (at 0 5.08 0) (effects (font (size 1 1))))
(property "Value" "TPD3E001" (at 0 -5.08 0) (effects (font (size 1 1))))
(property "Footprint" "Package_SON:Texas_USON-6_1x1.45mm_P0.5mm_SMD" (at 0 0 0) (effects (font (size 1 1)) (hide yes)))
(property "Datasheet" "https://www.ti.com/lit/ds/symlink/tpd3e001.pdf" (at 0 0 0) (effects (font (size 1 1)) (hide yes)))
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
 lib=lib[:-1]+"\n"+sym+"\n)\n"; lp.write_text(lib,encoding="utf-8",newline="\n")
print("Corrected resistor pin orientation/grid and synchronized the TPD3E001 project library.")
