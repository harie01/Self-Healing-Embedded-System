#!/usr/bin/env python3
"""Verify Rev B2-J release hashes, board identity and required visual outputs."""
from __future__ import annotations

import csv
import hashlib
import json
import re
import struct
import sys
import xml.etree.ElementTree as ET
from pathlib import Path, PurePosixPath

HERE = Path(__file__).resolve().parent
RELEASE_DIR = HERE / "release"
MANIFEST = RELEASE_DIR / "SHA256SUMS.csv"
PCB = HERE / "aegismem-nucleo-carrier.kicad_pcb"
ROOT = HERE.parents[2]
RENDER_DIR = HERE / "renders"

TEXT_SUFFIXES = {
    ".c", ".h", ".py", ".md", ".csv", ".json", ".txt", ".rpt",
    ".drl", ".gbr", ".gbl", ".gbs", ".gbp", ".gbo", ".gm1",
    ".gtl", ".gts", ".gtp", ".gto", ".gbrjob", ".svg",
    ".kicad_pcb", ".kicad_sch", ".kicad_pro", ".kicad_sym",
    ".dsn", ".ses", ".xml", ".net",
}


def canonical_file_bytes(path: Path, payload: bytes) -> bytes:
    # Normalise text line endings so release checks are platform-independent.
    if path.name == "sym-lib-table" or path.suffix.lower() in TEXT_SUFFIXES:
        return payload.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    return payload


def canonical_sha256(path: Path) -> str:
    return hashlib.sha256(canonical_file_bytes(path, path.read_bytes())).hexdigest().upper()


def sexpr_block(text: str, start: int) -> str:
    """Return one balanced KiCad S-expression beginning at start."""
    depth = 0
    quoted = False
    escaped = False
    for index in range(start, len(text)):
        char = text[index]
        if quoted:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == '"':
                quoted = False
            continue
        if char == '"':
            quoted = True
        elif char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
            if depth == 0:
                return text[start:index + 1]
    raise ValueError("unterminated KiCad S-expression")


def verify_board_identity() -> list[str]:
    failures: list[str] = []
    if not PCB.is_file():
        return [f"missing PCB source: {PCB}"]
    text = PCB.read_text(encoding="utf-8")
    if '(title "AegisMem")' not in text or '(rev "B2-J")' not in text:
        failures.append("PCB title block must identify AegisMem revision B2-J")

    blocks: list[str] = []
    for match in re.finditer(r'\(gr_text\s+"', text):
        try:
            blocks.append(sexpr_block(text, match.start()))
        except ValueError as exc:
            failures.append(str(exc))
            break

    front_brand = any('"AEGISMEM"' in block and '(layer "F.SilkS")' in block for block in blocks)
    back_brand = any('"AEGISMEM"' in block and '(layer "B.SilkS")' in block and '(justify mirror)' in block for block in blocks)
    back_revision = next((block for block in blocks if '"REV B2-J | NUCLEO-L432KC CARRIER"' in block and '(layer "B.SilkS")' in block), None)
    if not front_brand:
        failures.append("front silkscreen is missing the AEGISMEM product name")
    if not back_brand:
        failures.append("back silkscreen is missing a mirrored AEGISMEM product name")
    if not back_revision:
        failures.append("back silkscreen is missing the B2-J carrier revision legend")
    elif '(justify mirror)' not in back_revision:
        failures.append("back-side revision legend must use KiCad mirror justification")
    elif not re.search(r'\(size\s+0\.8(?:0*)?\s+0\.8(?:0*)?\)', back_revision):
        failures.append("back-side revision legend must meet the 0.8 mm minimum text height")
    expected_j7 = {"3V3", "GND", "PB6", "PB7", "CS_AUX#"}
    present_j7: set[str] = set()
    for block in blocks:
        if '(layer "F.SilkS")' not in block or '(at 59.2 ' not in block:
            continue
        label = re.search(r'\(gr_text\s+"([^"]+)"', block)
        if label:
            present_j7.add(label.group(1))
    missing_j7 = sorted(expected_j7 - present_j7)
    if missing_j7:
        failures.append(f"J7 front silkscreen pin legend missing: {', '.join(missing_j7)}")
    if not any('"J7 / EXP"' in block and '(layer "F.SilkS")' in block for block in blocks):
        failures.append("front silkscreen is missing the J7 / EXP header identifier")
    bom = HERE / "bom.csv"
    expected_order = "Pin order: 1=3V3, 2=GND, 3=PB6, 4=PB7, 5=CS_AUX#"
    if not bom.is_file() or expected_order not in bom.read_text(encoding="utf-8"):
        failures.append("BOM is missing the documented J7 expansion pin order")
    return failures


def verify_connector_pad_nets() -> list[str]:
    """Check the NUCLEO and J7 connector pad nets without requiring pcbnew."""
    failures: list[str] = []
    text = PCB.read_text(encoding="utf-8")
    expected = {
        ("J1", "3"): "NRST", ("J1", "4"): "GND",
        ("J1", "6"): "FRAM_CS_MCU", ("J1", "7"): "PB7_SPARE",
        ("J1", "8"): "PB6_SPARE", ("J1", "9"): "WDI",
        ("J1", "12"): "CS_AUX_N",
        ("J1", "14"): "SPI_MOSI", ("J1", "15"): "SPI_MISO",
        ("J2", "2"): "GND", ("J2", "3"): "NRST",
        ("J2", "6"): "unconnected-(J2-Pin_6-Pad6)",
        ("J2", "7"): "unconnected-(J2-Pin_7-Pad7)",
        ("J2", "8"): "unconnected-(J2-Pin_8-Pad8)",
        ("J2", "9"): "NOR_CS_MCU",
        ("J2", "11"): "RECOVERED_LED_N", ("J2", "12"): "FAULT_LED_N",
        ("J2", "14"): "+3V3", ("J2", "15"): "SPI_SCK",
        ("J7", "1"): "+3V3", ("J7", "2"): "GND",
        ("J7", "3"): "PB6_SPARE", ("J7", "4"): "PB7_SPARE",
        ("J7", "5"): "CS_AUX_N",
    }
    actual: dict[tuple[str, str], str] = {}
    for match in re.finditer(r'\(footprint\s+"', text):
        footprint = sexpr_block(text, match.start())
        ref_match = re.search(r'\(property\s+"Reference"\s+"([^"]+)"', footprint)
        if not ref_match or ref_match.group(1) not in {"J1", "J2", "J7"}:
            continue
        ref = ref_match.group(1)
        for pad_match in re.finditer(r'\(pad\s+"', footprint):
            pad = sexpr_block(footprint, pad_match.start())
            number = re.search(r'\(pad\s+"?([^" )]+)', pad)
            net = re.search(r'\(net\s+"([^"]+)"\)', pad)
            if number and net:
                actual[(ref, number.group(1))] = net.group(1)
    for key, expected_net in expected.items():
        found = actual.get(key)
        if found != expected_net:
            failures.append(f"PCB pad net {key[0]}.{key[1]}: expected {expected_net}, got {found}")
    return failures

def verify_source_sync():
    errors = []
    source_dir = RELEASE_DIR / "source"
    source_files = {
        "aegismem-nucleo-carrier.kicad_pcb": HERE / "aegismem-nucleo-carrier.kicad_pcb",
        "aegismem-nucleo-carrier.kicad_sch": HERE / "aegismem-nucleo-carrier.kicad_sch",
        "aegismem-nucleo-carrier.kicad_pro": HERE / "aegismem-nucleo-carrier.kicad_pro",
        "AegisMem.kicad_sym": HERE / "AegisMem.kicad_sym",
        "sym-lib-table": HERE / "sym-lib-table",
        "bom.csv": HERE / "bom.csv",
    }
    metadata_path = RELEASE_DIR / "EXPORT-METADATA.json"
    metadata = None
    if not metadata_path.is_file():
        errors.append("missing release EXPORT-METADATA.json")
    else:
        try:
            metadata = json.loads(metadata_path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as exc:
            errors.append(f"invalid EXPORT-METADATA.json: {exc}")
    if metadata is not None:
        if metadata.get("revision") != "B2-J":
            errors.append("release export metadata revision is not B2-J")
        if not metadata.get("kicad_cli_version"):
            errors.append("release metadata is missing KiCad CLI version")
        hashes = metadata.get("source_sha256")
        if not isinstance(hashes, dict):
            errors.append("release metadata source_sha256 map is missing")
            hashes = {}
    else:
        hashes = {}
    for name, live_path in source_files.items():
        copy_path = source_dir / name
        if not live_path.is_file():
            errors.append(f"live source file missing: {live_path}")
            continue
        live_hash = canonical_sha256(live_path)
        if not copy_path.is_file():
            errors.append(f"release source snapshot missing: {name}")
            continue
        copy_hash = canonical_sha256(copy_path)
        if copy_hash != live_hash:
            errors.append(f"release source snapshot is stale: {name}")
        expected_hash = hashes.get(name)
        if expected_hash != live_hash:
            errors.append(f"release metadata source hash mismatch: {name} expected={expected_hash} actual={live_hash}")
    release_bom = RELEASE_DIR / "bom.csv"
    live_bom = HERE / "bom.csv"
    if not release_bom.is_file() or not live_bom.is_file():
        errors.append("release BOM copy or live BOM is missing")
    elif canonical_sha256(release_bom) != canonical_sha256(live_bom):
        errors.append("release BOM differs from current B2-J BOM")
    for name in (
        "aegismem-b2j-top.png", "aegismem-b2j-bottom.png",
        "layers/front-copper.svg", "layers/back-copper.svg",
        "layers/front-silkscreen.svg", "layers/back-silkscreen.svg",
        "schematic/aegismem-nucleo-carrier.svg",
    ):
        live_path = HERE / "renders" / name
        release_path = RELEASE_DIR / "renders" / name
        if live_path.is_file() and (
            not release_path.is_file()
            or canonical_sha256(live_path) != canonical_sha256(release_path)
        ):
            errors.append(f"release render snapshot missing or stale: {name}")
    return errors


def verify_visual_assets() -> list[str]:
    failures: list[str] = []
    required = {
        "top PCB render": RENDER_DIR / "aegismem-b2j-top.png",
        "bottom PCB render": RENDER_DIR / "aegismem-b2j-bottom.png",
        "front copper SVG": RENDER_DIR / "layers" / "aegismem-nucleo-carrier-F_Cu.svg",
        "back copper SVG": RENDER_DIR / "layers" / "aegismem-nucleo-carrier-B_Cu.svg",
        "front silkscreen SVG": RENDER_DIR / "layers" / "aegismem-nucleo-carrier-F_Silkscreen.svg",
        "back silkscreen SVG": RENDER_DIR / "layers" / "aegismem-nucleo-carrier-B_Silkscreen.svg",
        "schematic SVG": RENDER_DIR / "schematic" / "aegismem-nucleo-carrier.svg",
        "hardware block diagram": ROOT / "docs" / "figures" / "aegismem-hardware-block-diagram.svg",
    }
    for label, path in required.items():
        if not path.is_file() or path.stat().st_size == 0:
            failures.append(f"missing/empty {label}: {path}")
            continue
        if path.suffix.lower() == ".png":
            payload = path.read_bytes()[:24]
            if len(payload) != 24 or payload[:8] != b"\x89PNG\r\n\x1a\n":
                failures.append(f"invalid PNG header: {label}")
                continue
            width, height = struct.unpack(">II", payload[16:24])
            if width < 1200 or height < 900:
                failures.append(f"{label} resolution too small: {width}x{height}")
        elif path.suffix.lower() == ".svg":
            try:
                svg_root = ET.parse(path).getroot()
                if not svg_root.tag.endswith("svg"):
                    failures.append(f"invalid SVG root: {label}")
            except ET.ParseError as exc:
                failures.append(f"malformed SVG {label}: {exc}")

    readme = ROOT / "README.md"
    if readme.is_file():
        readme_text = readme.read_text(encoding="utf-8")
        for relative in (
            "hardware/kicad/aegismem-nucleo-carrier-rev-b2j/renders/aegismem-b2j-top.png",
            "hardware/kicad/aegismem-nucleo-carrier-rev-b2j/renders/aegismem-b2j-bottom.png",
            "hardware/kicad/aegismem-nucleo-carrier-rev-b2j/renders/schematic/aegismem-nucleo-carrier.svg",
            "docs/figures/aegismem-hardware-block-diagram.svg",
            "docs/hardware/physical-validation-plan-rev-b2j.md",
        ):
            if relative not in readme_text:
                failures.append(f"root README does not link required asset or plan: {relative}")
    else:
        failures.append("missing root README.md")
    return failures


def main() -> int:
    failures: list[str] = []
    if not MANIFEST.is_file():
        print(f"FAIL: missing manifest: {MANIFEST}", file=sys.stderr)
        return 1

    with MANIFEST.open("r", encoding="utf-8-sig", newline="") as handle:
        reader = csv.DictReader(handle)
        required = {"Path", "Bytes", "SHA256"}
        if not required.issubset(reader.fieldnames or []):
            print(f"FAIL: manifest columns must include {sorted(required)}", file=sys.stderr)
            return 1
        rows = list(reader)

    listed: set[str] = set()
    for row in rows:
        relative = (row.get("Path") or "").replace("\\", "/")
        pure = PurePosixPath(relative)
        if not relative or pure.is_absolute() or ".." in pure.parts:
            failures.append(f"unsafe manifest path: {relative!r}")
            continue
        normalized = pure.as_posix()
        if normalized in listed:
            failures.append(f"duplicate manifest path: {normalized}")
            continue
        listed.add(normalized)
        target = RELEASE_DIR.joinpath(*pure.parts)
        if not target.is_file():
            failures.append(f"missing release file: {normalized}")
            continue
        payload = canonical_file_bytes(target, target.read_bytes())
        try:
            expected_size = int(row["Bytes"])
        except (TypeError, ValueError):
            failures.append(f"invalid byte count: {normalized}")
            continue
        if len(payload) != expected_size:
            failures.append(f"size mismatch: {normalized} expected={expected_size} actual={len(payload)}")
        digest = hashlib.sha256(payload).hexdigest().upper()
        expected_digest = (row.get("SHA256") or "").upper()
        if digest != expected_digest:
            failures.append(f"SHA-256 mismatch: {normalized} expected={expected_digest} actual={digest}")

    actual = {
        path.relative_to(RELEASE_DIR).as_posix()
        for path in RELEASE_DIR.rglob("*")
        if path.is_file() and path != MANIFEST
    }
    for missing in sorted(actual - listed):
        failures.append(f"unlisted release file: {missing}")
    for stale in sorted(listed - actual):
        failures.append(f"manifest entry has no file: {stale}")

    failures.extend(verify_board_identity())
    failures.extend(verify_connector_pad_nets())
    netlist = RELEASE_DIR / "schematic.net"
    if not netlist.is_file() or '(source "aegismem-nucleo-carrier.kicad_sch")' not in netlist.read_text(encoding="utf-8"):
        failures.append("schematic.net must use a portable relative source path, not a workstation-specific absolute path")
    failures.extend(verify_visual_assets())

    failures.extend(verify_source_sync())

    if failures:
        for failure in failures:
            print(f"FAIL: {failure}", file=sys.stderr)
        print(f"FAIL: {len(failures)} release/identity/visual issue(s)")
        return 1

    print(f"PASS: {len(rows)} release files; hashes, PB3/PB4/PB5 pad map, source snapshot hashes, BOM, renders and schematic parity inputs verified.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
