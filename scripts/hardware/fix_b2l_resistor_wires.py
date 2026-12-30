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
# Replace direct-at-pin labels on the six affected resistor pins with short wires and labels at the wire ends.
pins=[
 (269.24,204.47,"PB6_EXT",-1),(269.24,212.09,"PB6_SPARE",1),
 (269.24,217.17,"PB7_EXT",-1),(269.24,224.79,"PB7_SPARE",1),
 (269.24,229.87,"CS_AUX_EXT",-1),(269.24,237.49,"CS_AUX_N",1),
 (269.24,264.16,"+3V3",-1),(269.24,271.78,"SPI_MISO",1)]
coords={(round(x,2),round(y,2)) for x,y,n,d in pins}
remove=[]
for m in re.finditer(r'\(global_label(?=\s|\))',s):
 i=m.start(); j=end(s,i); b=s[i:j]; a=re.search(r'\(at\s+([-\d.]+)\s+([-\d.]+)',b)
 if a and (round(float(a.group(1)),2),round(float(a.group(2)),2)) in coords:remove.append((i,j))
for i,j in sorted(remove,reverse=True):s=s[:i]+s[j:]
def label(n,x,y):return f'(global_label "{n}" (shape input) (at {x} {y} 0) (effects (font (size 1 1)) (justify left bottom)) (uuid "{u()}"))'
w=[]; labs=[]
for x,y,n,d in pins:
 yy=round(y+2.54*d,2)
 w.append(f'(wire (pts (xy {x} {y}) (xy {x} {yy})) (stroke (width 0) (type default)) (uuid "{u()}"))')
 labs.append(label(n,x,yy))
s=s.rstrip(); assert s.endswith(")"); s=s[:-1]+"\n"+"\n".join(w+labs)+"\n)\n"
p.write_text(s,encoding="utf-8",newline="\n")
print("Added explicit wire stubs from all new resistor pins to their net labels.")
