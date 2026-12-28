# Verification matrix

A test is marked passed only when it was executed on the local challenge worktree and its output was observed. Host tests, simulations, target builds and physical measurements are separate evidence classes.

## Current local verification

| ID | Property | Method | Current result | Evidence class |
|---|---|---|---|---|
| V-01 | Pin map matches KiCad XML and firmware pin header | Automated CSV/XML/header checker | Passed; 69 pins, 0 warnings/errors | Host tool |
| V-02 | C99 recovery engine behavior | Strict C build and unit tests | 21/21 passed in latest combined run | Host test |
| V-03 | NOR page/sector geometry model | C physical-layout tests | 4/4 passed | Host test |
| V-04 | STM32 driver integration and physical-backend mock | SPI/FRAM/watchdog/UART mocks | 5/5 passed | Host test |
| V-05 | Python reference model and differential tests | pytest | 46/46 passed in latest combined run | Host test / simulation |
| V-06 | HIL runner interface | Mock self-test | Passed | Host mock |
| V-07 | Runtime ARM target build | xPack GNU Arm Embedded GCC 15.2.1 + Ninja | Linked successfully | Target build |
| V-08 | Factory-provision ARM target build | AEGIS_FACTORY_PROVISION=ON | Linked successfully | Target build |
| V-09 | ELF/vector/section/heap/stack verification | check_elf.py | Runtime and factory ELF pass | Static analysis |
| V-10 | Stack frame coverage | GCC -fstack-usage and reviewed call paths | 84 records; max reviewed path 3,524 B against 8,192 B reservation | Static analysis |
| V-11 | Golden block integrity on cold boot | Positive and negative CRC test | Correct CRC accepted; mismatch rejected | Host integration test |
| V-12 | KiCad ERC | KiCad CLI | 0 errors, 0 warnings in latest saved run | CAD static check |
| V-13 | KiCad DRC/connectivity | KiCad CLI | 0 violations and 0 unconnected items in latest saved run | CAD static check |
| V-14 | Physical NOR/FRAM communication | Assembled board, logic analyzer and UART | Not started | Physical measurement |
| V-15 | Runtime stack high-water mark | SRAM watermark on target | Not started | Physical measurement |
| V-16 | Watchdog timing and reset behavior | Scope/logic analyzer on assembled board | Not started | Physical measurement |
| V-17 | Power-cut and fault-injection HIL | Real NOR/FRAM with controlled power interruption | Mock runner passes; physical HIL not started | Physical measurement |
| V-18 | Supply current and power | DMM/current measurement across R14 | Not started | Physical measurement |
| V-19 | Exact component MPN and fabrication rule sign-off | Manufacturer/fabricator documentation | Open | Design review |

## Reproduction commands

Host and integration suite:

~~~powershell
python scripts/run_all_tests.py --json-out results/data/run_all_local.json
~~~

Include KiCad checks:

~~~powershell
python scripts/run_all_tests.py --with-kicad --json-out results/data/run_all_with_kicad.json
~~~

Runtime and factory ARM builds, ELF checks and stack reports are documented in docs/first-boot-provisioning.md and docs/audit/stack-safety-analysis.md.

## Evidence labels for reports

- **Host test:** desktop-compiled code or mock peripheral execution.
- **Simulation:** model-generated fault schedules, recovery outcomes or timing estimates.
- **Target build:** cross-compiled MCU ELF and linker verification.
- **Static analysis:** source, ELF, linker and stack-frame inspection.
- **Physical measurement:** data captured from the assembled board using instruments.

Do not promote a simulation or target build into a physical measurement claim.

## Final local run record

- 2026-12-28: python scripts/run_all_tests.py --with-kicad ? **11/11 passed** (9 host/integration checks, KiCad ERC, KiCad DRC).
- 2026-12-28: runtime ARM ELF checker ? **PASS**.
- 2026-12-28: factory ARM ELF checker ? **PASS**.
- 2026-12-28: target ABI size probe ? engine context **240 B**, fault map **112 B**, both within configured budgets.
- The final post-UART-status host/integration rerun is recorded separately; no physical hardware test was run.
