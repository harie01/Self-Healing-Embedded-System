# EC-02 Round 1 Alignment & B2-M Engineering Summary

**Competition:** Design Hacks 2026 — Track: ECE | **Problem Statement:** EC-02 (*Self-Healing Embedded Systems When Memory Hardware Fails Permanently*)
**Architecture:** AegisMem Rev B2-M (STM32L432KC + W25Q16RVCNJM NOR + 3-domain FRAM quorum: `R0` SPI3, `R1` SPI1, `R2` I2C1 + TPS3828-33 supervisor)

## 1. Requirement-to-Evidence Mapping

| EC-02 Requirement | Implementation in `challenge` | Verification Evidence |
|---|---|---|
| **Low-power (≤ 2 W) COTS platform** | STM32L432KC, W25Q16RVCNJM, 2× MB85RS64TPNF-G-AME2, MB85RC64TA, TPS3828-33 | Datasheet envelope below (~0.28 W typical peak — >7× headroom below 2 W) |
| **Detect permanent stuck-at faults** (beyond single-bit flips) | Hamming(72,64) SECDED + Castagnoli CRC32C + Temporal-Replica Corroboration (TRC, 3-read check) | C99 core suite (65 tests, including exhaustive C ECRG predicate-space coverage) + B2-M three-domain firmware host suite (22/22) |
| **Isolate bad blocks & relocate safely** | Evidence-Convergent Recovery Gate (ECRG) + 2-of-3 physical FRAM quorum + commit-last NOR write-verify | `scripts/verify_ecrg_model.py` (2,048 states, 0 safety violations) + virtual-SPI HIL (51 checks) |
| **Anti-bricking & power-cut safety** | Rollback of RAM task/map state on failed FRAM commit; `AEGIS_ERR_POWER_CUT` propagated unmasked during verify; fail-closed corrupt wear metadata | Fixed & verified across full 20-step suite (`20/20` passed) |
| **Minimal ground bandwidth / safe degraded mode** | Priority task shedding (`CRITICAL > IMPORTANT > OPTIONAL`), compact binary telemetry, sticky `TASK_FAILED_CLOSED` | `firmware/src/main.c` zero-initialized telemetry gate + diagnostic safe mode |

## 2. B2-M Conservative ≤ 2 W Power Budget (Datasheet Envelope)

| Subsystem | Active Estimate @ 3.3 V | Notes |
|---|---|---|
| STM32L432KC (NUCLEO-L432KC core, 4–80 MHz) | ~12–165 mW | Low-power run well under 50 mW; 80 MHz peak worst-case |
| Winbond W25Q16RVCNJM (SPI1 NOR, active erase/prog) | ~50–85 mW | Peak during sector erase (~25 mA max) |
| 2× MB85RS64TPNF-G-AME2 (`R0` SPI3 + `R1` SPI1 FRAM) | ~10–17 mW | Combined active SPI FRAM read/write |
| MB85RC64TA (`R2` I2C1 FRAM) + 4.7 kΩ pull-ups | ~3–5 mW | Active I2C 100 kHz transfer + pull-up draw |
| TI TPS3828-33DBVR Supervisor + status LEDs | ~5–12 mW | Watchdog/reset monitor + indicator LEDs |
| **Total Peak Envelope** | **~0.08–0.28 W** | **~14% of the 2.0 W EC-02 limit (no fabricated board yet; datasheet envelope only)** |

## 3. Code Audit Fixes and Verification

- **`firmware/src/aegismem_phys_hal.c`:** `wear_ensure_initialized` now checks genuine blank (`0xFF`) or all-zero (`0x00`) bytes before initializing wear counters, failing closed (`AEGIS_ERR_JOURNAL_CORRUPT`) on arbitrary corrupt metadata; `journal_write` explicitly checks `len <= sizeof(verify)`; 3-domain null pointer checks cover `fram`, `fram_spi1`, and `fram_i2c`.
- **`c_core/src/aegismem_journal.c`:** Preserves `AEGIS_ERR_POWER_CUT` / `TIMEOUT` / `BUS_ERROR` during write-verify readback instead of masking as `AEGIS_ERR_WRITE_VERIFY_FAIL`; stages mutations in a local `candidate` struct and updates caller `*map` only after quorum commit succeeds (`committed_replicas >= 2U`).
- **`c_core/src/aegismem_engine.c`:** Snapshots and rolls back `task` (and `sys_state`/`tasks_shed` where applicable) if `aegis_journal_commit_storage` fails in `handle_unrecoverable_task` and `relocate_task_aegismem`.
- **`firmware/src/main.c`:** Zero-initializes `pkt` and gates telemetry transmission on `aegis_is_telemetry_alive(&eng)`; preserves specific `AEGIS_ERR_DEVICE_PROFILE` boot errors instead of overwriting with `AEGIS_ERR_BUS_ERROR`.
- **`firmware/src/mb85rc64ta.c`:** Surfaces restore-write failures during `mb85rc64ta_self_test` instead of discarding status.
- **`scripts/verify_ecrg_model.py`:** Exhaustive 2,048-state formal model check confirming 0 safety violations across all ECRG predicate combinations.

## 4. Honest Limitations & Next Hardware Gates

- B2-M is **CAD-verified only**; physical PCB fabrication, oscilloscope WDI/SPI1 timing captures, and runtime stack watermark measurements remain open hardware gates.
- `AEGIS_ECRG_DEFER` intentionally holds off mutation when quorum is lost while transport appears healthy; in permanent quorum-loss scenarios, higher-level mission policy should escalate to safe mode after a bounded retry budget.
- Single MCU and shared 3.3 V rail remain common-cause failure domains; SPI1 is shared by NOR and `R1`.
