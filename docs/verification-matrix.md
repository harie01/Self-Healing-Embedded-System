# Verification matrix

**Latest authoritative software run:** GitHub Actions run #100, commit `d1b99550e6807f9a25bbc6f7ad0c7efd431f65bdb8887da9b18d859ffcd36a44` (2026-12-29).  
**Result:** workflow success. [Open run #100](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52422606313).

A test is marked passed only when it executed and its result was observed. Host tests, software models, target-integration host builds, cross-compiled MCU builds, CAD static checks and physical measurements are separate evidence classes.

## Latest software verification

| ID | Property | Method | Latest result | Evidence class |
|---|---|---|---|---|
| V-01 | Pin map matches KiCad XML and firmware pin header | Automated CSV/XML/header checker | Passed; 69 pins, 0 warnings/errors | Host tool |
| V-02 | C99 recovery engine behavior | Strict C build and unit suite | 32/32 passed | Host test |
| V-03 | Python model, differential and experiment regression | Python 3.12 unittest discovery | 51 tests run; 0 failures; 1 skipped because archived M2 dataset was unavailable | Host test / simulation |
| V-04 | C physical-layout geometry | C physical-layout tests | Passed | Host test |
| V-05 | STM32L432 target-integration build | `AEGIS_TARGET_NO_SIM` host compile | Passed | Target-integration host build; not ARM cross-compilation |
| V-06 | Default firmware driver profile | SPI/FRAM/watchdog/UART mock tests | Passed | Host test |
| V-07 | NUCLEO-L432KC profile | VCP/pin profile plus driver tests | Passed | Host test |
| V-08 | Model-driven virtual SPI board | NOR/FRAM/physical HAL/fault injection harness | Passed; 28/28 checks | Virtual HIL |
| V-09 | HIL runner interface | Mock self-test | Passed | Host mock |
| V-10 | Rev B2-J release artifacts | Manifest/hash verification | Passed | Reproducible artifact check |
| V-11 | Comparative M2 ABI smoke test | Two-trial FFI harness | Passed | Host ABI smoke test only |
| V-12 | M3 sequential fault campaign | Reproducible experiment regeneration | Artifacts regenerated successfully | Software simulation, not physical reliability testing |

### New transaction and wear-accounting regressions

The 32/32 C suite includes:
- `test_reclaimed_block_is_not_erased_before_shed_commit`: power interruption during task-shed journal commit must leave the reclaimed task's old NOR data untouched and the old journal quorum bootable.
- `test_persistent_erase_counts_drive_spare_selection`: the least-worn free block is selected using persisted counters, the erase-intent counter is committed before erase, and the count is recovered by a fresh engine object.

Journal v2 uses six 160-byte FRAM slots (960 bytes total). Runtime erase-intent counters are persisted before the physical NOR erase. A cut between the journal commit and erase may over-count one operation; this conservative bias is intentional.

## Previously recorded hardware-design and target evidence

These results are historical evidence from the earlier Rev B2-J audit and were not rerun by CI run #100:

| ID | Property | Recorded result | Qualification |
|---|---|---|---|
| V-13 | Rev B2-J ERC | 0 errors, 0 warnings | KiCad CLI static check at earlier audited commit |
| V-14 | Rev B2-J DRC/connectivity | 0 violations, 0 unconnected pads, 0 footprint errors | KiCad CLI static check at earlier audited commit |
| V-15 | Rev B2-J connector map | 16/16 assignments passed against ST UM1956 Rev 6 | KiCad `pcbnew` check |
| V-16 | Runtime ARM firmware build | Prior recorded pass for STM32L432KC profiles | Must be rerun after journal v2 structure/ABI change |
| V-17 | Factory-provision ARM image | Prior recorded pass | Must be rerun after journal v2 structure/ABI change |
| V-18 | ELF/vector/section/heap/stack analysis | Prior recorded pass | Existing 84 stack-usage records and 3,524-B reviewed path are stale until regenerated against v2 |

## Physical validation — not completed

| ID | Required evidence | Status |
|---|---|---|
| P-01 | Physical NOR/FRAM communication with assembled board and logic analyser | Not started |
| P-02 | Power-cut HIL during real NOR program/erase and FRAM journal writes | Not started |
| P-03 | Measured watchdog timeout, reset behaviour and complete recovery-cycle margin | Not started |
| P-04 | Supply current, rail ripple, brownout and transient behaviour | Not started |
| P-05 | Runtime stack high-water mark on STM32L432KC | Not started |
| P-06 | Thermal/environmental/EMI/ESD testing | Not started |
| P-07 | Exact MPN procurement/lifecycle and second-source sign-off | Open |
| P-08 | Rev B2-J independent DFM and assembly review | Open |

## Reproduction commands

~~~powershell
python scripts/run_all_tests.py --json-out results/data/run_all_local.json
python scripts/run_all_tests.py --with-kicad --json-out results/data/run_all_with_kicad.json
~~~

Runtime and factory ARM builds, ELF checks and stack reports are documented in `docs/first-boot-provisioning.md` and `docs/audit/stack-safety-analysis.md`. They must be regenerated after journal v2 before making current target-memory or stack-budget claims.

## Evidence labels

- **Host test:** desktop-compiled code or mock peripheral execution.
- **Simulation:** model-generated fault schedules, recovery outcomes or timing estimates.
- **Virtual HIL:** actual firmware drivers/adapter exercised against stateful software peripheral models.
- **Target-integration host build:** target-specific code compiled with `AEGIS_TARGET_NO_SIM` on the host.
- **Target build:** cross-compiled MCU ELF and linker verification.
- **Static analysis:** source, ELF, linker and stack-frame inspection.
- **Physical measurement:** data captured from the assembled board using instruments.

Do not promote simulation, virtual HIL, a target-integration host build or a target ELF into a physical measurement claim.
