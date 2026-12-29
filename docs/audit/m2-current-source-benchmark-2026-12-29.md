# M2 current-source benchmark provenance ? 2026-12-29

> This is a new source-built benchmark baseline. It does not restore or reproduce the missing historical DLL.

## Build identity

- Compiler: `gcc (Rev7, Built by MSYS2 project) 16.2.0`
- Source-built library SHA-256: `01272f283b4e18a0d223a56696b37b3e94cf7786c2926fa54b7f07915874daad`
- Library archive: `results/m2/current_source_2026-12-29/archive/libaegismem_source_build_01272f28.dll`
- Runner SHA-256: `df6aeeba732f0075903c08491fbcf52e020b97a1786878acd44e66db52f1ace6`
- Build flags: `-std=c99 -O2 -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion -shared`
- Per-file source hashes, command and environment are in `build_manifest.json`.

## Corrected trial semantics

- Each trial continues across health ticks while the engine returns `AEGIS_ERR_RECOVERY_PENDING` (`-12`).
- The loop is bounded at 64 health cycles. Exhausting the bound is explicitly incomplete and cannot count as recovery success.
- `SYS_FAIL_CLOSED` / `TASK_FAILED_CLOSED` is explicit fail-closed even when diagnostic telemetry remains alive.
- `SYS_CRASHED` or unavailable diagnostics is recorded separately as a hard crash.
- Silent corruption is only counted when diagnostics remain alive, target data fails verification, and the engine has not declared fail-closed or crashed.
- Full-trial latency uses simulated engine time across all health cycles, not the last relocation sub-step.

## Results

### 1,800-trial campaign

- Trials: 1800
- Seed base: `20261229`
- CSV SHA-256: `859a45418e8259fe941af59bed637fe8a063612a7586bb1209db3ed117704b34`

| Scenario | Architecture | Recovery success | Explicit fail-closed | Hard crashes | Silent corruption | Pending bound exhausted | p50 simulated ?s | p95 simulated ?s |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| active_and_backup_corrupt | aegismem | 0.0% | 0.0% | 100 | 0 | 0 | n/a | n/a |
| active_and_backup_corrupt | dual_bank | 0.0% | 0.0% | 100 | 0 | 0 | n/a | n/a |
| active_and_backup_corrupt | watchdog_only | 0.0% | 0.0% | 100 | 0 | 0 | n/a | n/a |
| bad_first_spare | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 230169 | 230169 |
| bad_first_spare | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 12125 | 12125 |
| bad_first_spare | watchdog_only | 0.0% | 0.0% | 100 | 0 | 0 | n/a | n/a |
| double_bit_transient | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 139996 | 140022 |
| double_bit_transient | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 12125 | 12125 |
| double_bit_transient | watchdog_only | 0.0% | 0.0% | 100 | 0 | 0 | n/a | n/a |
| permanent_stuck_at | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 140051 | 140051 |
| permanent_stuck_at | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 12125 | 12125 |
| permanent_stuck_at | watchdog_only | 0.0% | 0.0% | 100 | 0 | 0 | n/a | n/a |
| single_bit_transient | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 140051 | 140051 |
| single_bit_transient | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 12125 | 12125 |
| single_bit_transient | watchdog_only | 0.0% | 0.0% | 100 | 0 | 0 | n/a | n/a |
| two_critical_blocks | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 272635 | 272635 |
| two_critical_blocks | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 14550 | 14550 |
| two_critical_blocks | watchdog_only | 0.0% | 0.0% | 100 | 0 | 0 | n/a | n/a |

### 900-trial campaign

- Trials: 900
- Seed base: `20261228`
- CSV SHA-256: `35c1e5ccf6762a0300559866d1e1b840f71cb858c670d5ac5ea494769d6950f1`

| Scenario | Architecture | Recovery success | Explicit fail-closed | Hard crashes | Silent corruption | Pending bound exhausted | p50 simulated ?s | p95 simulated ?s |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| active_and_backup_corrupt | aegismem | 0.0% | 0.0% | 50 | 0 | 0 | n/a | n/a |
| active_and_backup_corrupt | dual_bank | 0.0% | 0.0% | 50 | 0 | 0 | n/a | n/a |
| active_and_backup_corrupt | watchdog_only | 0.0% | 0.0% | 50 | 0 | 0 | n/a | n/a |
| bad_first_spare | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 230169 | 230169 |
| bad_first_spare | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 12125 | 12125 |
| bad_first_spare | watchdog_only | 0.0% | 0.0% | 50 | 0 | 0 | n/a | n/a |
| double_bit_transient | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 139994 | 140020 |
| double_bit_transient | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 12125 | 12125 |
| double_bit_transient | watchdog_only | 0.0% | 0.0% | 50 | 0 | 0 | n/a | n/a |
| permanent_stuck_at | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 140051 | 140051 |
| permanent_stuck_at | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 12125 | 12125 |
| permanent_stuck_at | watchdog_only | 0.0% | 0.0% | 50 | 0 | 0 | n/a | n/a |
| single_bit_transient | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 140051 | 140051 |
| single_bit_transient | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 12125 | 12125 |
| single_bit_transient | watchdog_only | 0.0% | 0.0% | 50 | 0 | 0 | n/a | n/a |
| two_critical_blocks | aegismem | 100.0% | 0.0% | 0 | 0 | 0 | 272635 | 272635 |
| two_critical_blocks | dual_bank | 100.0% | 0.0% | 0 | 0 | 0 | 14550 | 14550 |
| two_critical_blocks | watchdog_only | 0.0% | 0.0% | 50 | 0 | 0 | n/a | n/a |

## Comparative interpretation

Across the five recoverable scenarios, AegisMem and the software dual-bank baseline both reached 100% verified recovery in this campaign. This M2 set therefore does **not** demonstrate a recovery-success-rate advantage over the simple dual-bank model. The measurable trade-off is cost: AegisMem's modeled p95 recovery time is approximately 140 ms for single/double-bit and permanent-fault cases, 230 ms with a bad first spare, and 273 ms for two critical blocks. The dual-bank model is approximately 12.1 ms for the first four cases and 14.6 ms for two critical blocks. AegisMem also performs about 5?9 journal commits and 1?2 modeled erases per recoverable trial, versus one journal commit and no erase for the dual-bank model.

Those are model-derived numbers, not hardware timing. They show that the journal, verified relocation and wear policy add latency and write cost. The defensible differentiator is transactional persistence across interrupted recovery, repeated-fault handling and explicit failure policy?not faster recovery or higher success on this limited M2 scenario set. The next optimization target is reducing journal/write overhead without weakening power-cut invariants; any watchdog timing claim still requires physical STM32/NOR/FeRAM/WDI measurements.

## Reproduction verification

- `python experiments/verify_m2_current_source.py`: validates archived DLL, source hashes, CSVs, summaries and reports against the manifest.
- `python experiments/verify_m2_current_source.py --replay`: reruns both campaigns from the exact archived DLL and checks all parsed rows, summary metrics and reports.

## Historical M2 provenance remains unresolved

- Expected archived library SHA-256: `095d82b8dff07a765e51c0e8a1b2e83ca01c8bec1c9e4b51a93e694a32cf5cc6`; the DLL is absent.
- Current tracked 1,800-row CSV SHA-256: `cedf33289e70c6074c3cb9bc06e880973608bef179a7cc38119a6dc669ac1906`; historical recorded hash begins `B188D352`.
- Current tracked 900-row CSV SHA-256: `7f08aa6c2dae4c311fb50eb1559b3620b0d50f5d2d8e66b01bca06fb8d7d09bc`; historical recorded hash begins `1D9D9165`.
- A prior-session claim of 1,800-row semantic equality using the archived DLL is not independently reproducible from the current checkout. The 900-row semantic comparison against that DLL remains unverified.
- Do not overwrite the historical datasets or claim the current-source baseline repairs the old artifact chain.

## Evidence limits

All results are host simulation. They do not validate STM32 runtime, real NOR/FeRAM power-fail behaviour, external watchdog timing, electrical margins, physical stack watermark, thermal performance or manufacturing quality. The two comparison architectures are software baselines in the same engine, not commercial implementations.
