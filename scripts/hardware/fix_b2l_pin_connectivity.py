import re,uuid
from pathlib import Path
p=Path(r"D:\Development\AegisMem-Spice\hardware\kicad\aegismem-nucleo-carrier-rev-b2l\aegismem-nucleo-carrier-rev-b2l.kicad_sch")
s=p.read_text(encoding="utf-8"); u=lambda:str(uuid.uuid4())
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
# Reposition optional pull-up resistors to leave non-overlapping wiring space.
for ref,x,y in [("R15",299.72,243.84),("R16",299.72,256.54)]:
 for m in list(re.finditer(r'\(symbol(?=\s|\))',s)):
  i=m.start();j=end(s,i);b=s[i:j]
  if f'(property "Reference" "{ref}"' in b:
   b=re.sub(r'\(at\s+[-\d.]+\s+[-\d.]+\s+0\)',f'(at {x} {y} 0)',b,count=1)
   s=s[:i]+b+s[j:];break
# Pin endpoint -> outward wire endpoint -> label.
spec=[]
def v(x,y,n,dy): spec.append((x,y,n,x,y+dy))
def h(x,y,n,dx): spec.append((x,y,n,x+dx,y))
# Resistors: pin 1 above, pin 2 below. 1.27-mm stubs keep adjacent nets separate.
for y,a,b in [(208.28,"PB6_EXT","PB6_SPARE"),(220.98,"PB7_EXT","PB7_SPARE"),
              (233.68,"CS_AUX_EXT","CS_AUX_N"),(267.97,"+3V3","SPI_MISO")]:
 v(269.24,y-3.81,a,-1.27); v(269.24,y+3.81,b,1.27)
for y,n in [(243.84,"PB6_SPARE"),(256.54,"PB7_SPARE")]:
 v(299.72,y-3.81,"+3V3",-1.27); v(299.72,y+3.81,n,1.27)
# ESD pins: left-side pins 1/2/3, right-side pins 4/6. Pin 5 is NC.
h(322.58,218.44,"PB6_EXT",-1.27)
h(322.58,220.98,"PB7_EXT",-1.27)
h(322.58,223.52,"GND",-1.27)
h(337.82,223.52,"CS_AUX_EXT",1.27)
h(337.82,218.44,"+3V3",1.27)
# Local ESD bypass capacitor pins.
v(355.6,217.17,"+3V3",-1.27); v(355.6,224.79,"GND",1.27)
# Remove previous added wires and labels around the affected component pins.
pin_starts={(round(a,2),round(b,2)) for a,b,n,c,d in spec}
remove=[]
for tag in ("wire","global_label","no_connect"):
 for m in re.finditer(r'\('+tag+r'(?=\s|\))',s):
  i=m.start();j=end(s,i);b=s[i:j]
  if tag=="wire":
   a=re.search(r'\(pts\s+\(xy\s+([-\d.]+)\s+([-\d.]+)\)',b)
   if a and (round(float(a.group(1)),2),round(float(a.group(2)),2)) in pin_starts: remove.append((i,j))
  else:
   a=re.search(r'\(at\s+([-\d.]+)\s+([-\d.]+)',b)
   if a and (round(float(a.group(1)),2),round(float(a.group(2)),2)) in pin_starts: remove.append((i,j))
# Remove any labels at earlier direct/stub endpoints for these newly-added nets.
target_names={"PB6_EXT","PB7_EXT","PB6_SPARE","PB7_SPARE","CS_AUX_EXT","CS_AUX_N","SPI_MISO","+3V3","GND"}
for m in re.finditer(r'\(global_label(?=\s|\))',s):
 i=m.start();j=end(s,i);b=s[i:j]
 n=re.search(r'\(global_label\s+"([^"]+)"',b);a=re.search(r'\(at\s+([-\d.]+)\s+([-\d.]+)',b)
 if n and a and n.group(1) in target_names:
  x,y=round(float(a.group(1)),2),round(float(a.group(2)),2)
  if 260<=x<=360 and 195<=y<=280: remove.append((i,j))
# Also remove stale NC marker and add it back at the current pin 5 endpoint.
for m in re.finditer(r'\(no_connect(?=\s|\))',s):
 i=m.start();j=end(s,i);b=s[i:j];a=re.search(r'\(at\s+([-\d.]+)\s+([-\d.]+)',b)
 if a and abs(float(a.group(1))-337.82)<.1 and abs(float(a.group(2))-220.98)<.1: remove.append((i,j))
for i,j in sorted(set(remove),reverse=True):s=s[:i]+s[j:]
def wire(x,y,a,b):
 return f'(wire (pts (xy {x} {y}) (xy {a} {b})) (stroke (width 0) (type default)) (uuid "{u()}"))'
def lab(n,x,y):
 return f'(global_label "{n}" (shape input) (at {x} {y} 0) (effects (font (size 1 1)) (justify left bottom)) (uuid "{u()}"))'
items=[]
for x,y,n,a,b in spec:items += [wire(x,y,a,b),lab(n,a,b)]
items.append(f'(no_connect (at 337.82 220.98) (uuid "{u()}"))')
s=s.rstrip();assert s.endswith(")");s=s[:-1]+"\n"+"\n".join(items)+"\n)\n"
p.write_text(s,encoding="utf-8",newline="\n")
print("Routed schematic pins with isolated label stubs; adjusted optional pull-up placement.")
