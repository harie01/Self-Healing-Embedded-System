> **Historical snapshot warning (2026-12-31):** This matrix contains 2026-12-28-era counts, paths and board revisions. It is retained for provenance and is not the current acceptance record. Current hosted gates are .github/workflows/challenge-model.yml and .github/workflows/cad-validation.yml; current finding disposition is docs/audit/grok-fixes-closure.md.

# AegisMem — Authoritative Final Test Matrix

**Branch:** `challenge` | **HEAD:** `bd2b4393c2cb5402609cff39f4bcc4c858cde7e722fd85ff5bf9aa8ebc00e403`

| # | Test / Check | Category | Command | Result | Evidence Path |
| :-: | :--- | :--- | :--- | :---: | :--- |
| 1 | H-03 Pin-map consistency (CSV vs XML vs `board_pins.h`) | Static | `python hardware/tools/check_pin_map.py` | **PASS** (69 pins, 0 warn, 0 err) | `results/data/final-autonomous-with-kicad.json` |
| 2 | C99 core unit & fail-closed regression suite | Host test | `gcc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion ... tests/test_c_core.c` | **PASS** (29/29) | `results/data/final-autonomous-with-kicad.json` |
| 3 | E-02 physical memory geometry & power-cut suite | Host test | `tests/test_phys_layout.c` | **PASS** (4/4) | `results/data/final-autonomous-with-kicad.json` |
| 4 | STM32L432 Rev A firmware driver mock tests (`AEGIS_TARGET_NO_SIM`) | Host test | `firmware/tests/test_firmware_drivers.c` | **PASS** | `results/data/final-autonomous-with-kicad.json` |
| 5 | NUCLEO-L432KC firmware profile host tests | Host test | `firmware/tests/test_firmware_drivers.c` (`-DAEGIS_BOARD_NUCLEO_L432KC`) | **PASS** | `results/data/final-autonomous-with-kicad.json` |
| 6 | Python unit tests (`challenge_model`, `simulator`, `differential`, `m2`, `m3`) | Host / Sim | `python -m unittest discover -s tests -v` | **PASS** (51/51) | `results/data/final-autonomous-with-kicad.json` |
| 7 | HIL runner mock self-test | Host mock | `python tools/hil/hil_runner.py --mock` | **PASS** | `results/data/final-autonomous-with-kicad.json` |
| 8 | Device profiles, `STM32F411CEU6` config & A/B boot-state machine | Host / Config | `gcc ... tests/test_boot_and_profiles.c` | **PASS** (4/4) | Verified in session output |
| 9 | ARM Cortex-M4F cross-build & ELF/stack checker | Target build / Static | `python firmware/tools/check_elf.py --elf firmware/build-stack-audit/aegismem_stm32l432.elf ...` | **PASS** (3,524 B / 8,192 B) | `docs/audit/stack-safety-analysis.md` |
| 10 | KiCad ERC (Rev A, `--with-kicad`) | EDA | `kicad-cli sch erc ...` | **PASS** (0 violations; 4 ignored checks) | `results/data/final-autonomous-with-kicad.json` |
| 11 | KiCad DRC (Rev A, `--with-kicad`) | EDA | `kicad-cli pcb drc ...` | **PASS** (0 violations, 0 unconnected; 5 ignored checks) | `results/data/final-autonomous-with-kicad.json` |
| 12 | KiCad DRC (2-layer Nucleo carrier concept) | EDA | `kicad-cli pcb drc ... aegismem-nucleo-carrier.kicad_pcb` | **Placement PASS / Routing OPEN** (0 violations, **28 unconnected pads**) | `hardware/kicad/aegismem-nucleo-carrier/carrier-drc.rpt` |
| 13 | Physical hardware / HIL / stack watermark | Physical | — | **NOT RUN** | No board connected |

> **11/11 vs 13/13 explained:** `final-completion-host.json` runs items 1–7 (with build+run counted separately = 11 steps). `final-autonomous-with-kicad.json` adds items 10–11 (`KiCad ERC` + `KiCad DRC` = 13 steps).
