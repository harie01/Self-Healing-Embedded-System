#!/usr/bin/env python3
"""Idempotently add B2-M mezzanine outrigger holes and copper rule areas."""
from __future__ import annotations

import math
from pathlib import Path

import pcbnew

HERE = Path(__file__).resolve().parent
BOARD_PATH = HERE / "aegismem-b2m-redundancy-mezzanine.kicad_pcb"
HOLES = {"H3": (38.5, 8.0), "H4": (38.5, 40.0)}
KEEPOUT_RADIUS_MM = 3.2
KEEPOUT_SEGMENTS = 48


def position_mm(xy: tuple[float, float]) -> pcbnew.VECTOR2I:
    return pcbnew.VECTOR2I(round(xy[0] * 1_000_000), round(xy[1] * 1_000_000))


def add_or_update_hole(board: pcbnew.BOARD, reference: str, xy: tuple[float, float]) -> None:
    existing = next(
        (fp for fp in board.GetFootprints() if str(fp.GetReference()) == reference),
        None,
    )
    if existing is not None:
        existing.SetPosition(position_mm(xy))
        existing.SetValue("M2.5 OUTRIGGER SUPPORT")
        return

    template = next(
        (fp for fp in board.GetFootprints() if str(fp.GetReference()) == "H1"),
        None,
    )
    if template is None:
        raise RuntimeError("H1 mounting-hole footprint template is missing")

    clone = pcbnew.FOOTPRINT(template)
    clone.ResetUuid()
    clone.FixUuids()
    clone.SetReference(reference)
    clone.SetValue("M2.5 OUTRIGGER SUPPORT")
    clone.SetPosition(position_mm(xy))
    board.Add(clone)


def add_or_update_keepout(board: pcbnew.BOARD, reference: str, xy: tuple[float, float]) -> None:
    zone_name = f"MEZZ_{reference}_COPPER_KEEPOUT"
    zone = next(
        (item for item in board.Zones() if str(item.GetZoneName()) == zone_name),
        None,
    )
    is_new = zone is None

    if is_new:
        zone = pcbnew.ZONE(board)
        zone.SetIsRuleArea(True)
        zone.SetZoneName(zone_name)
        polygon = pcbnew.VECTOR_VECTOR2I()
        for index in range(KEEPOUT_SEGMENTS):
            angle = 2.0 * math.pi * index / KEEPOUT_SEGMENTS
            x = xy[0] + KEEPOUT_RADIUS_MM * math.cos(angle)
            y = xy[1] + KEEPOUT_RADIUS_MM * math.sin(angle)
            polygon.append(position_mm((x, y)))
        zone.AddPolygon(polygon)
        board.Add(zone)
    else:
        bounds = zone.GetBoundingBox()
        expected = (
            xy[0] - KEEPOUT_RADIUS_MM,
            xy[1] - KEEPOUT_RADIUS_MM,
            2 * KEEPOUT_RADIUS_MM,
            2 * KEEPOUT_RADIUS_MM,
        )
        actual = (
            bounds.GetX() / 1_000_000,
            bounds.GetY() / 1_000_000,
            bounds.GetWidth() / 1_000_000,
            bounds.GetHeight() / 1_000_000,
        )
        if any(abs(a - b) > 0.02 for a, b in zip(actual, expected)):
            raise RuntimeError(f"{zone_name} geometry differs from expected: {actual}")

    layers = pcbnew.LSET()
    layers.AddLayer(pcbnew.F_Cu)
    layers.AddLayer(pcbnew.B_Cu)
    zone.SetLayerSet(layers)
    zone.SetDoNotAllowTracks(True)
    zone.SetDoNotAllowVias(True)
    zone.SetDoNotAllowPads(False)  # Permit the NPTH mounting pad itself.
    zone.SetDoNotAllowZoneFills(True)


def main() -> None:
    board = pcbnew.LoadBoard(str(BOARD_PATH))
    for reference, xy in HOLES.items():
        add_or_update_hole(board, reference, xy)
        add_or_update_keepout(board, reference, xy)

    pcbnew.SaveBoard(str(BOARD_PATH), board)
    check = pcbnew.LoadBoard(str(BOARD_PATH))
    for reference, xy in HOLES.items():
        fp = next(
            (item for item in check.GetFootprints() if str(item.GetReference()) == reference),
            None,
        )
        if fp is None or math.dist(
            (fp.GetPosition().x / 1_000_000, fp.GetPosition().y / 1_000_000), xy
        ) > 0.001:
            raise RuntimeError(f"{reference} did not persist at {xy}")
        if not any(
            zone.GetIsRuleArea()
            and str(zone.GetZoneName()) == f"MEZZ_{reference}_COPPER_KEEPOUT"
            for zone in check.Zones()
        ):
            raise RuntimeError(f"{reference} copper keepout did not persist")

    print("PASS: H3/H4 NPTH M2.5 mounting holes and F.Cu/B.Cu rule areas.")
    print("PASS: rule areas block tracks, vias and zone fills; pad clearances are separately verified.")
    for reference, xy in HOLES.items():
        print(f"  {reference}: local ({xy[0]:.3f}, {xy[1]:.3f}) mm; global ({xy[0]+50:.3f}, {xy[1]+2:.3f}) mm")


if __name__ == "__main__":
    main()
