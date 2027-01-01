#!/usr/bin/env python3
"""Verify B2-M carrier and mezzanine release manifests and connector maps."""
from __future__ import annotations
import csv, hashlib, json, re, sys
from pathlib import Path, PurePosixPath

ROOT=Path(__file__).resolve().parents[2]
BOARDS=[
    ("aegismem-nucleo-carrier-rev-b2m","aegismem-nucleo-carrier","B2-M",{
        "J1":{"3":"NRST","4":"GND","6":"FRAM_CS_MCU","7":"I2C1_SDA","8":"I2C1_SCL",
              "12":"FRAM1_CS_MCU","14":"SPI3_MOSI","15":"SPI3_MISO"},
        "J2":{"2":"GND","3":"NRST","6":"SPI1_MOSI","7":"SPI1_MISO","8":"SPI1_SCK",
              "9":"NOR_CS_MCU","11":"RECOVERED_LED_N","12":"FAULT_LED_N",
              "14":"+3V3","15":"SPI3_SCK"},
        "J7":{"1":"+3V3","2":"GND","3":"I2C1_SCL","4":"I2C1_SDA","5":"FRAM1_CS_MCU"},
        "J8":{"1":"SPI1_SCK","2":"GND","3":"SPI1_MISO","4":"SPI1_MOSI"},
    }),
    ("aegismem-b2m-redundancy-mezzanine","aegismem-b2m-redundancy-mezzanine","B2-M",{
        "J2":{"1":"+3V3","2":"GND","3":"I2C1_SCL","4":"I2C1_SDA","5":"FRAM1_CS_MCU"},
        "J1":{"1":"SPI1_SCK","2":"GND","3":"SPI1_MISO","4":"SPI1_MOSI"},
        "U1":{"1":"FRAM1_CS_MCU","2":"SPI1_MISO","3":"FRAM1_WP_N","4":"GND",
              "5":"SPI1_MOSI","6":"SPI1_SCK","7":"FRAM1_HOLD_N","8":"+3V3"},
        "U2":{"1":"GND","2":"GND","3":"GND","4":"GND","5":"I2C1_SDA",
              "6":"I2C1_SCL","7":"GND","8":"+3V3"},
        "TP1":{"1":"SPI1_SCK"},"TP2":{"1":"SPI1_MISO"},"TP3":{"1":"SPI1_MOSI"},
        "TP4":{"1":"I2C1_SCL"},"TP5":{"1":"I2C1_SDA"},"TP6":{"1":"FRAM1_CS_MCU"},
    }),
]


TEXT_SUFFIXES = {".c", ".h", ".py", ".md", ".csv", ".json", ".txt", ".rpt",
    ".drl", ".gbr", ".gbl", ".gbs", ".gbp", ".gbo", ".gm1",
    ".gtl", ".gts", ".gtp", ".gto", ".gbrjob", ".svg", ".kicad_pcb",
    ".kicad_sch", ".kicad_pro", ".kicad_sym", ".dsn", ".ses",
    ".xml", ".net"}

def canonical_hash_variants(path: Path, data: bytes) -> tuple[bytes, ...]:
    """Accept raw, LF, or CRLF bytes for the same committed text artifact."""
    if path.name != "sym-lib-table" and path.suffix.lower() not in TEXT_SUFFIXES:
        return (data,)
    lf=bytes((10,)); cr=bytes((13,)); crlf=cr+lf
    normalized=data.replace(crlf,lf).replace(cr,lf)
    crlf_data=normalized.replace(lf,crlf)
    return (data,normalized,crlf_data)


def block(text: str, start: int) -> str:
    depth=0; quoted=False; escaped=False
    for i in range(start,len(text)):
        c=text[i]
        if quoted:
            if escaped: escaped=False
            elif c=="\\": escaped=True
            elif c=='"': quoted=False
            continue
        if c=='"': quoted=True
        elif c=="(": depth+=1
        elif c==")":
            depth-=1
            if depth==0: return text[start:i+1]
    raise ValueError("unbalanced KiCad S-expression")

def connector_nets(pcb: Path) -> dict[tuple[str,str],str]:
    text=pcb.read_text(encoding="utf-8")
    result={}
    for m in re.finditer(r'\(footprint\s+"',text):
        fp=block(text,m.start())
        ref=re.search(r'\(property\s+"Reference"\s+"([^"]+)"',fp)
        if not ref: continue
        for pm in re.finditer(r'\(pad\s+"',fp):
            pad=block(fp,pm.start())
            num=re.search(r'\(pad\s+"?([^" )]+)',pad)
            net=re.search(r'\(net\s+"([^"]+)"',pad)
            if num and net: result[(ref.group(1),num.group(1))]=net.group(1)
    return result

def footprint_geometry(pcb: Path):
    text=pcb.read_text(encoding="utf-8")
    result={}
    for m in re.finditer(r'\(footprint\s+"',text):
        fp=block(text,m.start())
        ref=re.search(r'\(property\s+"Reference"\s+"([^"]+)"',fp)
        pos=re.search(r'\(at\s+([-0-9.]+)\s+([-0-9.]+)(?:\s+([-0-9.]+))?\)',fp)
        if not ref or not pos: continue
        fx,fy=map(float,pos.groups()[:2]); fa=float(pos.group(3) or 0.0)
        pads={}
        for pm in re.finditer(r'\(pad\s+"',fp):
            pb=block(fp,pm.start())
            num=re.search(r'\(pad\s+"?([^" )]+)',pb)
            pp=re.search(r'\(at\s+([-0-9.]+)\s+([-0-9.]+)(?:\s+([-0-9.]+))?\)',pb)
            if not num or not pp: continue
            px,py=map(float,pp.groups()[:2])
            import math
            a=math.radians(fa)
            pads[num.group(1)]=(fx+px*math.cos(a)-py*math.sin(a),fy+px*math.sin(a)+py*math.cos(a))
        result[ref.group(1)]=(fx,fy,pads)
    return result

def verify_mezzanine_alignment():
    carrier=footprint_geometry(ROOT/"hardware/kicad/aegismem-nucleo-carrier-rev-b2m/aegismem-nucleo-carrier.kicad_pcb")
    mezz=footprint_geometry(ROOT/"hardware/kicad/aegismem-b2m-redundancy-mezzanine/aegismem-b2m-redundancy-mezzanine.kicad_pcb")
    errors=[]
    for cref,mref in (("J7","J2"),("J8","J1")):
        if cref not in carrier or mref not in mezz:
            errors.append(f"missing mating connector {cref}/{mref}"); continue
        cp,mp=carrier[cref][2],mezz[mref][2]
        if set(cp)!=set(mp):
            errors.append(f"connector pad-number mismatch {cref}/{mref}"); continue
        for pin in cp:
            dx=cp[pin][0]-mp[pin][0]; dy=cp[pin][1]-mp[pin][1]
            if abs(dx-50.0)>0.01 or abs(dy-2.0)>0.01:
                errors.append(f"connector alignment {cref}.{pin}/{mref}.{pin}: delta=({dx:.3f},{dy:.3f}) mm")
    for cref,mref in (("H5","H1"),("H6","H2")):
        if cref not in carrier or mref not in mezz:
            errors.append(f"missing mezzanine support hole {cref}/{mref}"); continue
        dx=carrier[cref][0]-mezz[mref][0]; dy=carrier[cref][1]-mezz[mref][1]
        if abs(dx-50.0)>0.01 or abs(dy-2.0)>0.01:
            errors.append(f"support-hole alignment {cref}/{mref}: delta=({dx:.3f},{dy:.3f}) mm")
    return errors

def verify(name,stem,revision,expected):
    base=ROOT/"hardware/kicad"/name; release=base/"release"; manifest=release/"SHA256SUMS.csv"
    errors=[]
    pcb=base/f"{stem}.kicad_pcb"
    if not pcb.is_file(): return [f"{name}: missing PCB source"]
    pcb_text=pcb.read_text(encoding="utf-8")
    if '(rev "B2-M")' not in pcb_text: errors.append(f"{name}: PCB title block does not identify B2-M")
    if stem=="aegismem-nucleo-carrier":
        for label in ("J7 I2C1 / CS","J8 SPI1","SB15+SB16+SB18 OPEN (SPI3/I2C1)","FRAM1 CS#"):
            if label not in pcb_text: errors.append(f"{name}: missing silkscreen label {label}")
        for stale in ("PB6_SPARE","PB7_SPARE","CS_AUX_N"):
            if stale in pcb_text: errors.append(f"{name}: stale label {stale}")
    else:
        if "MB85RS64TPNF-G-AME2" not in pcb_text or "MB85RC64TA" not in pcb_text:
            errors.append(f"{name}: both SPI and I2C FRAM footprints must be present")
        if "CS#" not in pcb_text: errors.append(f"{name}: TP6 active-low CS label missing")
        if '(layer "B.Cu")' not in pcb_text or '"GND"' not in pcb_text:
            errors.append(f"{name}: B.Cu GND plane missing")
    if not manifest.is_file(): return errors+[f"{name}: missing SHA256SUMS.csv"]
    rows=list(csv.DictReader(manifest.open(encoding="utf-8-sig",newline="")))
    listed=set()
    for row in rows:
        rel=(row.get("Path") or "").replace("\\","/")
        pure=PurePosixPath(rel)
        if not rel or pure.is_absolute() or ".." in pure.parts:
            errors.append(f"{name}: unsafe manifest path {rel!r}"); continue
        key=pure.as_posix()
        if key in listed: errors.append(f"{name}: duplicate manifest path {key}"); continue
        listed.add(key); target=release.joinpath(*pure.parts)
        if not target.is_file(): errors.append(f"{name}: missing release file {key}"); continue
        expected_size=int(row.get("Bytes",-1))
        expected_hash=(row.get("SHA256") or "").upper()
        variants=canonical_hash_variants(target,target.read_bytes())
        if not any(len(data)==expected_size and hashlib.sha256(data).hexdigest().upper()==expected_hash for data in variants):
            errors.append(f"{name}: size/SHA-256 mismatch {key}")
    actual={f.relative_to(release).as_posix() for f in release.rglob("*") if f.is_file() and f!=manifest}
    for x in sorted(actual-listed): errors.append(f"{name}: unlisted release file {x}")
    for x in sorted(listed-actual): errors.append(f"{name}: stale manifest entry {x}")
    meta_path=release/"EXPORT-METADATA.json"
    if not meta_path.is_file(): errors.append(f"{name}: missing EXPORT-METADATA.json")
    else:
        try: meta=json.loads(meta_path.read_text(encoding="utf-8"))
        except Exception as exc: errors.append(f"{name}: invalid metadata ({exc})"); meta={}
        if meta.get("board_revision")!=revision: errors.append(f"{name}: metadata revision mismatch")
        if not meta.get("kicad_cli_version"): errors.append(f"{name}: KiCad CLI version missing from metadata")
        for src,digest in meta.get("source_sha256",{}).items():
            live=base/src; snap=release/"source"/src
            if not live.is_file() or not snap.is_file(): errors.append(f"{name}: missing live/source snapshot {src}"); continue
            live_ok=any(hashlib.sha256(data).hexdigest().upper()==digest for data in canonical_hash_variants(live,live.read_bytes()))
            snap_ok=any(hashlib.sha256(data).hexdigest().upper()==digest for data in canonical_hash_variants(snap,snap.read_bytes()))
            if not live_ok or not snap_ok: errors.append(f"{name}: source snapshot/hash mismatch {src}")
    nets=connector_nets(pcb)
    for ref,pads in expected.items():
        for pad,net in pads.items():
            actual_net=nets.get((ref,pad))
            if actual_net!=net: errors.append(f"{name}: {ref}.{pad} expected {net}, got {actual_net}")
    pinmap_path=base/"pin-map.csv"
    if not pinmap_path.is_file():
        errors.append(f"{name}: live pin-map.csv missing")
    else:
        pinmap={(r["Reference"],r["Pad"]):r["Net"] for r in csv.DictReader(pinmap_path.open(encoding="utf-8-sig",newline=""))}
        for ref,pads in expected.items():
            for pad,net in pads.items():
                if pinmap.get((ref,pad))!=net:
                    errors.append(f"{name}: pin-map.csv {ref}.{pad} expected {net}, got {pinmap.get((ref,pad))}")
    bom_path=base/"bom.csv"
    if not bom_path.is_file():
        errors.append(f"{name}: live BOM missing")
    else:
        bom=bom_path.read_text(encoding="utf-8")
        required_mpns=("MB85RS64TPNF-G-AME2","W25Q16RVCNJM","TPS3828-33DBVR") if stem=="aegismem-nucleo-carrier" else ("MB85RS64TPNF-G-AME2","MB85RC64TA")
        for mpn in required_mpns:
            if mpn not in bom: errors.append(f"{name}: BOM missing {mpn}")
    for copy_name in ("bom.csv","pin-map.csv"):
        copy=release/copy_name
        live=base/copy_name
        if not copy.is_file() or not live.is_file() or copy.read_bytes()!=live.read_bytes():
            errors.append(f"{name}: release {copy_name} is not byte-identical to live source")
    required=[
        f"gerbers/{stem}-F_Cu.gtl",f"gerbers/{stem}-B_Cu.gbl",
        f"gerbers/{stem}-F_Paste.gtp",f"gerbers/{stem}-B_Paste.gbp",
        f"gerbers/{stem}-F_Silkscreen.gto",f"gerbers/{stem}-B_Silkscreen.gbo",
        f"gerbers/{stem}-F_Mask.gts",f"gerbers/{stem}-B_Mask.gbs",
        f"gerbers/{stem}-Edge_Cuts.gm1",f"gerbers/{stem}-F_Fab.gbr",f"gerbers/{stem}-B_Fab.gbr",
        f"drill/{stem}-PTH.drl",f"drill/{stem}-NPTH.drl","drill/drill-report.rpt",
        "placement-all.csv",f"{stem}-rev-b2m.step" if stem=="aegismem-nucleo-carrier" else f"{stem}.step",
        f"renders/{stem}-F_Cu.svg",f"renders/{stem}-B_Cu.svg",
        f"renders/top/{stem}-F_Cu.svg",f"renders/top/{stem}-F_Silkscreen.svg",
        f"renders/bottom/{stem}-B_Cu.svg",f"renders/bottom/{stem}-B_Silkscreen.svg",
    ]
    if stem=="aegismem-nucleo-carrier":
        required += ["final-erc.rpt","schematic.pdf","schematic.net","main-netlist.xml",f"renders/{stem}.svg"]
    for rel in required:
        if not (release/rel).is_file(): errors.append(f"{name}: missing required release artifact {rel}")
    # README routing plots must contain copper plus a high-contrast board
    # outline, with page title-block metadata excluded from the artwork.
    for layer in ("F_Cu", "B_Cu"):
        svg_path = release / "renders" / f"{stem}-{layer}.svg"
        if not svg_path.is_file():
            continue
        svg_text = svg_path.read_text(encoding="utf-8")
        expected_copper_stroke = "stroke:#C83434" if layer == "F_Cu" else "stroke:#4D7FC4"
        if expected_copper_stroke not in svg_text:
            errors.append(f"{name}: {layer} copper plot is missing copper geometry")
        if "stroke:#344054; stroke-width:0.2500;" not in svg_text:
            errors.append(f"{name}: {layer} plot is missing the high-contrast Edge.Cuts outline")
        for stale_title in ("Rev: B2-M", "Title: AegisMem", "File: "):
            if stale_title in svg_text:
                errors.append(f"{name}: {layer} copper plot contains drawing-sheet title text {stale_title!r}")
    drc_path=release/"final-drc.rpt"
    if drc_path.is_file():
        report=drc_path.read_text(encoding="utf-8",errors="replace")
        if "Found 0 DRC violations" not in report or "Found 0 unconnected pads" not in report:
            errors.append(f"{name}: stored DRC report is not clean")
        if stem=="aegismem-nucleo-carrier" and "Found 0 Footprint errors" not in report:
            errors.append(f"{name}: stored DRC footprint/parity checks are not clean")
    erc_path=release/"final-erc.rpt"
    if stem=="aegismem-nucleo-carrier" and erc_path.is_file():
        if "ERC messages: 0  Errors 0  Warnings 0" not in erc_path.read_text(encoding="utf-8",errors="replace"):
            errors.append(f"{name}: stored ERC report is not clean")
    if meta_path.is_file() and meta.get("release_file_count")!=len(rows):
        errors.append(f"{name}: metadata release_file_count mismatch")
    if stem=="aegismem-nucleo-carrier" and meta.get("drc_summary",{}).get("schematic_parity_issues")!=0:
        errors.append(f"{name}: metadata does not attest zero schematic-parity issues")
    return errors

def main():
    errors=[]
    for spec in BOARDS: errors.extend(verify(*spec))
    errors.extend(verify_mezzanine_alignment())
    readme=(ROOT/"README.md").read_text(encoding="utf-8")
    for link in (
        "hardware/kicad/aegismem-nucleo-carrier-rev-b2m/release/renders/aegismem-nucleo-carrier-F_Cu.svg",
        "hardware/kicad/aegismem-b2m-redundancy-mezzanine/release/renders/aegismem-b2m-redundancy-mezzanine-F_Cu.svg",
        "docs/research/three-domain-journal-hardware-feasibility.md",
        "docs/hardware/b2m-assembly-and-bringup.md",
        "hardware/kicad/mechanical/b2m-outrigger-rails/README.md",
        "hardware/kicad/mechanical/b2m-outrigger-rails/release/b2m-outrigger-stack-iso.png",
        "hardware/kicad/mechanical/b2m-outrigger-rails/release/b2m-outrigger-rail-lower.stl",
        "hardware/kicad/mechanical/b2m-outrigger-rails/release/b2m-outrigger-rail-upper.stl",
    ):
        if link not in readme: errors.append(f"root README missing B2-M link {link}")
    if errors:
        print("\n".join("FAIL: "+e for e in errors)); print(f"FAIL: {len(errors)} B2-M release issue(s)"); return 1
    print("PASS: B2-M carrier and mezzanine release manifests, source snapshots, SHA-256 file sets, connector pad maps, Gerber/drill exports and SVG layer renders verified.")
    return 0
if __name__=="__main__": raise SystemExit(main())
