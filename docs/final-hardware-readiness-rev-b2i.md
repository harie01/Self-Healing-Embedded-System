> **Superseded by Rev B2-J (2026-12-30):** This B2i document describes the earlier PA5/PA6/PA7 SPI routing and SB16/SB18-off assembly constraint. Do not use it for the current B2-J carrier. The current design routes SPI1 on PB3/PB4/PB5; see docs/nucleo-l432kc-prototype.md and hardware/kicad/aegismem-nucleo-carrier-rev-b2j/README.md.

# AegisMem — Hardware Readiness (Rev B2-I)

**Status: CAD PASS; physical validation pending; fabrication release not authorized.**

## What is ready in CAD

- Native KiCad schematic and PCB.
- 2-layer board, 62 × 48 mm, 31 footprints.
- Fully routed; 0 unconnected pads.
- ERC: 0 errors / 0 warnings.
- DRC: 0 violations / 0 footprint errors.
- Schematic/PCB parity: 0 issues.
- 0.15 mm minimum trace width and 0.20 mm clearance.
- 4 ERC and 5 DRC check categories remain ignored by KiCad project defaults; review before sign-off.

## NUCLEO header and solder-bridge constraints

The carrier uses the CN3/CN4 mapping in the NUCLEO-L432KC user manual. From the board's component-side view, verify the physical connector positions and pin-1 orientation against the exact board revision. Do not infer orientation from the carrier drawing alone.

- CN4-8/7/6 = PA5/PA6/PA7 SPI SCK/MISO/MOSI.
- CN4-9 = PA4 NOR CS#.
- CN3-6 = PB0 FRAM CS#.
- CN3-9 = PB1 WDI.
- CN3-8/7 = PB6/PB7 spare signals.
- **SB16 and SB18 must be OFF** for this configuration; verify both on the actual NUCLEO before connecting the carrier.

## Current BOM

| Ref | Manufacturer part / value | Package | Notes |
|---|---|---|---|
| U1 | TPS3828-33DBVR | SOT-23-5 | 3.3 V watchdog/reset supervisor |
| U2 | W25Q16RVCNJM | SOP-8 150 mil | 16-Mbit SPI NOR; replacement for W25Q16JV |
| U3 | MB85RS64TPNF-G-AME2 | SOP-8 150 mil | 64-Kbit SPI FeRAM; bare IC |
| R1 | 10 kΩ | 0603 | RESET# pull-up |
| R2 | 1 kΩ | 0603 | WDI pull-down |
| R3–R8 | 10 kΩ | 0603 | CS#/WP#/HOLD# biasing |
| R9–R10 | 1 kΩ | 0603 | LED current limit |
| C1 | 100 nF X7R | 0603 | Supervisor decoupling |
| C2–C3 | 100 nF X7R | 0402 | NOR/FRAM decoupling |
| D1–D2 | Green/red LED | 0603 | FAULT / RECOVERED |
| J1–J2 | 1×15 female socket | 2.54 mm | NUCLEO mating headers |
| J5–J6 | 1×2 header + shunt | 2.54 mm | Fault-injection CS links |
| J7 | 1×5 header | 2.54 mm | Expansion |
| TP1–TP4 | 1.5 mm test pads | — | 3V3/GND/NRST/WDI |
| H1–H4 | M2.5 mounting holes | — | 4 mm corner inset |

### NOR sourcing caveat

Winbond's product-termination notice identifies W25Q16RV as the replacement for W25Q16JV. W25Q16RVCNJM is listed as a 16-Mbit, 2.7–3.6 V, 150-mil SOP-8 part and active, but supplier data shows a long lead time and Winbond lists no longevity commitment. Verify availability, exact suffix and top marking before purchase.

## Physical assembly and test gates

1. Inspect the received NUCLEO board and verify CN3/CN4 orientation and SB16/SB18 OFF.
2. Inspect every IC top marking and package; verify U2/U3 pin-1 orientation against the silkscreen.
3. Check power-to-ground resistance and all connector continuity before power-up.
4. Power from a current-limited 3.3 V source; record idle and peak current.
5. Verify NOR JEDEC ID EF 40 15 and run erase/program/read tests.
6. Run FRAM read/write pattern tests and repeated read-back.
7. Measure supervisor RESET# and WDI timeout against the exact TPS3828 datasheet.
8. Run controlled power cuts during journal update and recovery.
9. Inject corruption and exhaust spares; verify quarantine, relocation and explicit fail-closed behavior.
10. Measure runtime stack high-water mark under the worst-case test workload.

No physical measurements exist yet. Do not label these tests as passed until results are captured.

## Go / no-go

- CAD schematic and routing: **PASS**.
- Active ERC/DRC and schematic parity: **PASS**.
- Ignored check categories: **REVIEW REQUIRED**.
- Header orientation and physical marking: **NOT INSPECTED**.
- BOM procurement: **PARTIAL** (active NOR replacement identified; supply confirmation required).
- Physical HIL: **NOT RUN**.
- Runtime stack watermark: **NOT MEASURED**.
- Fabrication release: **NO-GO pending engineering sign-off**.
