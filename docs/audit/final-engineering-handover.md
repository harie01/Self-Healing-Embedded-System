> **Superseded status correction (2026-12-30):** The M3 campaign recorded below is historical, not current-source acceptance evidence. Its harness did not drain every RECOVERY_PENDING transaction before injecting the next event and used raw-media equality instead of the AegisMem application read API as its success oracle. The corrected 4,800-trial campaign is results/m3_after_transaction_drain/ and is summarized in docs/final-benchmark-summary.md.

# AegisMem Engineering Handover — Fail-Closed Completion & Verification Report

**Date:** 2026-12-28  
**Repository:** `D:\Development\AegisMem-KiCad\Self-Healing-Embedded-System`  
**Branch:** `challenge`  
**Starting & Ending HEAD:** `bd2b4393c2cb5402609cff39f4bcc4c858cde7e722fd85ff5bf9aa8ebc00e403` (`bd2b439 Complete target integration and release package [skip ci]`)  
**Git safety:** No commits, pushes, resets, cleans, deletions, branch switches, or GitHub Actions triggers were performed. All pre-existing uncommitted work was preserved.

---

## 1. Classification

**Software-verified prototype with ARM cross-builds and EDA-checked optional PCB.**  
Not a hardware-tested prototype and not a production-qualified product. No physical STM32 NUCLEO-L432KC, W25Q16JV, MB85RS64T/V, or TPS3828/TPS3823 bench test has been performed.

---

## 2. Fail-Closed Exhaustion Correction (Priority 1)

Approved architectural rule implemented across `c_core/`:
- **Golden Core is exclusively trusted recovery/control code. It is never used as a replacement for application data.**
- New enum values appended without altering existing ABI values:
  - `TASK_FAILED_CLOSED = 5` in `c_core/include/aegismem_types.h`
  - `SYS_FAIL_CLOSED = 7` in `c_core/include/aegismem_types.h`
- When critical application data exhausts all verified spares:
  - `fail_closed_task()` marks the task `TASK_FAILED_CLOSED` and system `SYS_FAIL_CLOSED`.
  - Last valid backup metadata (`backup_block`, `expected_crc32c`, `version`) is preserved.
  - Task is never remapped to Golden Core block 0 and never reported as alive/recovered.
  - `aegis_engine_tick()` continues processing independent tasks and encoding explicit telemetry, returning `AEGIS_ERR_NO_SPARE`.
  - `aegis_journal.c` accepts `TASK_FAILED_CLOSED` / `SYS_FAIL_CLOSED` and rejects `TASK_RESERVED_LEGACY_3` / `active_block == 0`.
  - `aegis_engine_cold_boot_storage()` skips `TASK_FAILED_CLOSED` and keeps `SYS_FAIL_CLOSED` sticky across restarts.

**C99 test suite (`tests/test_c_core.c`):** **29/29 passed, 0 failed** (strict `-std=c99 -O2 -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion`).

---

## 3. M2 & M3 Benchmark Evidence (Priority 2)

### M2 (Archived Campaigns Preserved)
- Original archived DLL preserved untouched: `c_core/libaegismem.dll` (SHA-256 `095D82B8DFF07A765E51C0E8A1B2E83CA01C8BEC1C9E4B51A93E694A32CF5CC6`).
- `experiments/verify_m2_reproduction.py` ran cleanly against the archived DLL: raw CSVs matched both `campaign_900` and `extended_1800`; only `engine_source_sha256` differed in `summary.json` / `REPORT.md` because `c_core/src/aegismem_engine.c` now includes the fail-closed fix.
- `tests/test_m2_reproduction.py` passed inside `unittest`.

### M3 (4,800 Paired-Seed Sequential Permanent-Fault Trials)
- Updated `experiments/run_m3_sequential.py` to distinguish `explicit_fail_closed` (`sys_state == 7`), `legacy_state_5_misclassification` (`sys_state == 5`), and true `silent_corruption` (`sys_state not in (5, 7)`), and added `--lib` so the archived M2 DLL is never overwritten.
- Compiled the corrected fail-closed shared library to `results/m3_after_fail_closed/libaegismem_fail_closed.dll`.
- **Command:**
  ```powershell
  python experiments\run_m3_sequential.py --trials 100 --max-faults 16 --seed 20270101 --lib results\m3_after_fail_closed\libaegismem_fail_closed.dll --out results\m3_after_fail_closed
  ```
- **Before vs After comparison (`results/m3_before_exhaustion_fix/` vs `results/m3_after_fail_closed/`):**

| Faults `k` | `watchdog_only` Survival | `dual_bank` Survival | `aegismem` Survival (After) | `aegismem` Golden Fallback (Before → After) | `aegismem` Explicit Fail-Closed (After) | `aegismem` Silent Corruption |
| :-: | :-: | :-: | :-: | :-: | :-: | :-: |
| 1 | 0.00% | 100.00% | **100.00%** | 0.00% → **0.00%** | 0.00% | **0** |
| 2–9 | 0.00% | 0.00% | **100.00%** | 0.00% → **0.00%** | 0.00% | **0** |
| 10–11 | 0.00% | 0.00% | 0.00% | 100.00% → **0.00%** | **100.00%** | **0** |
| 12 | 0.00% | 0.00% | 0.00% | 98.00% → **0.00%** | **100.00%** | **0** |
| 13–14 | 0.00% | 0.00% | 0.00% | 99.00% → **0.00%** | **100.00%** | **0** |
| 15 | 0.00% | 0.00% | 0.00% | 94.00% → **0.00%** | **100.00%** | **0** |
| 16 | 0.00% | 0.00% | 0.00% | 90.00% → **0.00%** | **100.00%** | **0** |

*Evidence class: compiled host C-engine simulation; not physical hardware measurement.*

---

## 4. ARM Target Build & Static Stack Safety

- **ELF:** `firmware/build-stack-audit/aegismem_stm32l432.elf` (xPack GNU Arm Embedded GCC 15.2.1 `20251203`, Ninja)
- `.isr_vector`: `0x08000000`, 64 B (`MSP[0]=0x20010000`, `Reset[1]=0x08000055`, `SysTick[15]=0x08001041`)
- `.text`: `0x08000040`, 11,472 B
- `.golden_core`: `0x0803C000`, 80 B (linker-reserved integrity anchor, **not** an executable bootloader and **not** WRP-protected)
- `.data`: 0 B, `.bss`: 8 B (`0x20000000..0x20000008`), zero-heap policy verified
- **MSP stack:** 8,192 B (`0x2000E000..0x20010000`); worst-case reviewed static path `tick_relocate_write_hal` = **3,524 B** (3,420 B thread + 0 B `SysTick_Handler` + 104 B Cortex-M4F extended exception frame) → **4,668 B spare**
- **Result:** `check_elf.py` → **PASS** (static analysis only; runtime watermark test still required on hardware)

---

## 5. Verification Summary

- **C99 Core tests (`tests/test_c_core.c`):** 29/29 passed, 0 failed
- **Python unit tests (`python -m unittest discover -s tests -v`):** 51/51 passed, 0 failed
- **M3 sequential campaign (`results/m3_after_fail_closed/`):** 4,800 runs completed, 0 silent corruption, 0% Golden Core fallback
- **ARM ELF & stack-safety check:** PASS (84 `.su` functions, 8 KiB MSP reserved, zero heap/POSIX syscalls)
- **Full host + KiCad suite (`scripts/run_all_tests.py --with-kicad`):** recorded in `results/data/final-autonomous-with-kicad.json`

---

## 6. Unresolved Hardware & Release Blockers

1. **Physical hardware validation not performed:** No NUCLEO-L432KC or Rev A PCB connected; no SWD flash, SPI waveform, current (`R14`), WDI timeout, power-cut HIL, or runtime stack-watermark measurements exist.
2. **Exact BOM MPNs:** `W25Q16JV` module exact IC marking/suffix (`-IQ`/`-JQ` vs `-IM`/`-JM`), `MB85RS64T` marking/RDID verification, and `TPS3828-33DBVR` pull-up/timing verification remain open per `docs/hardware/datasheet-verification.md`.
3. **Executable Golden Core & Flash WRP:** `.golden_core` is an 80-byte CRC-checked integrity anchor, not a standalone executable recovery bootloader, and STM32 Flash WRP option bytes are not programmed.
4. **Rev A PCB DFM:** Custom Rev A PCB is optional/deferred (0.12 mm nominal trace width flagged below JLCPCB-standard 0.127 mm profile minimum).
5. **No hosted web demo deployed:** No deployment credentials/hosting target in this local workspace.
