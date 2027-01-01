#!/usr/bin/env python3
"""Build deterministic B2-M carrier and FRAM-mezzanine manufacturing packages."""
from __future__ import annotations
import argparse, csv, hashlib, json, shutil, subprocess, sys
from datetime import datetime, timezone
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
KICAD=Path(__file__).resolve().parent
BOARDS={
 "carrier":{
  "dir":KICAD/"aegismem-nucleo-carrier-rev-b2m",
  "pcb":"aegismem-nucleo-carrier.kicad_pcb",
  "sch":"aegismem-nucleo-carrier.kicad_sch",
  "step":"aegismem-nucleo-carrier-rev-b2m.step",
  "sources":["aegismem-nucleo-carrier.kicad_pcb","aegismem-nucleo-carrier.kicad_sch",
   "aegismem-nucleo-carrier.kicad_pro","AegisMem.kicad_sym","sym-lib-table",
   "bom.csv","pin-map.csv","README.md","MOUNTING_ORIENTATION.md","main-netlist.xml",
   "verify_carrier_pin_map.py","verify_release_manifest.py","verify_step_assembly.py",
   "aegismem-nucleo-carrier.dsn","aegismem-nucleo-carrier.ses"],
 },
 "mezzanine":{
  "dir":KICAD/"aegismem-b2m-redundancy-mezzanine",
  "pcb":"aegismem-b2m-redundancy-mezzanine.kicad_pcb",
  "sch":None,
  "step":"aegismem-b2m-redundancy-mezzanine.step",
  "sources":["aegismem-b2m-redundancy-mezzanine.kicad_pcb",
   "aegismem-b2m-redundancy-mezzanine.kicad_pro","bom.csv","pin-map.csv",
   "README.md","CONNECTIVITY.md","add_mezzanine_outrigger_mounts.py",
   "verify_mezzanine.py","verify_mezzanine_step.py",
   "verify_release_manifest.py","aegismem-b2m-redundancy-mezzanine.dsn",
   "aegismem-b2m-redundancy-mezzanine.ses"],
 },
}

TEXT_SUFFIXES = {".c", ".h", ".py", ".md", ".csv", ".json", ".txt", ".rpt",
    ".drl", ".gbr", ".gbl", ".gbs", ".gbp", ".gbo", ".gm1",
    ".gtl", ".gts", ".gtp", ".gto", ".gbrjob", ".svg", ".kicad_pcb",
    ".kicad_sch", ".kicad_pro", ".kicad_sym", ".dsn", ".ses",
    ".xml", ".net"}

def canonical_hash_bytes(path: Path, data: bytes) -> bytes:
    """Return platform-independent bytes for release sizes and SHA-256."""
    if path.name != "sym-lib-table" and path.suffix.lower() not in TEXT_SUFFIXES:
        return data
    lf=bytes((10,)); cr=bytes((13,)); crlf=cr+lf
    return data.replace(crlf,lf).replace(cr,lf).replace(lf,crlf)


def digest(p:Path)->str:
 return hashlib.sha256(canonical_hash_bytes(p,p.read_bytes())).hexdigest().upper()
def run(cli:Path,args:list[str],cwd:Path)->str:
 cmd=[str(cli),*args]
 print("+"," ".join(f'"{x}"' if " " in x else x for x in cmd),flush=True)
 r=subprocess.run(cmd,cwd=cwd,text=True,capture_output=True)
 if r.stdout: print(r.stdout.rstrip(),flush=True)
 if r.stderr: print(r.stderr.rstrip(),file=sys.stderr,flush=True)
 if r.returncode: raise RuntimeError(f"KiCad command failed ({r.returncode}): {cmd}")
 return r.stdout+r.stderr
def export_one(cli:Path,key:str)->None:
 cfg=BOARDS[key]; base:Path=cfg["dir"]; pcb=base/cfg["pcb"]; release=base/"release"
 if release.exists(): shutil.rmtree(release)
 for d in ("gerbers","drill","renders","renders/top","renders/bottom","source"): (release/d).mkdir(parents=True,exist_ok=True)
 drc_args=["pcb","drc","--severity-all","--exit-code-violations","--refill-zones","--save-board",
           "--output",str(release/"final-drc.rpt")]
 if cfg["sch"]: drc_args.append("--schematic-parity")
 drc_args.append(str(pcb))
 run(cli,drc_args,base)
 shutil.copy2(release/"final-drc.rpt",base/"drc-report.txt")
 drc=(release/"final-drc.rpt").read_text(encoding="utf-8")
 if "Found 0 DRC violations" not in drc or "Found 0 unconnected pads" not in drc:
  raise RuntimeError(f"{key}: DRC is not clean")
 shutil.copy2(release/"final-drc.rpt",base/"drc-report.txt")
 shutil.copy2(release/"final-drc.rpt",release/"drc-report.txt")
 erc_clean=None
 if cfg["sch"]:
  sch=base/cfg["sch"]
  run(cli,["sch","erc","--severity-all","--exit-code-violations","--output",str(release/"final-erc.rpt"),str(sch)],base)
  shutil.copy2(release/"final-erc.rpt",base/"erc-report.txt")
  erc=(release/"final-erc.rpt").read_text(encoding="utf-8")
  if "ERC messages: 0  Errors 0  Warnings 0" not in erc:
   raise RuntimeError("carrier ERC is not clean")
  shutil.copy2(release/"final-erc.rpt",base/"erc-report.txt")
  shutil.copy2(release/"final-erc.rpt",release/"erc-report.txt")
  erc_clean=True
  run(cli,["sch","export","pdf","--output",str(release/"schematic.pdf"),str(sch)],base)
  run(cli,["sch","export","netlist","--format","kicadsexpr","--output",str(release/"schematic.net"),str(sch)],base)
  run(cli,["sch","export","netlist","--format","kicadxml","--output",str(release/"main-netlist.xml"),str(sch)],base)
  run(cli,["sch","export","svg","--exclude-drawing-sheet","--no-background-color","--output",str(release/"renders"),str(sch)],base)
  shutil.copy2(release/"main-netlist.xml",base/"main-netlist.xml")
 layers="F.Cu,B.Cu,F.Mask,B.Mask,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,Edge.Cuts,F.Fab,B.Fab"
 run(cli,["pcb","export","gerbers","--layers",layers,"--check-zones","--output",str(release/"gerbers"),str(pcb)],base)
 run(cli,["pcb","export","drill","--format","excellon","--drill-origin","absolute",
          "--excellon-units","mm","--excellon-separate-th","--generate-map","--map-format","pdf",
          "--generate-report","--report-path",str(release/"drill"/"drill-report.rpt"),
          "--output",str(release/"drill"),str(pcb)],base)
 run(cli,["pcb","export","pos","--output",str(release/"placement-all.csv"),
          "--side","both","--format","csv","--units","mm",str(pcb)],base)
 step_args=["pcb","export","step","--output",str(release/cfg["step"]),"--force","--subst-models"]
 if key=="mezzanine": step_args.append("--no-optimize-step")
 step_args.append(str(pcb)); run(cli,step_args,base)
 run(cli,["pcb","export","svg","--layers","F.Cu,F.Silkscreen,F.Mask,Edge.Cuts",
          "--mode-multi","--page-size-mode","2","--exclude-drawing-sheet","--fit-page-to-board","--output",str(release/"renders"),str(pcb)],base)
 run(cli,["pcb","export","svg","--layers","B.Cu,B.Silkscreen,B.Mask,Edge.Cuts",
          "--mode-multi","--mirror","--page-size-mode","2","--exclude-drawing-sheet","--fit-page-to-board","--output",str(release/"renders"),str(pcb)],base)
 run(cli,["pcb","export","svg","--layers","F.Cu,F.Silkscreen,Edge.Cuts",
          "--mode-multi","--page-size-mode","2","--exclude-drawing-sheet","--fit-page-to-board","--output",str(release/"renders"/"top"),str(pcb)],base)
 run(cli,["pcb","export","svg","--layers","B.Cu,B.Silkscreen,Edge.Cuts",
          "--mode-multi","--mirror","--page-size-mode","2","--exclude-drawing-sheet","--fit-page-to-board","--output",str(release/"renders"/"bottom"),str(pcb)],base)

 # README F.Cu/B.Cu plots are intentionally copper-only: do not mix silkscreen,
 # mask openings or fabrication annotations into the routing illustrations.
 # The companion F/B silkscreen and mask SVGs remain available in the release.
 run(cli,["pcb","export","svg","--layers","F.Cu,Edge.Cuts",
          "--mode-single","--page-size-mode","2","--exclude-drawing-sheet","--fit-page-to-board",
          "--output",str(release/"renders"/f"{pcb.stem}-F_Cu.svg"),str(pcb)],base)
 run(cli,["pcb","export","svg","--layers","B.Cu,Edge.Cuts",
          "--mode-single","--mirror","--page-size-mode","2","--exclude-drawing-sheet","--fit-page-to-board",
          "--output",str(release/"renders"/f"{pcb.stem}-B_Cu.svg"),str(pcb)],base)
 run(cli,["pcb","export","svg","--layers","F.Cu,Edge.Cuts",
          "--mode-multi","--page-size-mode","2","--exclude-drawing-sheet","--fit-page-to-board","--output",str(release/"renders"/"top"),str(pcb)],base)
 run(cli,["pcb","export","svg","--layers","B.Cu,Edge.Cuts",
          "--mode-multi","--mirror","--page-size-mode","2","--exclude-drawing-sheet","--fit-page-to-board","--output",str(release/"renders"/"bottom"),str(pcb)],base)

 # KiCad 10 SVG exports append trailing spaces to some self-closing tags.
 # Normalize generated SVG text before checksumming so git diff --check stays clean.
 for svg in release.rglob("*.svg"):
  svg_text=svg.read_text(encoding="utf-8")
  # Edge.Cuts is a very pale grey in the default theme; darken and thicken
  # its SVG stroke for README readability without changing copper or Gerbers.
  svg_text=svg_text.replace(
   "stroke:#D0D2CD; stroke-width:0.0500;",
   "stroke:#344054; stroke-width:0.2500;",
  )
  lines=svg_text.splitlines()
  with svg.open("w",encoding="utf-8",newline="\n") as stream:
   stream.write("\n".join(line.rstrip() for line in lines)+"\n")
 for name in cfg["sources"]:
  src=base/name
  if not src.is_file(): raise FileNotFoundError(f"missing source file: {src}")
  shutil.copy2(src,release/"source"/name)
 shutil.copy2(base/"README.md",release/"README.md")
 shutil.copy2(base/"bom.csv",release/"bom.csv")
 shutil.copy2(base/"pin-map.csv",release/"pin-map.csv")
 if (base/"CONNECTIVITY.md").is_file(): shutil.copy2(base/"CONNECTIVITY.md",release/"CONNECTIVITY.md")
 if (base/"MOUNTING_ORIENTATION.md").is_file(): shutil.copy2(base/"MOUNTING_ORIENTATION.md",release/"MOUNTING_ORIENTATION.md")
 metadata={
  "board":key,"board_revision":"B2-M","board_source":cfg["pcb"],
  "generated_utc":datetime.now(timezone.utc).isoformat(),
  "kicad_cli_version":run(cli,["version"],ROOT).strip().splitlines()[0],
  "source_sha256":{n:digest(base/n) for n in cfg["sources"]},
  "release_file_count":0,"release_hash_manifest":"SHA256SUMS.csv",
  "qualification_status":"CAD-verified engineering candidate; physical assembly and electrical validation not completed",
  "drc_summary":{"violations":0,"unconnected_pads":0,"schematic_parity_issues":0 if cfg["sch"] else None},
  "erc_summary":{"errors":0,"warnings":0} if erc_clean else None,
  "step_export":"no-optimize-step" if key=="mezzanine" else "substituted-models",
 }
 mp=release/"EXPORT-METADATA.json"; mp.write_text(json.dumps(metadata,indent=2)+"\n",encoding="utf-8")
 files=sorted(f for f in release.rglob("*") if f.is_file() and f.name!="SHA256SUMS.csv")
 metadata["release_file_count"]=len(files); mp.write_text(json.dumps(metadata,indent=2)+"\n",encoding="utf-8")
 files=sorted(f for f in release.rglob("*") if f.is_file() and f.name!="SHA256SUMS.csv")
 with (release/"SHA256SUMS.csv").open("w",newline="",encoding="utf-8") as h:
  w=csv.writer(h); w.writerow(["Path","Bytes","SHA256"])
  for f in files: w.writerow([f.relative_to(release).as_posix(),len(canonical_hash_bytes(f,f.read_bytes())),digest(f)])
 print(f"PASS: {key} B2-M release generated ({len(files)} hashed files); DRC clean.",flush=True)
def main()->int:
 ap=argparse.ArgumentParser()
 ap.add_argument("--kicad-cli",type=Path,required=True)
 ap.add_argument("--pcbnew-python",type=Path)
 ap.add_argument("--board",choices=("carrier","mezzanine","all"),default="all")
 a=ap.parse_args()
 if not a.kicad_cli.is_file(): ap.error(f"KiCad CLI not found: {a.kicad_cli}")
 if a.pcbnew_python and not a.pcbnew_python.is_file(): ap.error(f"KiCad Python not found: {a.pcbnew_python}")
 for key in (("carrier","mezzanine") if a.board=="all" else (a.board,)): export_one(a.kicad_cli,key)
 if a.board in ("all", "mezzanine"):
  run(Path(sys.executable),["hardware/kicad/mechanical/b2m-outrigger-rails/generate_b2m_outrigger_rails.py"],ROOT)
  run(Path(sys.executable),["hardware/kicad/mechanical/b2m-outrigger-rails/verify_b2m_outrigger_rails.py"],ROOT)
 run(Path(sys.executable),["hardware/kicad/verify_b2m_release.py"],ROOT)
 run(Path(sys.executable),["hardware/kicad/aegismem-nucleo-carrier-rev-b2m/verify_step_assembly.py"],ROOT)
 run(Path(sys.executable),["hardware/kicad/aegismem-b2m-redundancy-mezzanine/verify_mezzanine_step.py"],ROOT)
 if a.pcbnew_python:
  run(a.pcbnew_python,["hardware/kicad/aegismem-nucleo-carrier-rev-b2m/verify_carrier_pin_map.py"],ROOT)
  run(a.pcbnew_python,["hardware/kicad/aegismem-b2m-redundancy-mezzanine/verify_mezzanine.py"],ROOT)
 return 0
if __name__=="__main__": raise SystemExit(main())
