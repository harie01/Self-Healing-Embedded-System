# AegisMem — KiCad Visual, Electrical & Industrial Design Audit

**Branch:** `challenge`  
**Inspected project:** `hardware/kicad/aegismem-rev-a/` (KiCad `10.0.6`)  
**Status:** Prototype audit complete. **Not fabrication-approved** and **not physically tested**. All existing Rev A files, renders, and reports were preserved untouched.

---

## 1. Quantitative Baseline Metrics (`pcbnew` Direct Inspection)

| Metric | Value | Source |
| :--- | :--- | :--- |
| Board dimensions | **80.05 × 60.05 mm** (4-layer, 1.6 mm thick) | `aegismem-rev-a.kicad_pcb` (`Edge.Cuts`) |
| Copper layers | 4 (`F.Cu`, `In1.Cu` GND plane, `In2.Cu` +3V3 plane, `B.Cu`) | `aegismem-rev-a.kicad_pcb` |
| Footprints | **48** (44 electrical + 4 × M2.5 mounting holes `H1`–`H4`) | `aegismem-rev-a.kicad_pcb` |
| Track segments | **341** (`F.Cu`: 239, `B.Cu`: 102) | `aegismem-rev-a.kicad_pcb` |
| Vias | **54** (all `0.30 mm` drill) | `aegismem-rev-a.kicad_pcb` |
| Inner plane zones | `/GND` on `In1.Cu` (filled, `0.500 mm` clearance); `/+3V3` on `In2.Cu` (filled, `0.500 mm` clearance) | `aegismem-rev-a.kicad_pcb` |
| Track-width distribution | **`0.12 mm`: 3**, `0.15 mm`: 1, **`0.20 mm`: 337** | `aegismem-rev-a.kicad_pcb` |
| ERC (`erc_report.json`) | 0 violations (**4 checks ignored** — see §3) | KiCad `10.0.6` |
| DRC (`drc_report.json`) | 0 violations, 0 unconnected (**5 checks ignored** — see §3) | KiCad `10.0.6` |

---

## 2. Exact Sub-0.20 mm Track-Width / DFM Finding

Out of **341** routed track segments, **only 3 segments** fall below the standard JLCPCB 4-layer minimum track width of `0.127 mm` (5 mil):

| Width | Layer | Net | Start → End (mm) | Length | Origin |
| :-: | :-: | :--- | :--- | :-: | :--- |
| **`0.120 mm`** | `F.Cu` | `/GND` | `(44.20, 33.20) → (44.73, 33.73)` | `0.75 mm` | `U1` UFQFPN32 fanout neck |
| **`0.120 mm`** | `F.Cu` | `/GND` | `(44.73, 33.73) → (44.73, 33.98)` | `0.25 mm` | `U1` UFQFPN32 fanout neck |
| `0.150 mm` | `F.Cu` | `/GND` | `(44.73, 33.98) → (44.73, 34.18)` | `0.19 mm` | Meets `0.127 mm` min |
| **`0.120 mm`** | `F.Cu` | `/UART_RX` | `(45.99, 32.15) → (46.02, 32.15)` | `0.03 mm` | Tiny autorouter stub at `U1` |

### IPC-2221 Current & Width Check (1 oz / 35 µm External Copper, ΔT = 10 °C)
- At **0.20 mm (8 mil)** track width, conservative external-layer IPC-2221 ampacity is **≈ 0.8 A** (far above the ~35–100 mA AegisMem 3.3 V operating envelope).
- Even at **0.127 mm (5 mil)**, ampacity is **≈ 0.55 A**, so the **0.12 mm issue is purely a manufacturing-tolerance violation**, not a thermal/current bottleneck.
- **Targeted fix (without blindly widening all traces):** Raise `min_track_width` in `aegismem-rev-a.kicad_pro` from `0.12` to `0.127 mm` (or `0.15 mm`), widen the 2 `/GND` fanout segments under `U1` to `0.15 mm`, and remove/snap the `0.03 mm` `/UART_RX` stub to `0.20 mm`.

---

## 3. Suppressed ERC / DRC Checks (Must Be Reviewed Before Fabrication)

- **Ignored in DRC (`dfm_profile_check.json`):**
  1. `missing_courtyard`
  2. `track_not_centered_on_via`
  3. `tuning_profile_track_geometries`
  4. `footprint_filters_mismatch`
  5. `footprint_type_mismatch`
- **Ignored in ERC (`erc_report.json`):**
  1. `single_global_label`
  2. `four_way_junction`
  3. `simulation_model_issue`
  4. `footprint_filter`

> **Rule:** Zero reported violations with 9 ignored checks is **not** full fabrication sign-off.

---

## 4. Visual Inspection Defects Found in Actual 3D Renders

Inspected directly in `renders/pcb-3d-top.png` and `renders/pcb-3d-bottom.png` (confirmed against `generate_pcb.py`):

1. **Hidden reference designators:** `generate_pcb.py` lines 59–60 explicitly set `SetVisible(False)` on `SW1`, `R14`, and `J3`.
2. **Misaligned silkscreen labels:**
   - `PWR` sits above `TP5 SCK`, `FAULT` above `TP6 MOSI`, and `RECOV` above `TP7 MISO` — shifted off the actual LEDs `D1`/`D2`/`D3`.
   - `RESET` is printed near `J2` (UART) instead of directly beside `SW1`.
   - `NOR LINK` / `FRAM LINK` crowd the `J4`/`J5` pin-header silkscreen outlines.
3. **Suboptimal `B.Cu` routing:** Long diagonal autorouter detours on the bottom layer between `J1`/`J2` and `U1` that could be significantly shorter and cleaner.
4. **Connector ergonomics:** `J1` (SWD) and `J2` (UART) are inset from the right board edge rather than cleanly flush-aligned for cable access.
5. **Input power protection:** `J3` is an unkeyed 2-pin 3.3 V header with **no** reverse-polarity, TVS, or over-current protection.

---

## 5. Architectural Evaluation (NUCLEO-L432KC First)

- **Recommended primary prototype:** **STM32 NUCLEO-L432KC** + plug-in **W25Q16JV** SPI NOR + **MB85RS64T** (`MB85RS64TPNF-G-AME2`, active lifecycle replacing NRND `MB85RS64V`) + **TPS3828-33DBVR** (open-drain `RESET#` safe for shared Nucleo `NRST`).
- **Why not fabricate custom Rev A immediately?**
  - Rev A embeds a bare UFQFPN32 `STM32L432KCU6`, which duplicates the Nucleo MCU, lacks onboard SWD/VCP/regulation, and still carries the open BOM MPN suffixes, ignored DRC checks, and `0.12 mm` track-width flag.
  - A compact **2-layer NUCLEO-L432KC carrier/breakout shield** (using the 7-sheet hierarchical architecture below) is lower-cost, faster to assemble, and eliminates the redundant MCU while supporting replaceable memory modules.

### Proposed Hierarchical Schematic Structure (For Next Carrier Revision)
1. **Sheet 1 — Power Management:** Regulated 3.3 V input, reverse-polarity P-MOSFET/Schottky, TVS clamp, decoupling, optional current-sense amplifier (`R14` replacement).
2. **Sheet 2 — MCU & NUCLEO-L432KC Interface:** Dual 1×15 header footprints matching NUCLEO-L432KC Nano pins, jumper-selectable VCP/SPI/WDI lines.
3. **Sheet 3 — SPI NOR Flash:** Replaceable W25Q16JV header + optional SOIC-8 footprint, `WP#`/`HOLD#` pull-ups, `CS#` fault-injection jumper `J4`.
4. **Sheet 4 — SPI FRAM:** Active `MB85RS64TPNF-G-AME2` (SOP-8) + optional breakout header, `CS#` fault-injection jumper `J5`.
5. **Sheet 5 — Watchdog & Reset:** `TPS3828-33DBVR` (open-drain `RESET#`), 10 kΩ pull-up to 3.3 V, 1 kΩ `WDI` pull-down option, manual reset button.
6. **Sheet 6 — Debug, UART & Test Points:** Keyed SWD, VCP/UART tap, perimeter `TP1`–`TP9` labeled in-line with silkscreen.
7. **Sheet 7 — Expansion Interfaces:** Reserved I²C/ADC sensor header + auxiliary SPI CS header (see `docs/hardware/connector-pinout-and-expansion.md`).

---

## 6. Deliverables & Preservation Note

- Existing Rev A schematic, PCB, renders, ERC/DRC JSONs, and Gerber prototype bundle were **not deleted or overwritten**.
- No Gerbers are released for fabrication from this audit; `hardware/kicad/aegismem-rev-a/mfg/DO_NOT_FABRICATE_WITHOUT_SIGNOFF.txt` remains in force.
