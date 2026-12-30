# Challenge branch verification report ? 2026-12-29

## Scope

Audit worktree was based on the GitHub `challenge` branch at commit `d2169724f42c8eafaf9b31d31b51be119e96ab7cd95b13803cde0c876298a99a`. The current hardware source of truth is Rev B2-J; Rev B2-I remains a historical baseline. This report records reproducible checks and explicitly separates host-model evidence from physical validation.

## Verification results

- Repository test runner with KiCad enabled: **16 passed, 0 failed, 0 skipped** (`python scripts/run_all_tests.py --with-kicad`). This includes C core, physical-layout tests, STM32 target-integration host tests, NUCLEO profile host tests, Python tests, mock HIL, virtual SPI-board HIL and release-manifest verification.
- KiCad CLI 10.0.6, Rev B2-J schematic ERC: **0 errors, 0 warnings**.
- KiCad CLI 10.0.6, Rev B2-J PCB DRC with all track errors and schematic parity: **0 DRC violations, 0 unconnected pads, 0 footprint errors, 0 schematic/PCB parity issues**.
- Rev B2-J connector mapping: **16/16 NUCLEO connector pin assignments passed** using KiCad's bundled Python 3.11.5 / `pcbnew`, checked against ST UM1956 Rev 6.
- Manufacturing outputs were regenerated from the Rev B2-J KiCad source. The independent release-manifest checker verifies **27/27 files**: path coverage, byte sizes and SHA-256 digests all match. Text exports are normalized to LF before hashing; the STEP model is stored as a binary Git artifact so required STEP formatting is not stripped.
- Manual BOM contains 31 reference designators. The schematic BOM contains 23 electrical symbols; the eight PCB-only mechanical/test-point references are H1?H4 and TP1?TP4. The critical IC orderable values for U1, U2 and U3 match between the manual BOM and schematic-derived BOM.
- W25Q16RVCNJM package and electrical identity were checked against manufacturer documentation. Winbond lists the exact MPN as SOP-8, 150-mil, 2.7?3.6 V and ?40 ?C to +105 ?C. The standard W25Q16RV datasheet Rev J lists EF 40 15 for the non-M/Q option and explicitly directs M-option parts to the W25Q16RV_DTR datasheet. The DTR Rev B table lists W25Q16RV-M as 7015h; the selected W25Q16RVCNJM MPN therefore requires EF 70 15, matching the firmware driver. This is a datasheet/software compatibility check, not a physical read from a fitted device.
- Tracked text files passed UTF-8 decoding; Markdown local-link scan found no broken local links.
- WebAssembly feasibility harness: native C and WASM execution produced byte-identical 11-line deterministic output; Microsoft Edge headless browser smoke test passed against the actual WASM module. The harness is not yet a full interactive memory dashboard or MCU emulator.

## Corrections made in this audit

- Aligned the repository file index and current-revision references on Rev B2-J.
- Updated `scripts/run_all_tests.py` so `--with-kicad` checks the current B2-J design, treats ERC/DRC violations as failures, checks schematic parity, runs the B2-J connector map with KiCad's bundled Python when available, and reports unavailable checks as skipped rather than passed.
- Added `verify_release_manifest.py` to validate release file coverage, sizes and SHA-256 hashes, and included it in the normal test run.
- Made the B2-J export script derive its project path from `$PSScriptRoot` instead of a machine-specific absolute directory; added KiCad CLI discovery and deterministic LF normalization before hashing.
- Regenerated the B2-J Gerber, drill, placement, schematic, STEP and PDF outputs and refreshed the checksum manifest.
- Corrected stale/missing B2-J documentation file references and project-index claims.
- Corrected the firmware header's Rev B2-J NOR compatibility note and documented the verified W25Q16RV identity/package.
- Converted `results/SUMMARY.md` to UTF-8 and made its generator explicitly write UTF-8.
- Added the WASM feasibility harness and its verification instructions to the repository documentation.

## Explicit limits / remaining engineering gates

- No physical board assembly, solder inspection, electrical bring-up, signal-integrity measurement, power measurement, watchdog timing measurement or actual MCU hardware-in-the-loop test was performed. The release remains **not approved for fabrication without independent sign-off**.
- The local ARM GNU cross-compiler was not available in this environment, so no fresh STM32L432KC target ELF was produced during this audit. Host target-integration tests passed; they do not replace an ARM cross-build or on-target test.
- The repository's `build.sh` was not invoked from this Windows shell because Bash was not on PATH. The test runner compiled and executed the C suites directly.
- The WebAssembly harness is a feasibility proof only; it does not yet expose the complete 16-block/256-byte memory dashboard, all internal ECC/CRC/fault-map state, or Renode/STM32 MCU emulation.
- A broad automated consistency and test audit is not a claim that every line of every source file has been formally proven correct. New defects may still be found by independent review, hardware testing or CI.

## Primary references

- [Winbond W25Q16RVCNJM product specification](https://winbond.com/hq/product/code-storage-flash/qspi-nor/w25q-rv/?__locale=en&partNo=W25Q16RVCNJM)
- [W25Q16RV datasheet, Revision J, 2026-04-01](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf)
- [ST UM1956 ? NUCLEO-L432KC user manual](https://www.st.com/resource/en/user_manual/dm00231744.pdf)
