# AegisMem — Final Hardware Readiness Assessment

**Overall hardware status:** **NOT fabrication-ready and NOT physically validated.**

## 1. Primary Prototype Path (`NUCLEO-L432KC` + Modules)
- **MCU:** `STM32L432KC` on commercial `NUCLEO-L432KC` (onboard ST-LINK + VCP).
- **NOR:** `W25Q16JV` breakout (`EF 40 15` approved default; `-IM/-JM` requires explicit reel sign-off).
- **FRAM:** Active `MB85RS64TPNF-G-AME2` (`04 7F 23 03`; replaces NRND `MB85RS64V`).
- **Supervisor:** `TPS3828-33DBVR` (open-drain `RESET#` safe for shared Nucleo `NRST` + 10 kΩ pull-up + optional 1 kΩ `WDI` pull-down).

## 2. Compact 2-Layer Carrier PCB (`hardware/kicad/aegismem-nucleo-carrier/`)
- **Board:** `62.0 × 48.0 mm`, 2 copper layers, filled `B.Cu` `/GND` plane, 20 footprints.
- **DRC (`carrier-drc.rpt`):** **`Found 0 DRC violations`**, **`Found 28 unconnected pads`**.
- **Disposition:** **Preserved as a placement-verified concept.** Safe copper routing was **not** guessed because the companion 7-sheet schematic capture and final Nucleo CN3/CN4 physical pin-header orientation check remain pending. **No fabrication Gerbers were generated.**

## 3. Standalone Rev A PCB (`hardware/kicad/aegismem-rev-a/`)
- **Board:** `80.05 × 60.05 mm`, 4 copper layers, 48 footprints, 341 segments, 54 vias.
- **DFM issue:** Exactly **3 segments** out of 341 are `0.120 mm` (below JLCPCB `0.127 mm` minimum): two `/GND` fanout necks under `U1` and one `0.03 mm` `/UART_RX` stub.
- **Suppressed checks:** 4 ignored ERC checks (`single_global_label`, `four_way_junction`, `simulation_model_issue`, `footprint_filter`) and 5 ignored DRC checks (`missing_courtyard`, `track_not_centered_on_via`, `tuning_profile_track_geometries`, `footprint_filters_mismatch`, `footprint_type_mismatch`).
- **Disposition:** Preserved as historical evidence; `DO_NOT_FABRICATE_WITHOUT_SIGNOFF.txt` remains active.

## 4. Open Hardware Blockers
1. Complete physical `NUCLEO-L432KC` wiring, SWD flash, SPI bus verification, and `R14`/supply current measurement.
2. Confirm exact purchased `W25Q16JV` module IC marking and `MB85RS64T` RDID.
3. Capture hierarchical schematic and route the 28 remaining pads on the 2-layer carrier PCB before any fabrication order.
4. Measure TPS3828 `RESET#` rise time, watchdog timeout, and runtime SRAM stack high-water mark.
