# Verification matrix — current challenge branch

**Source commit validated by latest completed CI:** `6ba4ab0095c5ca8480f685765842fa1bd8361aa13781b270c35616d43d2f9c90`.  
**Latest completed CI evidence:** [run #139](https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52441490851). Both validation and target-build jobs passed. The later commit `618ab069f98088ccd9c701b6d16f3cebfa9e12a718a45c62bedd67027b654f77` changes documentation only.

A result is marked passed only when the complete stated check ran and its result was observed. Host tests, software simulation, virtual HIL, target cross-build, CAD checks and physical measurements are separate evidence classes.

## Software and target evidence

| ID | Property | Latest observed result | Evidence class | Boundary |
|---|---|---|---|---|
| V-01 | Full pin-map net-to-pad validation | **SKIP / incomplete** in the standard runner when legacy Rev A XML netlist is absent | Host checker | Firmware package-pin constants can be checked, but that is not a full CSV/XML/net-to-pad pass. The runner was corrected to classify `RESULT: PARTIAL PASS` as SKIP. |
| V-02 | C99 recovery engine | 34/34 passed in CI run #139 | Host test | Desktop GCC execution |
| V-03 | C99 memory safety | ASan + UBSan 34/34 passed in CI run #139 | Host sanitizer | Does not prove absence of all defects |
| V-04 | Python model and simulator regression | 51 tests, 1 skipped in CI run #139 | Host test / simulation | A local Windows run reported 51 tests with 5 skips; skip variance is environment-dependent and must be reconciled before calling the local and CI suites identical |
| V-05 | Physical NOR geometry and power-cut model | 4/4 passed in local Windows validation | Host test / model | Models page/sector and operation-boundary cuts; not silicon behaviour |
| V-06 | STM32L432 default-profile driver integration | 7/7 passed in local Windows validation and CI runner step passed | Host mock | Not executed on MCU |
| V-07 | NUCLEO-L432KC profile | 8/8 passed in local Windows validation | Host mock | Not executed on MCU |
| V-08 | Model-driven virtual SPI board | 29 checks passed in local Windows validation; CI step passed | Virtual HIL | Real driver/adapter against stateful software devices; not electrical HIL |
| V-09 | HIL runner interface | Mock self-test passed | Host mock | Not physical HIL |
| V-10 | Rev B2-J release package | 27 release files, sizes and SHA-256 manifest matched in local validation | Reproducible artifact check | Does not validate electrical design or assembly |
| V-11 | M2 FFI ABI smoke test | Two-trial smoke test passed in CI run #139 | Host ABI test | Not a reliability benchmark |
| V-12 | M3 sequential campaign | Reproducible software campaign regenerated in CI run #139 | Simulation | Synthetic seeded faults, not field reliability |
| V-13 | STM32L432KC ARM target build | Passed in CI run #139 using GNU Arm Embedded GCC 14.2.1 | Target cross-build | ELF/linker validation is not target execution |
| V-14 | Target structure budgets | Engine 304/320 B; fault map 176/192 B | Static target analysis | Compiler/build-specific |
| V-15 | Target ELF and stack | `.text` 12,468 B; `.bss` 28 B; 8,192-B stack reserved; conservative reviewed path 3,660 B; 4,532-B static margin | Static analysis | Runtime stack watermark and real interrupt behaviour remain unmeasured |
| V-16 | Rev B2-J ERC/DRC | Earlier recorded audit: 0 ERC errors/warnings and 0 DRC violations/unconnected pads | CAD static check | Historical result; not rerun in the current Windows run or CI #136 |
| V-18 | Confidence-aware transient ECC recovery | 36/36 C99 core tests passed in connected Windows run r3; includes two new regressions | Host test / software fault injection | Correctable single-bit + matching CRC maps source to SUSPECT; cold-boot scrub resumes after injected power cut |\n| V-17 | Rev B2-J connector mapping | Earlier recorded audit: 16/16 assignments checked against ST UM1956 Rev 6 | CAD static check | Historical result; re-run after any PCB/pin changes |

## Important regression coverage\n\n- Correctable SECDED single-bit event with matching CRC is classified as transient/suspect, relocated from a verified backup, and not counted as a permanent block isolation.\n- Cold boot resumes a durable SUSPECT scrub after an injected power cut during the spare erase sequence.

The 34-test C suite includes:
- SECDED single-bit correction and double-bit detection.
- TMR journal quorum, torn journal writes, sequence wraparound and corrupt-media handling.
- Power-cut boundaries during NOR page programming and relocation.
- Cold-boot resumption from durable NVM state.
- Verified backup use and fail-closed handling of corrupted backups.
- Persisted 32-bit erase-intent counters, wear-aware spare selection and endurance-limit rejection.
- One bad spare candidate per watchdog/health cycle.
- Optional-task shedding while preserving critical tasks.
- Repeated exhaustion and no-silent-corruption regressions.

The virtual SPI tests exercise the physical NOR/FRAM drivers and storage adapter against software models. They do not establish real SPI signal integrity, flash internal timing, analog brownout response, FRAM behaviour during rail collapse, or actual TPS3828 reset timing.

## Physical validation — not completed

| ID | Required evidence | Status |
|---|---|---|
| P-01 | Assembled carrier and real NOR/FRAM SPI transactions | Not started |
| P-02 | Instrumented power-cut during real NOR program/erase and FRAM journal write | Not started |
| P-03 | Measured TPS3828 watchdog minimum/actual timeout and complete health-cycle margin | Not started |
| P-04 | Measured supply current, rail ripple, brownout and transient response | Not started |
| P-05 | Runtime stack watermark on STM32L432KC under representative interrupts/workloads | Not started |
| P-06 | Thermal, humidity, EMI, ESD and connector durability tests | Not started |
| P-07 | Exact purchased MPN/lot, supplier traceability and lifecycle qualification | Open |
| P-08 | Independent DFM/assembly sign-off for Rev B2-J | Open |
| P-09 | Measured proof of the ≤2 W requirement | Not started |

## Reproduction

```powershell
python scripts\run_all_tests.py --json-out results\data\local-verification.json
python scripts\run_all_tests.py --with-kicad --json-out results\data\local-verification-with-kicad.json
```

The default runner marks a checker-reported partial pin-map result as SKIP, not PASS. The optional `--with-kicad` path must be run with KiCad CLI and the matching KiCad Python module available. A missing tool must be recorded as skipped, never passed.

## Evidence labels

- **Host test:** desktop-compiled code or mock peripheral execution.
- **Simulation:** model-generated fault schedules, outcomes or timing estimates.
- **Virtual HIL:** firmware drivers/adapter exercised against stateful software device models.
- **Target cross-build:** MCU ELF compiled and statically checked with the target toolchain.
- **Static analysis:** source, linker, ELF, memory-layout and reviewed stack-path inspection.
- **CAD static check:** ERC/DRC, connector mapping and release-manifest validation.
- **Physical measurement:** instrumented data from an assembled board.

Never promote simulation, virtual HIL, a host mock, target ELF or CAD check into a physical measurement claim.
