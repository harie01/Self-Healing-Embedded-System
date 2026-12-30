import re
from pathlib import Path
p=Path(r"D:\Development\AegisMem-Spice\hardware\kicad\aegismem-nucleo-carrier-rev-b2l\aegismem-nucleo-carrier-rev-b2l.kicad_sch")
s=p.read_text(encoding="utf-8")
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
edits=[]
for m in re.finditer(r'\(global_label(?=\s|\))',s):
 i=m.start();j=end(s,i);b=s[i:j]
 if '(at 160.02 204.47 0)' in b:
  if '"PB6_SPARE"' not in b:raise SystemExit("Unexpected PB6 label")
  edits.append((i,j,b.replace('"PB6_SPARE"','"PB6_EXT"',1)))
if len(edits)!=1:raise SystemExit(f"Expected one J7 PB6 label, found {len(edits)}")
for i,j,b in sorted(edits,reverse=True):s=s[:i]+b+s[j:]
p.write_text(s,encoding="utf-8",newline="\n")
print("Corrected J7 PB6 external-side label.")
