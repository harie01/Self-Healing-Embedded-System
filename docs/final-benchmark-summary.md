# M3 sequential-fault campaign ? current source (2026-12-30)

**Evidence class: SIMULATION ONLY**

## Reproducibility

- Evidence class: compiled host C-engine simulation; not physical measurement.
- Trials: **2,700 paired runs** (100 trials ? 9 fault depths ? 3 architectures).
- Seed base: 20261230; each architecture receives the same seed and word/bit schedule.
- Fault model: one stuck-opposite-reference bit is injected into the currently active task-0 block before each engine tick.
- Fault schedule conformance: 100% in all groups.
- Silent-corruption count: 0 in all AegisMem groups.
- Library SHA-256: a6fa038cb37d8fe4fa19eb0101c3c1f31f6ee3cc4bb9250510cb02c0224741ba.
- Raw CSV SHA-256: 5d862f26a617e9f7f16de7eda8b0bf0f28eaeb0824a6e2c0154f4814438675b1.
- Manifest: results/m3_current_source_20261230_final/summary.json.
- Verification: python experiments/verify_m3_current_source.py --dir results/m3_current_source_20261230_final.

## Results

| k | AegisMem API data | Raw active clean | ECC-corrected data served | Mean relocations | p95 model latency (ms) | Dual-bank data | Watchdog-only data |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 100.00% | 0.00% | 100.00% | 0.00 | 10.134 | 100.00% | 0.00% |
| 2 | 100.00% | 0.00% | 100.00% | 0.00 | 17.779 | 0.00% | 0.00% |
| 3 | 100.00% | 100.00% | 0.00% | 1.00 | 59.249 | 0.00% | 0.00% |
| 4 | 100.00% | 0.00% | 100.00% | 1.00 | 66.894 | 0.00% | 0.00% |
| 5 | 100.00% | 0.00% | 100.00% | 1.00 | 74.539 | 0.00% | 0.00% |
| 6 | 100.00% | 100.00% | 0.00% | 2.00 | 116.009 | 0.00% | 0.00% |
| 7 | 100.00% | 0.00% | 100.00% | 2.00 | 123.654 | 0.00% | 0.00% |
| 8 | 100.00% | 0.00% | 100.00% | 2.00 | 131.299 | 0.00% | 0.00% |
| 9 | 100.00% | 100.00% | 0.00% | 3.00 | 172.769 | 0.00% | 0.00% |

The 9-event run averages **3 completed relocations**, not 9. The engine accumulates correctable events against a per-block threshold; a relocation occurs only when that threshold is reached. At fault depths 1?2, corrected application data remains available without relocation. This is expected thresholded behaviour, not a missing-fault result: the verifier confirms every scheduled event was applied.

## Interpretation and limits

- AegisMem API availability means the application read path returned CRC/ECC-verified data or an explicitly valid result for the tested scenario. It does not mean the raw active block remained clean.
- The dual-bank and watchdog baselines are simple comparators; they do not have equal storage capacity or identical ECC policy. This is not an equal-storage N-copy benchmark and does not isolate the benefit of recovery policy from extra storage.
- This is one sequential workload on task 0. It is not random simultaneous fault placement across every task, not an independent failure-domain test, and not physical evidence.
- Model latency is deterministic simulated time, not a measured STM32L432 cycle distribution. The 0.9 s minimum TPS3828 window still requires target measurement under the worst-case transaction.
- No physical power-cut, brownout, EMC, retention, endurance or thermal claim follows from this campaign.

## Reproduction

    python experiments/run_m3_sequential.py --trials 100 --max-faults 9 --seed 20261230 --out results/m3_current_source_20261230_final
    python experiments/verify_m3_current_source.py --dir results/m3_current_source_20261230_final
