> **Current-source supersession (2026-12-30):** Earlier 4,800- and 2,700-trial datasets are historical. The final source-locked campaign is results/m3_current_source_20261230_final (2,700 paired runs, k=1..9); its verifier passes and raw CSV SHA-256 is 5d862f26a617e9f7f16de7eda8b0bf0f28eaeb0824a6e2c0154f4814438675b1. See docs/final-benchmark-summary.md. The 9-fault case averages 3 relocations because of the three-event correction threshold. Host simulation only, not physical evidence.

> **Superseded status correction (2026-12-30):** The M3 campaign recorded below is historical, not current-source acceptance evidence. Its harness did not drain every RECOVERY_PENDING transaction before injecting the next event and used raw-media equality instead of the AegisMem application read API as its success oracle. The corrected 4,800-trial campaign is results/m3_after_transaction_drain/ and is summarized in docs/final-benchmark-summary.md.

# M3 sequential-fault campaign — provenance and interpretation

**Date:** 2026-12-29  
**Scope:** repeated permanent stuck-at faults applied sequentially to the active block serving task 0.  
**Evidence class:** compiled host C-engine simulation. This is not physical hardware evidence.

## Preserved historical campaign

The repository preserves `results/m3_sequential/raw_trials.csv` and `summary.json`:

- 4,800 rows: 100 trials at each fault depth (k=1..16), across watchdog-only, dual-bank and AegisMem.
- Paired trial seeds and word/bit schedules across all three architectures.
- All scheduled faults were applied in the preserved dataset.
- No silent-corruption observations were recorded in the 4,800 rows.
- AegisMem recorded 100% verified task-0 recovery for (k=1..9); dual-bank recorded 100% at (k=1) and 0% at (k\ge2).
- AegisMem did not count as recovered at (k\ge10). It entered legacy state-5 misclassification (not a working application fallback) in most trials and explicit fail-closed in the remainder. These are safe/diagnostic outcomes, not continued task-0 service.

Selected model-derived latency:
- (k=1): AegisMem 92.886 ms p95 vs dual-bank 16.925 ms.
- (k=9): AegisMem 809.307 ms p95 vs dual-bank 113.725 ms. Dual-bank is already unable to recover at this depth, so this is a processing-time comparison, not a successful-recovery comparison.

## Historical provenance limitation

The preserved summary records engine source SHA-256 `09abcbb152866352d8987bd8b0b8cc245579df8f33ebc35bcd39030569f19232` and library SHA-256 `095d82b8dff07a765e51c0e8a1b2e83ca01c8bec1c9e4b51a93e694a32cf5cc6`. That library hash matches the expected historical M2 DLL hash, but the binary itself is currently unavailable in the checked repository/worktrees/Actions artifacts. The raw CSV is preserved, but the historical campaign cannot be fully replayed from the current checkout. Treat these values as historical evidence, not a current-source reproduction.

## Fresh current-source reproducibility

The `challenge-model.yml` workflow now runs the same 100 × 16 × 3 paired design against the freshly built current-source C library. It emits:

- `raw_trials.csv` with every fault schedule and outcome;
- `summary.json` with p50/p95/max model latency, relocation, journal-commit and erase metrics;
- hashes for the compiled library, C sources, both Python harnesses and raw CSV;
- the Git commit, seed rule and fault model.

The verifier checks the complete row count, every scheduled fault, absence of silent corruption, outcome-label consistency and all recorded hashes. The workflow uploads the raw dataset and manifest as a CI artifact. The new campaign is a separate baseline; it does not overwrite or claim to restore the historical dataset.

## Fresh current-source campaign — CI run 52481230857

The current `challenge` source was rebuilt and exercised in CI on 2026-12-29:

- Commit: `066bf69dd2fb31284a06ab98900b33b61193bd6651dd72a85a63e04676df7aaf`.
- 4,800 paired trials: 100 at each (k=1..16), across AegisMem, dual-bank and watchdog-only modes.
- Every scheduled fault was applied; zero silent-corruption observations.
- AegisMem verified task-0 recovery in 100% of trials for (k=1..9).
- At (k=10..16), AegisMem entered explicit fail-closed in 100% of trials; telemetry remained available for diagnostics. This is not successful task-data recovery.
- Dual-bank verified 100% at (k=1), then 0% for (k\ge2); watchdog-only verified 0% throughout.
- Current-source AegisMem model p95: 39.825 ms at (k=1), 455.673 ms at (k=9). The corresponding dual-bank (k=1) model p95 is 16.925 ms. The (k=9) dual-bank duration is not a successful-recovery comparison because that architecture fails at (k\ge2).
- AegisMem mean journal commits: 4 at (k=1), 32 at (k=9); mean erase delta: 0 and 2 respectively.
- Relative to the 1 MHz baseline before the verified-erased spare fast path and SPI profile changes, M3 p95 fell 70.5% at (k=1) and 63.0% at (k=9). At (k=9), mean erase delta fell from 9 to 2 (77.8%).

The model produces deterministic per-group timing, so p95 is the model's fixed group value, not a measured physical latency distribution. The experiment is one task-0 sequential fault workload, not independent simultaneous faults across all tasks.

Artifact: https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52481230857/artifacts/18127188990  
Compiled library SHA-256: `550b2cd67023d29b33f16f08db0837d741dfa61e2803274f10eff8dc52a498ec`  
M3 raw CSV SHA-256: `f0c9cc3e66fa4a16ddf13a5fc4bea69265713480f75823c70615f219ffac4f7d`  
M2 raw CSV SHA-256: `23b9ca7ad48bf0dd0f7b1aa640922d5e2f085a2251913db898c42f946317b6fc`

The same CI run produced a 1,800-trial complete-health-cycle M2 campaign. Its results: 100% verified recovery in each recoverable scenario, zero silent corruption, and explicit unrecoverable classification for active-plus-backup corruption. The M2 manifest, summary and report are in the same artifact.

## Interpretation

This experiment supports a narrow but useful differentiator: **sequential fault-containment capacity with explicit degradation**, not faster recovery. It is one task-0 workload with sequential faults to the currently active block, not simultaneous independent faults across all tasks, not arbitrary fault-domain independence, and not a 9-fault physical guarantee. The AegisMem latency and write/erase overhead must be reported alongside its higher modeled sequential survival depth.

The project should target the recovery-latency gap with separately measured optimizations, while preserving the persistent intent and readback invariants. Any speed improvement must be shown against the same paired seeds and exact current-source binary.
