> **Status correction (2026-12-30):** The former application-data Golden Core safe-mode claim is superseded. The engine has no application fallback state; legacy serialized state 5/task mode 3 are rejected. Critical data now fails closed, while the external Golden sector is only a repairable reference cache. See docs/golden-core-spec.md and docs/final-benchmark-summary.md.

# Independent Critical Engineering Review Audit — AegisMem

**Audited Baseline Commit:** `4573c36`  
**Audit Scope:** C99 core (`c_core/`), unit/integration/sanitizer test suite (`tests/`), Monte Carlo experiment harness & plots (`experiments/`, `results/`), CI/CD & build scripts (`.github/workflows/ci.yml`, `Makefile`, `build.sh`), hardware design & datasheets (`hardware/`), and documentation consistency (`docs/`, `README.md`).

---

## 1. Summary of Findings & Fixes Applied

Every issue below was identified during an independent line-by-line review of commit `4573c36`, fixed directly in source, and verified with new regression tests and a clean end-to-end rebuild.

| # | Area | Finding (Concrete Bug / Discrepancy) | Severity | Fix Applied & Verification |
| :-: | :--- | :--- | :---: | :--- |
| 1 | `c_core/src/aegismem_journal.c` | **`uint32_t` sequence-number wraparound bug:** `aegis_journal_load()` compared `copies[s].seq_num > best_seq`. If `seq_num` wrapped from `0xFFFFFFFFU` to `0x00000000U` across a torn commit, recovery would choose the *stale* `0xFFFFFFFFU` copy and overwrite the fresher `0x00000000U` copy. | High | Replaced with modular signed difference `(int32_t)(copies[s].seq_num - best_seq) > 0`. Verified by new regression test `test_journal_seq_num_wraparound`. |
| 2 | `c_core/src/aegismem_journal.c` | **Uninitialized struct padding in CRC32C:** `aegis_journal_compute_crc()` hashes `offsetof(aegis_fault_map_t, record_crc32c)` bytes including `_pad[2]` and `tasks[t]._pad[3]`. If any caller committed a struct without prior `memset`, arbitrary padding bytes could cause non-deterministic CRCs. | Medium | Explicitly zeroed `map->_pad` and `map->tasks[t]._pad` in `aegis_journal_commit()` before computing CRC32C. Verified by `test_journal_uninitialized_padding_normalized`. |
| 3 | c_core/src/aegismem_engine.c | Legacy Golden safe-mode assumption: state 5 was previously described as an application fallback, but no engine path ever provided a valid application image through it. | High | State 5 is now reserved and rejected; Golden block 0 remains only a repairable reference cache. Critical task exhaustion is sticky fail-closed with diagnostic telemetry. The 80-byte MCU anchor is not executable recovery firmware. |
| 4 | `c_core/src/aegismem_engine.c` | **`uint8_t fail_count` wraparound & ignored init errors:** `fail_count[b]++` could wrap from 255 to 0 under extreme repeated faults, and `aegis_engine_init()` cast `write_and_verify_block()` return values to `(void)`. | Low | Added `saturate_inc_u8()` helper (clamps at 255) and propagated `write_and_verify_block()` errors in `aegis_engine_init()`. |
| 5 | `.github/workflows/ci.yml` | **PEP 668 CI failure on `ubuntu-latest`:** Bare `python3 -m pip install matplotlib` fails on Ubuntu 24.04 (`error: externally-managed-environment`) without an isolated Python setup. | High | Added `actions/setup-python@v5` (`python-version: '3.12'`) before installing `matplotlib`. Stored at `ci/github-actions-ci.yml` because the CLI OAuth token lacks GitHub's `workflow` scope (copy to `.github/workflows/ci.yml` via GitHub UI to activate Actions). |
| 6 | `Makefile` | **Broken `coverage` target path & incomplete `clean`:** GCC 11+ writes `.gcda`/`.gcno` under `tests/test_c_core_cov-aegismem_*.gcda`, causing `make coverage` to miss coverage data and `make clean` to leave `tests/*.gcda`. | Medium | Updated `coverage` target to read `tests/test_c_core_cov-aegismem_*.gcda` (with fallback) and updated `clean` to remove `tests/*.gcda tests/*.gcno`. |
| 7 | `experiments/run_experiments.py` & Plots | **Right-edge text clipping in 2 PNG plots:** Visual inspection of `results/plots/recovery_latency_dist.png` and `results/plots/power_loss_integrity.png` revealed clipped right edges on the x-axis label and subtitle. | Medium | Tightened labels and added `bbox_inches="tight", pad_inches=0.15`; regenerated all plots and visually verified zero clipping or overlap. |
| 8 | `hardware/hardware-architecture.md` | **Understated worst-case relocation latency:** Section 5 stated 1-block relocation was `< 450 ms worst-case`, overlooking that permanent-fault recovery performs **2 sector erases** (1 probe erase + 1 spare erase) at `tSE max = 400 ms` each (`~810 ms` worst-case). | Medium | Corrected worst-case calculation to `~810 ms` (still safely < 1,600 ms TPS3823 `WDI` timeout) and documented kicking `WDI_PULSE` before each sector erase. |
| 9 | `docs/evidence-report.md`, `docs/design-overview.md` | **Post-fix test count & coverage sync:** Updated references from `11/11` tests and `91.70%` line coverage to match the post-review verified run (**15/15** tests, **91.14%** line coverage across 711 lines). | Low | Synced both documents directly against the regenerated `./build.sh` output. |

---

## 2. Verified Assumptions & Design Notes

- **Hamming(72,64) SECDED & CRC32C:** Verified exact power-of-two parity positions (1, 2, 4, 8, 16, 32, 64), bit-7 overall even parity across all 71 bits, single-bit correction on every data bit (0..63) and every ECC bit (0..7) including overall parity bit 7, double-bit detection across 200+ bit pairs, and RFC 3720 CRC32C check vector `0xE3069283`.
- **Destructive `0xAA/0x55` Probing Safety:** Confirmed `probe_block_for_stuck_at()` is *only* called after a block fails SECDED/CRC verification (and after single-bit SECDED scrub write-back fails), never on healthy live blocks.
- **Fairness of Baselines:** Confirmed `experiments/run_experiments.py` drives the real compiled `c_core/libaegismem.so` via `ctypes` with fixed seeds (`20260401`, `20260402`). Note that `AEGIS_MODE_WATCHDOG` only marks `SYS_CRASHED` when a *critical* task hits a permanent fault (a conservative/generous model for Watchdog; a single-MCU watchdog that resets on any hung task would have even lower survival).
- **Simulator vs. On-MCU SRAM Footprint:** `sizeof(aegis_engine_t) = 19,688 B` includes the in-RAM simulated NOR Flash & FRAM arrays (`aegis_sim_hal_t`); on a physical STM32L432KC where Flash and FRAM live in external chips, on-MCU SRAM footprint is `< 2 KB` (`aegis_fault_map_t` 112 B + 1 block scratch buffer + metrics + stack).
- **Honest Separation of Simulated vs. Hardware Claims:** All simulated latency/survival metrics, datasheet-calculated power budgets (~0.276 W peak), and future physical hardware bench validation are clearly distinguished across `README.md`, `results/SUMMARY.md`, `docs/evidence-report.md`, and `hardware/hardware-architecture.md`.

---

## 3. Final Post-Review Verification Results

All checks were re-executed from scratch after applying every fix above:

- **Strict C99 Compilation & Static Analysis (`./build.sh` + `gcc -fanalyzer`):**
  - `-std=c99 -O2 -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion`: **0 warnings, 0 errors**
  - `gcc -fanalyzer`: **0 warnings, 0 errors**
- **C99 Unit & Integration Tests (`./tests/test_c_core`):** **15/15 passed, 0 failed** (including 4 new regression tests: `test_journal_seq_num_wraparound`, `test_journal_uninitialized_padding_normalized`, `test_both_active_and_backup_dead_simultaneously`, `test_golden_core_secded_scrub_and_unrecoverable_honesty`)
- **AddressSanitizer + UndefinedBehaviorSanitizer (`./tests/test_c_core_asan`):** **15/15 passed, 0 memory/UB errors**
- **gcov Line Coverage:** **91.14% of 711 lines**
  - `aegismem_ecc.c`: **92.55%** (94 lines)
  - `aegismem_engine.c`: **91.40%** (442 lines)
  - `aegismem_journal.c`: **91.67%** (60 lines)
  - `aegismem_sim_hal.c`: **88.70%** (115 lines)
- **Python Beginner Simulator Tests (`python3 -m unittest discover -s tests -v`):** **29/29 passed, 0 failed**
- **Reproducible Monte Carlo Suite (`python3 experiments/run_experiments.py`):** Completed cleanly; all CSV, JSON, log, `results/SUMMARY.md`, and 4 PNG plot artifacts regenerated and visually verified.
