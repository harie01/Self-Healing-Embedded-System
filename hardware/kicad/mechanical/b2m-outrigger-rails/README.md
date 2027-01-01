# B2-M mezzanine outrigger rails

## Purpose

The B2-M mezzanine overhangs the carrier. These two printed rails bridge the 8.0 mm board-plane gap and support the far edge of the mezzanine.

The rails replace the two simple spacers at the existing aligned support locations:

- Lower rail: carrier H5 / mezzanine H1 at global (66.0, 4.0) mm to mezzanine H3 at global (88.5, 10.0) mm.
- Upper rail: carrier H6 / mezzanine H2 at global (66.0, 44.0) mm to mezzanine H4 at global (88.5, 42.0) mm.

The H3/H4 holes are local mezzanine coordinates (38.5, 8.0) mm and (38.5, 40.0) mm. Each has a 2.7 mm NPTH drill and a 3.2 mm radial copper rule area on F.Cu and B.Cu. The KiCad verifier separately checks actual copper-pad, track and via edge clearance against that radius.

## Rail geometry

| Parameter | Value |
|---|---:|
| Board-plane gap | 8.0 mm |
| Carrier and mezzanine PCB thickness | 1.6 mm each |
| Rail height | 8.0 mm |
| Boss outside diameter | 7.2 mm |
| Beam width | 6.0 mm |
| Carrier-anchor through-bore | 2.7 mm |
| Mezzanine insert pilot | 3.4 mm diameter |
| Insert pilot depth | 4.5 mm |
| Heat-set insert | M2.5, 3.6 mm OD × 4.0 mm long |
| Mezzanine screw | M2.5 × 5 mm |
| Nominal insert engagement | 3.4 mm |

The 7.2 mm boss diameter meets the referenced M2.5 insert guide's recommended minimum boss diameter. Insert manufacturers vary; confirm the selected insert's exact OD, pilot diameter and insertion depth before printing. Reference: [Engineering Hardware — M2.5 heat-set insert dimensions](https://engineeringhardware.com/guide/size/m2-5-heat-set-threaded-inserts/).

## CAD clearance checks

- H3/H4 are 2.7 mm NPTH holes with a 3.2 mm radial copper exclusion area on F.Cu and B.Cu.
- The KiCad verifier checks copper-pad, track and via edge clearances against that exclusion radius.
- The projected rail-envelope check reports a minimum 2.22 mm XY gap from the rail outline to non-mounting carrier top-side and mezzanine bottom-side footprint envelopes. This is a conservative 2D envelope check; top-side screw-head clearance, component height and physical fit remain to be checked with the actual hardware and boards.

## Fastener stack-up

At each carrier anchor, use an M2.5 × 16 mm machine screw, two M2.5 flat washers and one M2.5 nut. The screw passes through the carrier PCB (1.6 mm), the rail (8.0 mm) and the mezzanine PCB (1.6 mm), then clamps with the nut above the mezzanine.

- Board + rail stack: 1.6 + 8.0 + 1.6 = 11.2 mm.
- Two 0.5 mm washers + 2.0 mm nut = 3.0 mm.
- Nominal stack under the screw head: 14.2 mm.
- A 16 mm screw leaves approximately 1.8 mm beyond the nut.

At each far mezzanine support, use an M2.5 × 5 mm screw through the 1.6 mm mezzanine PCB into the 4 mm heat-set insert. Nominal thread engagement is 5.0 - 1.6 = 3.4 mm.

The anchor fastener calculation assumes a 2.0 mm nut and 0.5 mm washers. Check the actual hardware dimensions and screw-tip projection before assembly. Do not over-tighten into the printed rail.

## Manufacturing and inspection

Run from the repository root:

```powershell
python hardware/kicad/mechanical/b2m-outrigger-rails/generate_b2m_outrigger_rails.py
python hardware/kicad/mechanical/b2m-outrigger-rails/verify_b2m_outrigger_rails.py
```

The generator uses trimesh + manifold3d boolean operations. It creates two separate STL solids, a simplified GLB stack and isometric/plan PNG renders. The verifier re-imports each STL and checks watertightness, winding consistency, positive volume, one connected body, the carrier through-bore, the mezzanine-side blind insert pocket, dimensional bounds, the 8 mm stack datum and the fastener engagement arithmetic.

### Release artifacts

- [Lower rail STL](release/b2m-outrigger-rail-lower.stl)
- [Upper rail STL](release/b2m-outrigger-rail-upper.stl)
- [Simplified assembled stack GLB](release/b2m-outrigger-assembly.glb)
- [Isometric stack render](release/b2m-outrigger-stack-iso.png)
- [Plan-view support layout](release/b2m-outrigger-stack-top.png)
- [Generated dimensions and validation metadata](release/b2m-outrigger-metadata.json)
- [SHA-256 manifest](release/SHA256SUMS.csv)

The stack renders use the measured board outlines and board thicknesses. Connector envelopes in the PNG render are illustrative and are not substitute STEP connector geometry.

## Qualification boundary

**Status: CAD prototype — not mechanically qualified.**

The STL checks establish closed, connected, manifold-compatible geometry and reproducible dimensions. They do not prove FDM dimensional accuracy, heat-set insert retention, screw torque, board strain, vibration endurance, shock resistance or long-term creep. Before accepting the support:

1. Print a small insert coupon and confirm the selected 3.4 mm pilot/4 mm insert fit.
2. Print both rails in the intended material and orientation.
3. Check H5/H6 and H3/H4 alignment using the actual PCBs and connector stack.
4. Inspect underside clearance, screw-head/nut access and component clearance in the assembled stack.
5. Measure board deflection and run a controlled static-load and vibration test.
6. Record torque, material, print settings, insert pull-out and test results.

Use PETG or PA12 as prototype candidates, six perimeters and 60% infill as a starting print profile. Print with the 8 mm rail height vertical so the M2.5 bores remain vertical and do not require internal support. Confirm material/process settings with the insert coupon. Do not label the board fabrication-approved or mechanically accepted until physical tests are reviewed.
