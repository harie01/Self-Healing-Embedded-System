# M2 Comparative Fault Campaign

- Generated UTC: 2026-12-29T07:51:26.232964+00:00
- Runs: 1800 (100 per scenario per architecture)
- Seed base: 20261229; each scenario seed is reused across all three modes.
- Evidence boundary: compiled host C-engine simulation. Latencies are model-derived, not MCU measurements.
- Health-cycle policy: repeat ticks while durable recovery returns AEGIS_ERR_RECOVERY_PENDING (-12), up to 64 cycles.
- Recovery latency: total simulated engine time across all health cycles; not MCU wall-clock measurement.
- Engine source SHA-256: 5119e9d9ccf0c738512a1c3bae56a6b0a12831bbf90471c7f18a6c9850e6db6d

| Scenario | Architecture | Recovery success | Fail-closed | Data verified | Silent corruption | p50 us | p95 us | Max us | Mean erase delta | Journal commits |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| active_and_backup_corrupt | aegismem | 0.0% | 0.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| active_and_backup_corrupt | dual_bank | 0.0% | 0.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| active_and_backup_corrupt | watchdog_only | 0.0% | 0.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| bad_first_spare | aegismem | 100.0% | 0.0% | 100.0% | 0 | 230169 | 230169 | 230169 | 2.00 | 7.00 |
| bad_first_spare | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 12125 | 12125 | 12125 | 0.00 | 1.00 |
| bad_first_spare | watchdog_only | 0.0% | 0.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| double_bit_transient | aegismem | 100.0% | 0.0% | 100.0% | 0 | 139996 | 140022 | 140026 | 1.00 | 5.00 |
| double_bit_transient | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 12125 | 12125 | 12125 | 0.00 | 1.00 |
| double_bit_transient | watchdog_only | 0.0% | 0.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| permanent_stuck_at | aegismem | 100.0% | 0.0% | 100.0% | 0 | 140051 | 140051 | 140051 | 1.00 | 5.00 |
| permanent_stuck_at | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 12125 | 12125 | 12125 | 0.00 | 1.00 |
| permanent_stuck_at | watchdog_only | 0.0% | 0.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| single_bit_transient | aegismem | 100.0% | 0.0% | 100.0% | 0 | 140051 | 140051 | 140051 | 1.00 | 5.00 |
| single_bit_transient | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 12125 | 12125 | 12125 | 0.00 | 1.00 |
| single_bit_transient | watchdog_only | 0.0% | 0.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| two_critical_blocks | aegismem | 100.0% | 0.0% | 100.0% | 0 | 272635 | 272635 | 272635 | 2.00 | 9.00 |
| two_critical_blocks | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 14550 | 14550 | 14550 | 0.00 | 1.00 |
| two_critical_blocks | watchdog_only | 0.0% | 0.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |

## Interpretation rules (complete-health-cycle campaign)

- Successful recovery requires diagnostic telemetry, verified reference data for every targeted task, and no explicit fail-closed or hard-crash state.
- Explicit fail-closed means SYS_FAIL_CLOSED or TASK_FAILED_CLOSED. Diagnostics may remain alive in this state; this is not silent corruption.
- Hard crash means SYS_CRASHED or diagnostic telemetry unavailable.
- Silent corruption means diagnostics remain alive, target data fails reference verification, and the engine has not declared the target task/system fail-closed.
- active_and_backup_corrupt is deliberately unrecoverable; explicit fail-closed or hard crash is the correct outcome.
- Recovery-pending is a bounded multi-cycle state, not a final failure. A trial that exhausts 64 cycles is incomplete and must not be counted as a pass.
- Recovery latency is simulated engine time across all health cycles; it is not MCU wall-clock timing.
- Erase delta is a modeled sector-erase count, not a measured endurance or energy result.
- Watchdog-only and dual-bank are software baselines in the same C engine, not commercial product measurements.

## Artifacts

- raw_trials.csv: one row per trial and architecture.
- summary.json: metrics, seed schedule, source/library hashes and environment.


## Health-cycle accounting

- Maximum allowed cycles per trial: 64
- Trials that exhausted the pending-recovery bound: 0
- A non-zero exhaustion count is an incomplete campaign outcome, not a recovery pass.
