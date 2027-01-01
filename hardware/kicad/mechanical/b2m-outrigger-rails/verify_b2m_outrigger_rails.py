#!/usr/bin/env python3
"""Verify B2-M outrigger STL topology, stack datums, bores and release hashes."""
from __future__ import annotations

import csv
import hashlib
import json
import math
from pathlib import Path

import trimesh

HERE = Path(__file__).resolve().parent
RELEASE = HERE / "release"
METADATA = RELEASE / "b2m-outrigger-metadata.json"
MANIFEST = RELEASE / "SHA256SUMS.csv"
EXPECTED = {
    "lower": {"carrier_anchor": (66.0, 4.0), "mezz_anchor": (88.5, 10.0)},
    "upper": {"carrier_anchor": (66.0, 44.0), "mezz_anchor": (88.5, 42.0)},
}
PCB_THICKNESS = 1.6
GAP = 8.0
BOSS_OD = 7.2
ANCHOR_BORE_DIA = 2.7
INSERT_BORE_DIA = 3.4
MEZZ_SCREW = 5.0
ANCHOR_SCREW = 16.0
NUT_THICKNESS = 2.0
WASHER_THICKNESS = 0.5


def fail(message: str) -> None:
    raise SystemExit(f"FAIL: {message}")


def verify_mesh(name: str, spec: dict) -> None:
    path = RELEASE / f"b2m-outrigger-rail-{name}.stl"
    if not path.is_file() or path.stat().st_size < 10_000:
        fail(f"missing or implausibly small STL: {path.name}")
    mesh = trimesh.load(path, force="mesh")
    if not mesh.is_watertight:
        fail(f"{path.name} is not watertight")
    if not mesh.is_winding_consistent or not mesh.is_volume:
        fail(f"{path.name} has inconsistent winding or invalid volume")
    if mesh.body_count != 1 or mesh.euler_number != 0:
        fail(f"{path.name} must be one connected solid with one through-bore and one blind insert pocket")
    bounds = mesh.bounds
    if abs(bounds[0][2] - PCB_THICKNESS) > 0.01:
        fail(f"{path.name} lower Z datum is incorrect: {bounds[0][2]}")
    if abs(bounds[1][2] - (PCB_THICKNESS + GAP)) > 0.01:
        fail(f"{path.name} upper Z datum is incorrect: {bounds[1][2]}")

    # Nearest mesh vertices to each hole centre lie on the bore wall.
    for center, diameter, label in (
        (spec["carrier_anchor"], ANCHOR_BORE_DIA, "carrier clearance bore"),
        (spec["mezz_anchor"], INSERT_BORE_DIA, "insert pilot"),
    ):
        distances = [
            math.dist((float(v[0]), float(v[1])), center)
            for v in mesh.vertices
        ]
        measured = min(distances)
        if abs(measured - diameter / 2) > 0.08:
            fail(f"{path.name} {label} radius mismatch: {measured:.3f} mm")

    if bounds[0][0] > spec["carrier_anchor"][0] - BOSS_OD / 2 + 0.02:
        fail(f"{path.name} carrier boss X bound is too small")
    if bounds[1][0] < spec["mezz_anchor"][0] + BOSS_OD / 2 - 0.02:
        fail(f"{path.name} mezzanine boss X bound is too small")
    print(
        f"PASS: {path.name}: watertight, winding-consistent, one body, "
        f"Euler={mesh.euler_number}, volume={mesh.volume:.1f} mm^3"
    )


def verify_manifest() -> None:
    if not MANIFEST.is_file():
        fail("SHA256SUMS.csv is missing")
    with MANIFEST.open(newline="", encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    listed = set()
    for row in rows:
        rel = row["Path"].replace("\\", "/")
        if rel.startswith("/") or ".." in Path(rel).parts or rel in listed:
            fail(f"unsafe or duplicate manifest entry: {rel}")
        listed.add(rel)
        target = RELEASE / rel
        if not target.is_file():
            fail(f"manifest file missing: {rel}")
        data = target.read_bytes()
        if len(data) != int(row["Bytes"]):
            fail(f"manifest size mismatch: {rel}")
        if hashlib.sha256(data).hexdigest().upper() != row["SHA256"].upper():
            fail(f"manifest SHA-256 mismatch: {rel}")
    actual = {
        p.relative_to(RELEASE).as_posix()
        for p in RELEASE.rglob("*")
        if p.is_file() and p != MANIFEST
    }
    if actual != listed:
        fail(f"manifest file set mismatch: unlisted={sorted(actual-listed)}, stale={sorted(listed-actual)}")


def main() -> None:
    if not METADATA.is_file():
        fail("b2m-outrigger-metadata.json is missing")
    metadata = json.loads(METADATA.read_text(encoding="utf-8"))
    if metadata.get("board_gap_mm") != GAP:
        fail("metadata board gap is not 8.0 mm")
    if metadata.get("support_z_span_mm") != GAP:
        fail("support Z span is not 8.0 mm")
    fasteners = metadata.get("fasteners", {})
    anchor_stack = PCB_THICKNESS + GAP + PCB_THICKNESS
    projection = ANCHOR_SCREW - (
        anchor_stack + NUT_THICKNESS + 2 * WASHER_THICKNESS
    )
    engagement = MEZZ_SCREW - PCB_THICKNESS
    if abs(projection - 1.8) > 0.001:
        fail(f"anchor fastener projection calculation changed: {projection}")
    if abs(engagement - 3.4) > 0.001 or engagement >= 4.0:
        fail(f"mezzanine insert engagement calculation invalid: {engagement}")
    if fasteners.get("anchor_thread_projection_mm") != projection:
        fail("metadata anchor thread projection is inconsistent")
    if fasteners.get("mezz_nominal_thread_engagement_mm") != engagement:
        fail("metadata insert engagement is inconsistent")

    for name, spec in EXPECTED.items():
        verify_mesh(name, spec)

    for filename in (
        "b2m-outrigger-assembly.glb",
        "b2m-outrigger-stack-iso.png",
        "b2m-outrigger-stack-top.png",
    ):
        path = RELEASE / filename
        if not path.is_file() or path.stat().st_size < 5_000:
            fail(f"missing or implausibly small assembly artifact: {filename}")
    verify_manifest()
    print("PASS: 8.0 mm board-plane datum and M2.5 fastener stack-up.")
    print("PASS: GLB and updated isometric/plan stack renders present.")
    print("PASS: mechanical release file set and SHA-256 manifest verified.")
    print("LIMIT: CAD topology/fit arithmetic only; printed fit, torque and load tests remain open.")


if __name__ == "__main__":
    main()
