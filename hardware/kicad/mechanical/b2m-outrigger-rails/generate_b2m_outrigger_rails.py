#!/usr/bin/env python3
"""Generate B2-M outrigger rails and a simplified assembled-stack visualisation.

Dependencies: trimesh, manifold3d, numpy and matplotlib.
All dimensions are millimetres. The generated rails are engineering prototypes,
not mechanically qualified parts.
"""
from __future__ import annotations

import csv
import hashlib
import json
import math
import shutil
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import trimesh
from mpl_toolkits.mplot3d.art3d import Poly3DCollection

HERE = Path(__file__).resolve().parent
OUTPUT = HERE / "release"
OUTPUT.mkdir(parents=True, exist_ok=True)

# PCB stack datums: carrier top -> mezzanine underside = 8.0 mm.
PCB_THICKNESS = 1.6
BOARD_GAP = 8.0
Z_CARRIER_TOP = PCB_THICKNESS
Z_MEZZ_BOTTOM = Z_CARRIER_TOP + BOARD_GAP
Z_MEZZ_TOP = Z_MEZZ_BOTTOM + PCB_THICKNESS

# M2.5 heat-set insert reference: 3.6 mm OD, 3.4 mm pilot, 4.0 mm length.
# M2.5 x 5 mm screw passes through 1.6 mm PCB, leaving 3.4 mm nominal thread engagement.
INSERT_PILOT_DIA = 3.4
ANCHOR_CLEARANCE_DIA = 2.7
INSERT_LENGTH = 4.0
INSERT_PILOT_DEPTH = INSERT_LENGTH + 0.5
MEZZ_SCREW_LENGTH = 5.0
ANCHOR_SCREW_LENGTH = 16.0
NUT_THICKNESS = 2.0
WASHER_THICKNESS = 0.5
BOSS_OD = 7.2
BOSS_HEIGHT = BOARD_GAP
BEAM_WIDTH = 6.0
BORE_CLEARANCE = 0.15
CIRCLE_SECTIONS = 96

RAILS = {
    "lower": {
        "carrier_anchor": (66.0, 4.0),
        "mezz_anchor": (88.5, 10.0),
    },
    "upper": {
        "carrier_anchor": (66.0, 44.0),
        "mezz_anchor": (88.5, 42.0),
    },
}


def cylinder_at(x: float, y: float, z0: float, height: float, radius: float) -> trimesh.Trimesh:
    mesh = trimesh.creation.cylinder(
        radius=radius, height=height, sections=CIRCLE_SECTIONS
    )
    mesh.apply_translation((x, y, z0 + height / 2))
    return mesh


def make_rail(name: str, carrier_anchor: tuple[float, float], mezz_anchor: tuple[float, float]) -> trimesh.Trimesh:
    ax, ay = carrier_anchor
    bx, by = mezz_anchor
    dx, dy = bx - ax, by - ay
    length = math.hypot(dx, dy)
    angle = math.atan2(dy, dx)
    z_mid = (Z_CARRIER_TOP + Z_MEZZ_BOTTOM) / 2

    beam = trimesh.creation.box(
        extents=(length, BEAM_WIDTH, BOSS_HEIGHT)
    )
    transform = trimesh.transformations.rotation_matrix(angle, (0, 0, 1))
    transform[:3, 3] = ((ax + bx) / 2, (ay + by) / 2, z_mid)
    beam.apply_transform(transform)

    lower_boss = cylinder_at(ax, ay, Z_CARRIER_TOP, BOSS_HEIGHT, BOSS_OD / 2)
    upper_boss = cylinder_at(bx, by, Z_CARRIER_TOP, BOSS_HEIGHT, BOSS_OD / 2)
    body = trimesh.boolean.union(
        [beam, lower_boss, upper_boss], engine="manifold"
    )
    if body is None:
        raise RuntimeError(f"{name}: manifold union failed")

    # Carrier-side anchor is a clearance bore for a long through-bolt that
    # clamps carrier + rail + mezzanine with a nut. The overhang-side bore
    # receives a 4 mm M2.5 heat-set insert from the mezzanine-facing surface.
    cutters = [
        cylinder_at(ax, ay, Z_CARRIER_TOP - 0.1, BOSS_HEIGHT + 0.2, ANCHOR_CLEARANCE_DIA / 2),
        cylinder_at(
            bx, by,
            Z_MEZZ_BOTTOM - INSERT_PILOT_DEPTH,
            INSERT_PILOT_DEPTH + 0.1,
            INSERT_PILOT_DIA / 2,
        ),
    ]
    body = trimesh.boolean.difference(
        [body, *cutters], engine="manifold"
    )
    if body is None:
        raise RuntimeError(f"{name}: manifold bore subtraction failed")

    body.remove_unreferenced_vertices()
    body.fix_normals()
    body.metadata.update({
        "name": f"B2-M {name} outrigger rail",
        "units": "mm",
        "carrier_anchor_mm": list(carrier_anchor),
        "mezz_anchor_mm": list(mezz_anchor),
        "board_gap_mm": BOARD_GAP,
        "boss_od_mm": BOSS_OD,
        "beam_width_mm": BEAM_WIDTH,
        "anchor_clearance_diameter_mm": ANCHOR_CLEARANCE_DIA,
        "mezz_insert_pilot_diameter_mm": INSERT_PILOT_DIA,
        "insert_length_mm": INSERT_LENGTH,
        "mezz_screw_length_mm": MEZZ_SCREW_LENGTH,
        "mezz_nominal_thread_engagement_mm": MEZZ_SCREW_LENGTH - PCB_THICKNESS,
        "anchor_screw_length_mm": ANCHOR_SCREW_LENGTH,
    })
    return body


def add_box(ax, x0, y0, z0, x1, y1, z1, color, alpha=1.0, edgecolor="#263238"):
    vertices = np.array([
        [x0,y0,z0],[x1,y0,z0],[x1,y1,z0],[x0,y1,z0],
        [x0,y0,z1],[x1,y0,z1],[x1,y1,z1],[x0,y1,z1],
    ])
    faces = [
        [0,1,2,3],[4,5,6,7],[0,1,5,4],
        [1,2,6,5],[2,3,7,6],[3,0,4,7],
    ]
    collection = Poly3DCollection(
        [vertices[f] for f in faces], facecolors=color,
        edgecolors=edgecolor, linewidths=0.45, alpha=alpha
    )
    ax.add_collection3d(collection)


def add_mesh(ax, mesh, color, alpha=1.0):
    ax.add_collection3d(Poly3DCollection(
        mesh.triangles, facecolors=color, edgecolors=color,
        linewidths=0.02, alpha=alpha
    ))


def render_stack(rails: dict[str, trimesh.Trimesh]) -> None:
    fig = plt.figure(figsize=(12, 8), facecolor="#f4f6f8")
    ax = fig.add_subplot(111, projection="3d")
    ax.set_facecolor("#f4f6f8")

    # Board bodies use the verified PCB outlines and thicknesses.
    add_box(ax, 0, 0, 0, 70, 48, PCB_THICKNESS, "#1f5d50")
    add_box(ax, 50, 2, Z_MEZZ_BOTTOM, 94, 48, Z_MEZZ_TOP, "#275f79")

    # Simplified mating connector envelopes: illustrative only, not STEP geometry.
    add_box(ax, 53.5, 10.8, Z_CARRIER_TOP, 56.5, 13.2, Z_MEZZ_BOTTOM, "#333b46")
    add_box(ax, 64.0, 24.2, Z_CARRIER_TOP, 68.0, 26.8, Z_MEZZ_BOTTOM, "#333b46")

    for rail in rails.values():
        add_mesh(ax, rail, "#c68c3a")

    # Mounting-hole centres and board edges are shown as assembly references.
    for x, y, z in [
        (66.0, 4.0, PCB_THICKNESS), (66.0, 44.0, PCB_THICKNESS),
        (88.5, 10.0, Z_MEZZ_BOTTOM), (88.5, 42.0, Z_MEZZ_BOTTOM),
    ]:
        ax.scatter([x], [y], [z], s=18, c="#202020", depthshade=False)

    ax.set_xlim(-2, 98)
    ax.set_ylim(-2, 52)
    ax.set_zlim(-1, 15)
    ax.set_box_aspect((100, 54, 22))
    ax.view_init(elev=27, azim=-58)
    ax.set_xlabel("X (mm)", labelpad=8)
    ax.set_ylabel("Y (mm)", labelpad=8)
    ax.set_zlabel("Z (mm)", labelpad=8)
    ax.set_title(
        "B2-M carrier + FRAM mezzanine — outrigger support concept",
        fontsize=13, pad=18, color="#17212b"
    )
    ax.text2D(
        0.02, 0.02,
        "Simplified board/connector envelopes; rails are dimensioned CAD. "
        "Physical fit and load qualification remain open.",
        transform=ax.transAxes, fontsize=8, color="#4b5563"
    )
    fig.tight_layout()
    fig.savefig(OUTPUT / "b2m-outrigger-stack-iso.png", dpi=220, bbox_inches="tight")
    plt.close(fig)

    fig, ax = plt.subplots(figsize=(12, 6), facecolor="#f4f6f8")
    ax.set_facecolor("#f4f6f8")
    ax.add_patch(plt.Rectangle((0, 0), 70, 48, fill=False, linewidth=2, edgecolor="#1f5d50"))
    ax.add_patch(plt.Rectangle((50, 2), 44, 46, fill=False, linewidth=2, edgecolor="#275f79"))
    for name, rail in rails.items():
        vertices = rail.vertices
        ax.scatter(vertices[:, 0], vertices[:, 1], s=0.1, alpha=0)
        spec = RAILS[name]
        a, b = spec["carrier_anchor"], spec["mezz_anchor"]
        ax.plot([a[0], b[0]], [a[1], b[1]], linewidth=6, color="#c68c3a", solid_capstyle="round")
        for x, y in (a, b):
            ax.add_patch(plt.Circle((x, y), BOSS_OD / 2, fill=False, linewidth=1.4, color="#8a5a20"))
    ax.set_aspect("equal", adjustable="box")
    ax.set_xlim(-3, 98)
    ax.set_ylim(-3, 53)
    ax.set_xlabel("X (mm)")
    ax.set_ylabel("Y (mm)")
    ax.set_title("B2-M support layout — plan view")
    ax.grid(True, linewidth=0.35, alpha=0.35)
    fig.tight_layout()
    fig.savefig(OUTPUT / "b2m-outrigger-stack-top.png", dpi=220, bbox_inches="tight")
    plt.close(fig)


def render_stack_v2(rails: dict[str, trimesh.Trimesh]) -> None:
    """Render a readable, dimensionally grounded plan and translucent 3D stack."""
    carrier_color = "#1f6b5b"
    mezz_color = "#246b91"
    rail_color = "#c47d2c"
    ink = "#24313d"
    paper = "#f7f9fb"

    # 3D assembly view: translucent mezzanine keeps both real rail solids visible.
    fig = plt.figure(figsize=(12.5, 8.2), facecolor=paper)
    ax = fig.add_subplot(111, projection="3d")
    ax.set_facecolor(paper)
    add_box(ax, 0, 0, 0, 70, 48, PCB_THICKNESS, carrier_color, alpha=0.82)
    add_box(ax, 50, 2, Z_MEZZ_BOTTOM, 94, 48, Z_MEZZ_TOP, mezz_color, alpha=0.22)
    for rail in rails.values():
        add_mesh(ax, rail, rail_color, alpha=1.0)

    # Board-to-board connector envelopes are deliberately schematic, not vendor STEP models.
    add_box(ax, 53.5, 10.8, Z_CARRIER_TOP, 56.5, 13.2, Z_MEZZ_BOTTOM, "#59636e", alpha=0.82)
    add_box(ax, 64.0, 24.2, Z_CARRIER_TOP, 68.0, 26.8, Z_MEZZ_BOTTOM, "#59636e", alpha=0.82)

    # Show the four support locations on the actual board planes.
    for x, y in ((66.0, 4.0), (66.0, 44.0)):
        ax.scatter([x], [y], [Z_CARRIER_TOP], s=30, c="#17212b", depthshade=False)
    for x, y in ((88.5, 10.0), (88.5, 42.0)):
        ax.scatter([x], [y], [Z_MEZZ_BOTTOM], s=30, c="#17212b", depthshade=False)

    ax.set_xlim(-2, 98)
    ax.set_ylim(-2, 52)
    ax.set_zlim(0, 14)
    ax.set_box_aspect((100, 54, 30))
    ax.view_init(elev=29, azim=-56)
    ax.set_xlabel("X (mm)", labelpad=8)
    ax.set_ylabel("Y (mm)", labelpad=8)
    ax.set_zlabel("Z (mm)", labelpad=8)
    ax.set_title("B2-M mezzanine support assembly", fontsize=16, pad=18, color=ink)
    ax.text2D(
        0.02, 0.025,
        "Translucent mezzanine exposes both rail bodies. Connector blocks are schematic envelopes. "
        "Physical mating and load qualification remain open.",
        transform=ax.transAxes, fontsize=8.5, color="#46525e"
    )
    fig.tight_layout()
    fig.savefig(OUTPUT / "b2m-outrigger-stack-iso.png", dpi=240, bbox_inches="tight", facecolor=paper)
    plt.close(fig)

    # Dimensioned plan: draw the true beam width, boss rings and hole bores,
    # rather than centreline-only strokes that conceal the support footprint.
    from matplotlib.patches import Circle, Polygon, Rectangle
    fig, ax = plt.subplots(figsize=(13, 7.5), facecolor=paper)
    ax.set_facecolor(paper)
    ax.add_patch(Rectangle((0, 0), 70, 48, fill=False, linewidth=2.2, edgecolor=carrier_color, label="Carrier 70 × 48 mm"))
    ax.add_patch(Rectangle((50, 2), 44, 46, fill=False, linewidth=2.2, edgecolor=mezz_color, label="Mezzanine 44 × 46 mm"))

    for name, spec in RAILS.items():
        a = np.asarray(spec["carrier_anchor"], dtype=float)
        b = np.asarray(spec["mezz_anchor"], dtype=float)
        direction = b - a
        length = float(np.linalg.norm(direction))
        normal = np.array([-direction[1], direction[0]]) / length
        half = normal * (BEAM_WIDTH / 2)
        beam = np.vstack((a + half, b + half, b - half, a - half))
        ax.add_patch(Polygon(beam, closed=True, facecolor=rail_color, edgecolor="#824b18", linewidth=1.2, alpha=0.88, zorder=4))
        for point, label in ((a, f"{name[0].upper()} carrier"), (b, f"{name[0].upper()} mezz")):
            ax.add_patch(Circle(point, BOSS_OD / 2, facecolor=rail_color, edgecolor="#824b18", linewidth=1.4, alpha=0.95, zorder=5))
            ax.add_patch(Circle(point, ANCHOR_CLEARANCE_DIA / 2 if label.endswith("carrier") else INSERT_PILOT_DIA / 2,
                                facecolor=paper, edgecolor=ink, linewidth=1.1, zorder=6))

    # Mark connector envelopes without confusing them with support geometry.
    ax.add_patch(Rectangle((53.5, 10.8), 3.0, 2.4, facecolor="#65717d", edgecolor=ink, alpha=0.7, zorder=2))
    ax.add_patch(Rectangle((64.0, 24.2), 4.0, 2.6, facecolor="#65717d", edgecolor=ink, alpha=0.7, zorder=2))

    ax.annotate("Carrier H5/H6\nM2.5 through-bolts", xy=(66, 4), xytext=(48, -8),
                arrowprops={"arrowstyle": "->", "color": ink}, fontsize=9, color=ink, ha="center")
    ax.annotate("Mezzanine H3/H4\nM2.5 insert supports", xy=(88.5, 42), xytext=(91, 54),
                arrowprops={"arrowstyle": "->", "color": ink}, fontsize=9, color=ink, ha="center")
    ax.text(4, 44, "CARRIER", color=carrier_color, fontsize=10, weight="bold")
    ax.text(52, 33, "MEZZANINE", color=mezz_color, fontsize=10, weight="bold")
    ax.set_aspect("equal", adjustable="box")
    ax.set_xlim(-7, 103)
    ax.set_ylim(-11, 61)
    ax.set_xlabel("X (mm)")
    ax.set_ylabel("Y (mm)")
    ax.set_title("B2-M outrigger support layout — true plan footprint", fontsize=15, color=ink, pad=14)
    ax.grid(True, linewidth=0.45, alpha=0.28)
    ax.legend(loc="upper left", frameon=True, framealpha=0.94, fontsize=9)
    fig.tight_layout()
    fig.savefig(OUTPUT / "b2m-outrigger-stack-top.png", dpi=240, bbox_inches="tight", facecolor=paper)
    plt.close(fig)


def main() -> None:
    rails: dict[str, trimesh.Trimesh] = {}
    metadata = {
        "board_gap_mm": BOARD_GAP,
        "carrier_pcb_thickness_mm": PCB_THICKNESS,
        "mezzanine_pcb_thickness_mm": PCB_THICKNESS,
        "support_z_span_mm": Z_MEZZ_BOTTOM - Z_CARRIER_TOP,
        "rail_dimensions": {
            "boss_outer_diameter_mm": BOSS_OD,
            "beam_width_mm": BEAM_WIDTH,
            "height_mm": BOSS_HEIGHT,
            "anchor_clearance_diameter_mm": ANCHOR_CLEARANCE_DIA,
            "insert_pilot_diameter_mm": INSERT_PILOT_DIA,
            "insert_pilot_depth_mm": INSERT_PILOT_DEPTH,
        },
        "fasteners": {
            "thread": "M2.5",
            "anchor_fastener": "M2.5 x 16 mm machine screw + two M2.5 washers + M2.5 nut",
            "anchor_stack_mm": PCB_THICKNESS + BOARD_GAP + PCB_THICKNESS,
            "anchor_nut_thickness_mm": NUT_THICKNESS,
            "anchor_washer_thickness_mm_each": WASHER_THICKNESS,
            "anchor_thread_projection_mm": ANCHOR_SCREW_LENGTH - (PCB_THICKNESS + BOARD_GAP + PCB_THICKNESS + NUT_THICKNESS + 2 * WASHER_THICKNESS),
            "mezz_fastener": "M2.5 x 5 mm machine screw into M2.5 brass heat-set insert",
            "insert": "M2.5 brass heat-set insert, 3.6 mm OD x 4.0 mm length",
            "mezz_nominal_thread_engagement_mm": MEZZ_SCREW_LENGTH - PCB_THICKNESS,
            "engagement_calculation": "5.0 mm screw - 1.6 mm mezzanine PCB = 3.4 mm",
        },
        "rails": {},
        "qualification": "CAD prototype only; print fit, insert retention, torque and load tests are required",
    }

    for name, spec in RAILS.items():
        mesh = make_rail(name, spec["carrier_anchor"], spec["mezz_anchor"])
        if not mesh.is_watertight or not mesh.is_winding_consistent or not mesh.is_volume:
            raise RuntimeError(f"{name}: output is not a valid closed solid")
        if mesh.body_count != 1 or mesh.volume <= 0:
            raise RuntimeError(f"{name}: expected one connected positive-volume solid")
        if mesh.euler_number != 0:
            raise RuntimeError(f"{name}: expected one anchor through-bore and one blind insert pocket (Euler characteristic 0), got {mesh.euler_number}")

        stl_path = OUTPUT / f"b2m-outrigger-rail-{name}.stl"
        mesh.export(stl_path)
        reloaded = trimesh.load(stl_path, force="mesh")
        if not reloaded.is_watertight or not reloaded.is_winding_consistent or reloaded.body_count != 1:
            raise RuntimeError(f"{name}: exported STL failed re-import validation")
        rails[name] = mesh
        metadata["rails"][name] = {
            **spec,
            "stl": stl_path.name,
            "volume_mm3": float(mesh.volume),
            "bounds_mm": mesh.bounds.tolist(),
            "watertight": bool(mesh.is_watertight),
            "winding_consistent": bool(mesh.is_winding_consistent),
            "connected_components": int(mesh.body_count),
            "euler_number": int(mesh.euler_number),
        }
        print(
            f"PASS: {stl_path.name}: watertight={mesh.is_watertight}, "
            f"components={mesh.body_count}, Euler={mesh.euler_number}, "
            f"volume={mesh.volume:.1f} mm^3"
        )

    scene = trimesh.Scene()
    carrier = trimesh.creation.box(extents=(70, 48, PCB_THICKNESS))
    carrier.apply_translation((35, 24, PCB_THICKNESS / 2))
    mezz = trimesh.creation.box(extents=(44, 46, PCB_THICKNESS))
    mezz.apply_translation((72, 25, Z_MEZZ_BOTTOM + PCB_THICKNESS / 2))
    scene.add_geometry(carrier, node_name="carrier_pcb", geom_name="carrier_pcb")
    scene.add_geometry(mezz, node_name="mezzanine_pcb", geom_name="mezzanine_pcb")
    for name, mesh in rails.items():
        scene.add_geometry(mesh, node_name=f"outrigger_{name}", geom_name=f"outrigger_{name}")
    scene.export(OUTPUT / "b2m-outrigger-assembly.glb")

    render_stack_v2(rails)
    (OUTPUT / "b2m-outrigger-metadata.json").write_text(
        json.dumps(metadata, indent=2) + "\n", encoding="utf-8"
    )

    source_dir = OUTPUT / "source"
    source_dir.mkdir(exist_ok=True)
    for source_name in (
        "generate_b2m_outrigger_rails.py",
        "verify_b2m_outrigger_rails.py",
        "README.md",
    ):
        source_path = HERE / source_name
        if source_path.is_file():
            shutil.copy2(source_path, source_dir / source_name)

    manifest = OUTPUT / "SHA256SUMS.csv"
    release_files = sorted(
        path for path in OUTPUT.rglob("*")
        if path.is_file() and path != manifest
    )
    with manifest.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream)
        writer.writerow(["Path", "Bytes", "SHA256"])
        for path in release_files:
            data = path.read_bytes()
            writer.writerow([
                path.relative_to(OUTPUT).as_posix(),
                len(data),
                hashlib.sha256(data).hexdigest().upper(),
            ])

    print("PASS: GLB assembly and isometric/plan stack renders generated.")
    print(f"PASS: {len(release_files)} mechanical release files SHA-256 manifested.")
    print("LIMIT: connector envelopes are illustrative; no physical fit/load qualification is implied.")


if __name__ == "__main__":
    main()
