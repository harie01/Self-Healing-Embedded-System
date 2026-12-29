> **Status correction (2026-12-29):** Section 1 below records a historical reproduction claim, but it is not currently reproducible from this checkout. The expected archived DLL (SHA-256 `095d82b8...`) is missing, and the tracked 1,800/900 CSV files do not have the historical hashes cited below. The 900-row semantic comparison remains unverified. Do not cite the old section as a current verified reproduction. A separately versioned source-built benchmark is recorded at [M2 current-source benchmark provenance](audit/m2-current-source-benchmark-2026-12-29.md); it does not replace or repair the historical artifacts. Its exact archived source-built DLL and current campaigns can be checked with `python experiments/verify_m2_current_source.py --replay`.

# Benchmark recovery and repeated-fault results

Evidence class for everything in this document: **compiled host C-engine simulation**
(`libaegismem`, built from `c_core/`). No physical hardware was used. Latencies are
model-derived, not MCU measurements.

## 1. M2 harness recovered and reproduced

`experiments/run_m2_comparative.py` was an empty (0-byte) file in the repository. It was
reconstructed from the archived Python 3.12 bytecode (`experiments/__pycache__/`), then checked
against the archived campaigns.

| Campaign | Archived raw CSV SHA-256 | Regenerated | Result |
|---|---|---|---|
| 1,800 trials (seed 20261229) | `B188D352…802C` | byte-identical | 0 mismatched rows |
| 900 trials (seed 20261228) | `1D9D9165…A127` | byte-identical | 0 mismatched rows |

`summary.json` and `REPORT.md` also reproduce (only the generation timestamp and platform fields
differ). The library hash in the archive (`095d82b8…`) matches `c_core/libaegismem.dll`.
Build the library from source with a different compiler and the outputs differ, so the
library must be built with the same toolchain as the archive to reproduce it byte-for-byte.

Reproduce:

```
python experiments/build_library.py
python experiments/verify_m2_reproduction.py          # both campaigns, exit 0 = exact
python -m unittest tests.test_m2_reproduction -v      # fast subset (first 2 trials)
```

### Discrepancy: `active_and_backup_corrupt`

The bytecode of the `active_and_backup_corrupt` branch calls `force_stuck_opposite_reference()`.
A stuck-at model produces the archived outcome in only about 21 of 100 trials. The archived data
is reproduced exactly (100/100, every field) by a deterministic double-bit XOR flip in the active
block (1) and the backup block (5). The reconstruction uses the XOR form, because it matches the
archived data. The two code paths cannot both have produced the archive. The original source
for this branch should be recovered from another copy if one exists.

Variant search (aegismem, 100 trials, match on every field):

| Variant | Matches |
|---|---|
| Stuck-at on blocks 1 and 5 (bytecode reading) | 21/100 |
| XOR on block 1 only | 0/100 |
| XOR on blocks 1 and 5 | **100/100** |

## 2. Repeated permanent faults (M3)

`experiments/run_m3_sequential.py` applies k consecutive stuck-opposite faults to whichever block
currently serves task 0, ticking the engine after each. A fault counts as applied only if the
block fails verification just before its tick. Recovery requires telemetry alive and the final
active block verifying against the factory reference. Seeds are paired across architectures.

Results (100 trials per k, from `results/m3_sequential/`):

| k | AegisMem survives | AegisMem flagged golden fallback | AegisMem fail-closed | Dual-bank survives |
|---|---|---|---|---|
| 1–9 | 100% | 0% | 0% | 100% at k=1, 0% at k≥2 |
| 10 | 0% | 100% | 0% | 0% |
| 11 | 0% | 100% | 0% | 0% |
| 12 | 0% | 98% | 2% | 0% |
| 13 | 0% | 99% | 1% | 0% |
| 14 | 0% | 99% | 1% | 0% |
| 15 | 0% | 94% | 6% | 0% |
| 16 | 0% | 90% | 10% | 0% |

Watchdog-only survives no fault (0% at every k).

**Classification.** "Flagged golden fallback" means telemetry is alive, the task's data no longer
verifies, and the engine reports `SYS_GOLDEN_CORE_SAFE_MODE` (state 5). "Silent corruption" would
be telemetry alive, data wrong, and no safe-mode flag. There were **zero** silent corruptions in
every configuration.

**What this shows.**

- AegisMem relocates to a fresh spare for each fault. It absorbs up to nine consecutive permanent
  faults, shedding a lower-priority task at the point the spare pool runs low (see the k=8 trace).
- Dual-bank survives one fault. Its backup is consumed by the first fault, so the second is fatal.
  This is inherent to two copies and is not a defect of the baseline.
- After exhaustion, AegisMem does **not** fail closed for task data. It repoints the critical task
  at the Golden Core (block 0), which holds the factory image, and reports safe mode. That is
  safer than unflagged corruption, but it still serves the wrong data to an application that does
  not check the system state. The brief requires fail-closed behaviour when recovery is impossible.

**Decision required (Claude-owned, not yet implemented).** Options:

1. For data tasks with no spare, mark the task invalid and drop to fail-closed. Keep the golden
   fallback only for control code.
2. Keep the golden fallback, but make the application contract explicit and tested.

Option 1 is recommended. Changing it alters the engine and needs its own regression tests.

## 3. Fairness and limits

- **Storage overhead is not normalised.** Dual-bank uses 2 blocks per task. AegisMem uses 16
  logical blocks in total, including the Golden Core and spares. Overhead must be reported before
  any comparison is claimed as fair.
- **Baselines are incomplete.** Missing: ECC/scrub-only, and an N-copy (for example triple-copy)
  baseline. Without an N-copy baseline, the advantage at k ≥ 3 is not isolated from simple
  redundancy.
- **Fault model is simulated.** Stuck-at faults are injected through the FFI into a model. They are
  not physical memory failures.
- **Latency comparisons are not yet valid.** Dual-bank's switch is far faster (about 2.4 ms against
  78–140 ms for AegisMem in M2). The reason (a full verified relocation against a single pointer
  swap) is a real trade-off, not a measurement artefact, but it has not been measured on hardware.

## 4. Not yet done

- ECC/scrub-only and N-copy baselines.
- Journal-corruption and interrupted-relocation sweeps (`fram_corrupt` exists in the FFI).
- Power-loss at every critical transition, beyond the existing C-level tests.
- Storage and energy overhead normalisation.
- Decision on the exhaustion behaviour (section 2).
- Firmware, hardware, KiCad and presentation stages (not started in this work).
## 5. Reproduction conditions

- `experiments/verify_m2_reproduction.py` refuses to report a pass unless the library binary
  matches the archived library hash (`095d82b8…`). A rebuilt library that differs is a separate
  campaign, not a reproduction.
- At the time of writing, `c_core/include/aegismem_hal.h`, `c_core/src/aegismem_cli.c` and
  `c_core/src/aegismem_sim_hal.c` have uncommitted edits made by another contributor. The
  engine (`aegismem_engine.c`) is unchanged. A rebuild from those edits must be re-verified
  before any result is claimed against the archive.

## 6. Spare-exhaustion fix (approved policy: application data fails closed)

Decision (approved): application data must fail closed when no verified spare remains. Golden Core
is restricted to trusted recovery and control code.

What changed in the engine (`c_core/`):

- `TASK_FAILED_CLOSED` (5) and `SYS_FAIL_CLOSED` (7) added; existing values are unchanged.
- Critical application data with no spare is marked `TASK_FAILED_CLOSED` and never mapped to
  Golden Core. Its backup mapping, expected CRC and last known location are preserved. The failure
  is persisted to the journal.
- `aegis_engine_tick()` returns `AEGIS_ERR_NO_SPARE` on the transition and on every later tick while
  the state persists. Other tasks are still processed and telemetry is still encoded.
- Failed tasks are skipped by ticks and cold boot, so a failure cannot be converted into a success.
- The journal validator accepts the new mode and state, and rejects any task mapped to block 0.
- Golden Core integrity is still checked while fail-closed.

Before/after, 100 paired trials per k (`results/m3_before_exhaustion_fix` vs
`results/m3_after_exhaustion_fix`):

| k | AegisMem before | AegisMem after | Silent before / after |
|---|---|---|---|
| 1–9 | 100% survive | 100% survive | 0 / 0 |
| 10 | safe mode (state 5), telemetry alive | explicit fail-closed (state 7), `NO_SPARE` every tick | 0 / 0 |
| 12, 16 | safe mode in 90–98% | explicit fail-closed in 100% | 0 / 0 |

Dual-bank is unchanged (survives only k=1). Golden-core safe mode is no longer entered for data.

Regression evidence:

- C suite (`-Werror`, strict C99): 29/29, including eight new tests covering normal recovery,
  critical and non-critical exhaustion, backup and golden preservation, repeated faults, restart,
  and no silent corruption.
- M2 reproduction: the archived raw CSVs still reproduce exactly against the **preserved archived
  binary** (`results/m2/archive/libaegismem_archived_095d82b8.dll`). The new engine also produces
  identical raw CSVs for both campaigns (`results/m2_postfix_engine`). The archived campaigns
  are not overwritten.
- Python suite: 51/51.

The engine source hash changed after archival (`09abcbb1` to `c19c34e5`). The verifier reports
this as an explanation, not a failure, because the behavioural evidence (raw CSV) is what decides
reproduction.

## 7. Firmware consequence of fail-closed (regression found and fixed)

The engine change initially broke the target: `aegis_engine_tick()` now returns
`AEGIS_ERR_NO_SPARE` in the fail-closed state, and the main loop only serviced the watchdog after an
`OK` tick. The board would have reset-looped after exhaustion.

Fix: `firmware/src/health_policy.c` decides watchdog servicing. An `OK` tick services the watchdog
unless the controller has crashed. A `NO_SPARE` tick in the fail-closed state services it too, so
the controller stays alive and visibly degraded (fault LED, telemetry). Any other error stops
servicing.

Evidence: `firmware/tests/test_health_policy.c` (7/7), `firmware/tests/test_firmware_drivers.c`
(6/6), ARM build with `-Werror` (text 12,076 B, BSS 28 B), C suite 29/29, Python 51/51.

Limit: these are host and cross-compile results. The reset-loop behaviour has not been observed
on a board.

## 8. Independent review of the fail-closed change (second pass)

Findings and status:

1. **Boot-time exhaustion could reset-loop the board (fixed).** `aegis_engine_cold_boot_storage()`
   returned `NO_SPARE` straight out of its relocation loop, and the firmware treated any non-`OK`
   boot as an unusable engine, so it never serviced the watchdog. The loop now records `NO_SPARE`,
   finishes checking the remaining tasks, and returns it. `aegis_boot_result_is_usable()` in
   `firmware/src/health_policy.c` defines which boot results are usable (`OK` or `NO_SPARE`).
   Regression: `test_boot_time_exhaustion_is_explicit_and_not_fatal`.
   The test scenario damages only free spares and other tasks' active blocks, keeping every backup
   intact. Damaging all backups instead crashes the controller, which is the correct behaviour when
   no recovery source remains, but it isn't the spare-path case.

2. **Shared firmware and HAL changes reviewed.** The Hi-Z watchdog test still exists (moved to
   `test_firmware_drivers.c`, line 330). The watchdog timeout constant was renamed to
   `BOARD_EXTERNAL_WATCHDOG_TIMEOUT_MS` and `device_profiles.c` covers TPS3823 (push-pull) and
   TPS3828 (open-drain). The **reset polarity** differs between these parts, so any firmware or
   carrier path that assumes one must be checked against the datasheet of the part actually fitted.
   The torn-write model in `aegismem_sim_hal.c` was replaced by a NOR-style partial CRC program
   (1→0 only). The C tests exercise it and pass. No archived M2 or M3 scenario reaches the
   torn-write path, so results are unchanged.

3. **Evidence refreshed against the current sources.** Library SHA `89601CDC…`. M2 raw CSVs for both
   campaigns match the archive exactly (`results/m2_current_library`). M3 rows are identical to the
   fail-closed run (`results/m3_current_library`).

Current test status: C engine 30/30 (strict `-Werror`), health policy checks pass, firmware driver
tests 6/6, ARM build 12,092 B text / 28 B BSS, Python 51/51, M2 reproduction pass.

## 9. 2026-12-29 M2 artifact-provenance correction

The historical table in section 1 records hashes of regenerated campaign output. The current
tracked 1,800-trial and 900-trial CSVs have different byte hashes. The supplied prior-session
comparison reports zero parsed-row differences for the 1,800-trial output, but the archived DLL
and original byte stream are not present in this checkout, so the exact serialization difference
cannot be established here. The 900-trial semantic comparison remains unverified. See
docs/audit/m2-artifact-provenance-2026-12-29.md; do not treat the old byte-identical claim as
re-verified until the archived binary and source artifacts are restored.
