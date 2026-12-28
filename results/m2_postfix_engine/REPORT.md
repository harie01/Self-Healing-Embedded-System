# M2 Comparative Fault Campaign

- Generated UTC: 2026-12-28T11:04:05.610781+00:00
- Runs: 1800 (100 per scenario per architecture)
- Seed base: 20261229; each scenario seed is reused across all three modes.
- Evidence boundary: compiled host C-engine simulation. Latencies are model-derived, not MCU measurements.
- Engine source SHA-256: c19c34e53c88f47b09efcbc13d69719a1a6368d78c06aadee47273781369753d

| Scenario | Architecture | Recovery success | Fail-closed | Data verified | Silent corruption | p50 us | p95 us | Max us | Mean erase delta | Journal commits |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| active_and_backup_corrupt | aegismem | 0.0% | 100.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| active_and_backup_corrupt | dual_bank | 0.0% | 100.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| active_and_backup_corrupt | watchdog_only | 0.0% | 100.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| bad_first_spare | aegismem | 100.0% | 0.0% | 100.0% | 0 | 140330 | 140330 | 140330 | 2.00 | 4.00 |
| bad_first_spare | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 2425 | 2425 | 2425 | 0.00 | 1.00 |
| bad_first_spare | watchdog_only | 0.0% | 100.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| double_bit_transient | aegismem | 100.0% | 0.0% | 100.0% | 0 | 78130 | 78130 | 78130 | 1.00 | 3.00 |
| double_bit_transient | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 2425 | 2425 | 2425 | 0.00 | 1.00 |
| double_bit_transient | watchdog_only | 0.0% | 100.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| permanent_stuck_at | aegismem | 100.0% | 0.0% | 100.0% | 0 | 78130 | 78130 | 78130 | 1.00 | 3.00 |
| permanent_stuck_at | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 2425 | 2425 | 2425 | 0.00 | 1.00 |
| permanent_stuck_at | watchdog_only | 0.0% | 100.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| single_bit_transient | aegismem | 100.0% | 0.0% | 100.0% | 0 | 78130 | 78130 | 78130 | 1.00 | 3.00 |
| single_bit_transient | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 2425 | 2425 | 2425 | 0.00 | 1.00 |
| single_bit_transient | watchdog_only | 0.0% | 100.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |
| two_critical_blocks | aegismem | 100.0% | 0.0% | 100.0% | 0 | 78130 | 78130 | 78130 | 2.00 | 5.00 |
| two_critical_blocks | dual_bank | 100.0% | 0.0% | 100.0% | 0 | 2425 | 2425 | 2425 | 0.00 | 1.00 |
| two_critical_blocks | watchdog_only | 0.0% | 100.0% | 0.0% | 0 | n/a | n/a | n/a | 0.00 | 1.00 |

## Interpretation rules

- Recovery success requires live telemetry and every targeted active task block to decode exactly to the factory reference image with the expected stored CRC.
- Fail-closed requires telemetry unavailable and target data not verified.
- Silent corruption means telemetry remains alive while target data fails reference verification.
- active_and_backup_corrupt is deliberately unrecoverable; the correct result is fail-closed, not recovery.
- Erase delta counts modeled sector erases; it is not byte-write, energy or endurance measurement.
- Watchdog-only and dual-bank are software baselines in this same C engine, not commercial product measurements.

## Artifacts

- raw_trials.csv: one row per trial and architecture.
- summary.json: metrics, seed schedule, source/library hashes and environment.
