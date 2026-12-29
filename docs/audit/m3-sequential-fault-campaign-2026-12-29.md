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
- AegisMem did not count as recovered at (k\ge10). It entered flagged Golden Core safe mode in most trials and explicit fail-closed in the remainder. These are safe/diagnostic outcomes, not continued task-0 service.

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

## Fresh current-source campaign — CI run 52479465863

The current `challenge` source was rebuilt and exercised in CI on 2026-12-29:

- Commit: `5667ae12fd52da167b57e4f10b26ed70b22de6f4b6603dfbc7c7030c2284e648`.
- 4,800 paired trials: 100 at each (k=1..16), across AegisMem, dual-bank and watchdog-only modes.
- Every scheduled fault was applied; zero silent-corruption observations.
- AegisMem verified task-0 recovery in 100% of trials for (k=1..9).
- At (k=10..16), AegisMem entered explicit fail-closed in 100% of trials; telemetry remained available for diagnostics. This is not successful task-data recovery.
- Dual-bank verified 100% at (k=1), then 0% for (k\ge2); watchdog-only verified 0% throughout.
- Current-source AegisMem model p95: 134.895 ms at (k=1), 1,232.343 ms at (k=9). The corresponding dual-bank (k=1) model p95 is 16.925 ms. The (k=9) dual-bank duration is not a successful-recovery comparison because that architecture fails at (k\ge2).
- AegisMem mean journal commits: 5 at (k=1), 39 at (k=9); mean erase delta: 1 and 9 respectively.

The model produces deterministic per-group timing, so p95 is the model's fixed group value, not a measured physical latency distribution. The experiment is one task-0 sequential fault workload, not independent simultaneous faults across all tasks.

Artifact: https://github.com/harie01/Self-Healing-Embedded-System/actions/runs/52479465863/artifacts/18125579441  
Compiled library SHA-256: `b50d4af602e1c96fcb3667b6112330383ee7a37108682f51a03f0e6568e64e22`  
Raw CSV SHA-256: `d555c71bc319c9df27b6e2ca3de19a19f114009a227f3fd75078402dc6e673e4`

## Interpretation

This experiment supports a narrow but useful differentiator: **sequential fault-containment capacity with explicit degradation**, not faster recovery. It is one task-0 workload with sequential faults to the currently active block, not simultaneous independent faults across all tasks, not arbitrary fault-domain independence, and not a 9-fault physical guarantee. The AegisMem latency and write/erase overhead must be reported alongside its higher modeled sequential survival depth.

The project should target the recovery-latency gap with separately measured optimizations, while preserving the persistent intent and readback invariants. Any speed improvement must be shown against the same paired seeds and exact current-source binary.
