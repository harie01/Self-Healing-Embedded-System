#!/usr/bin/env python3
"""Verify every Rev B2-J release file against its SHA256SUMS.csv manifest."""
from __future__ import annotations

import csv
import hashlib
import sys
from pathlib import Path, PurePosixPath

RELEASE_DIR = Path(__file__).resolve().parent / "release"
MANIFEST = RELEASE_DIR / "SHA256SUMS.csv"


def main() -> int:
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

    failures: list[str] = []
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
        payload = target.read_bytes()
        try:
            expected_size = int(row["Bytes"])
        except (TypeError, ValueError):
            failures.append(f"invalid byte count: {normalized}")
            continue
        if len(payload) != expected_size:
            failures.append(f"size mismatch: {normalized} expected={expected_size} actual={len(payload)}")
        digest = hashlib.sha256(payload).hexdigest().upper()
        if digest != (row.get("SHA256") or "").upper():
            failures.append(f"SHA-256 mismatch: {normalized}")

    actual = {
        path.relative_to(RELEASE_DIR).as_posix()
        for path in RELEASE_DIR.rglob("*")
        if path.is_file() and path != MANIFEST
    }
    for missing in sorted(actual - listed):
        failures.append(f"unlisted release file: {missing}")
    for stale in sorted(listed - actual):
        failures.append(f"manifest entry has no file: {stale}")

    if failures:
        for failure in failures:
            print(f"FAIL: {failure}", file=sys.stderr)
        print(f"FAIL: {len(failures)} release-manifest issue(s)")
        return 1

    print(f"PASS: {len(rows)} release files; sizes, SHA-256 hashes and file set all match.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
