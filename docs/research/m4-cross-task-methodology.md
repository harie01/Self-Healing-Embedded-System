# M4: paired cross-task fault-topology campaign

**Campaign:** `m4-paired-cross-task-fault-topology`
**Evidence class:** compiled host C-engine simulation; not physical hardware.
**Seed base:** `20261230`
**Campaign size:** 2,400 paired architecture trials (100 trials × 8 fault depths × 3 architectures).

## Why M4 exists

M3 deliberately stresses one logical task (task 0) with a sequential permanent-fault schedule. That is useful for studying repeated degradation of one critical data path, but it does not characterize fault placement across the complete application map. M4 complements M3 by distributing each trial's permanent faults across all four task classes and replaying the exact same schedule against watchdog-only, dual-bank and AegisMem.

## Method

- Task roles follow the C engine's factory map: task 0 telemetry core (critical), task 1 thermal control (critical), task 2 sensor fusion (important), task 3 diagnostics (optional).
- For each `(fault depth k, trial index)`, a deterministic seed is derived as `base + k × 100000 + trial_index`.
- A schedule contains `k` events. Each event selects a task uniformly from the four tasks, one of 32 data words, and one of 64 data bits. The selected bit is stuck opposite its factory reference value.
- The schedule is paired: the same task/word/bit events are replayed against all three architectures.
- Each event is followed by a health tick. AegisMem recovery-pending transactions are drained for at most eight additional health ticks before the next event. Later events are skipped for tasks already explicitly shed or failed-closed.
- Outcomes distinguish verified application data, intentional task shedding, explicit fail-closed, telemetry loss, and silent corruption. Baseline silent-corruption observations are retained as outcomes; only AegisMem silent corruption invalidates the campaign's safety criterion.
- Raw rows, seed schedules, source hashes, harness hashes, compiled-library hash and summary arithmetic are checked by `verify_m4_cross_task.py`.

## Results

| Fault depth | AegisMem all targeted data available | AegisMem silent corruption | Watchdog-only silent corruption | Dual-bank silent corruption |
|---:|---:|---:|---:|---:|
| 1 | 100% | 0 | 50 | 0 |
| 2 | 100% | 0 | 21 | 10 |
| 3 | 100% | 0 | 14 | 28 |
| 4 | 100% | 0 | 7 | 40 |
| 5 | 100% | 0 | 8 | 37 |
| 6 | 100% | 0 | 2 | 23 |
| 7 | 100% | 0 | 0 | 12 |
| 8 | 100% | 0 | 0 | 12 |

Each row represents 100 trials per architecture. Silent-corruption columns are counts, not percentages. A baseline's silent-corruption count means diagnostics remained available while at least one targeted task's raw data did not verify and that task/system was not marked fail-closed. It is not a product-to-product claim; all three modes are software baselines inside the same host engine.

The AegisMem run applied every scheduled event in all 800 trials, preserved application data for every targeted task in all trials, and recorded zero silent-corruption outcomes. Simulated latency and relocation counts are recorded in `results/m4_cross_task_20261230/summary.json`; these are model-derived and must not be interpreted as MCU timing or physical endurance.

## Reproducibility

```powershell
python experiments/run_m4_cross_task.py --trials 100 --max-faults 8 --seed 20261230 --out results/m4_cross_task_20261230
python experiments/verify_m4_cross_task.py --dir results/m4_cross_task_20261230
```

## Limitations and next experiments

1. This campaign uses the current three architecture modes; it does **not** add the missing equal-storage N-copy+ECC baseline. P2-14 therefore remains partial.
2. The pseudo-random schedule is reproducible and paired, but task selection is uniform rather than weighted by operational duty cycle. A follow-up should include stratified critical-only, mixed-priority, and optional-task-heavy distributions.
3. The stuck-at model is a persistent single-bit cell fault per event. It does not model correlated multi-bit upsets, common-die failure, SPI bus faults, analog marginal reads, or supply disturbances.
4. The model's recovery latency is simulated engine time. It is not DWT timing on an STM32.
5. Physical fault injection, power-cut, brownout and endurance measurements remain separate qualification gates.

M4 is an additional methodology contribution, not a replacement for M3, not proof of equal-storage superiority, and not physical qualification.

## Next innovation hypothesis: Evidence-Convergent Recovery Gate (ECRG)

M4 improves the fault-injection methodology. A separate candidate mechanism for the next design iteration is an **Evidence-Convergent Recovery Gate (ECRG)**: instead of treating one integrity failure as a single Boolean trigger, the recovery controller would preserve an explicit evidence vector and permit destructive state transitions only when the required evidence classes converge.

For a suspect logical block, the proposed evidence vector is:

- **T — temporal stability:** repeated raw reads agree byte-for-byte; disagreement is classified as read instability, not a permanent media fault.
- **E — ECC interpretation:** SECDED syndrome classifies clean, correctable or uncorrectable codewords.
- **C — content integrity:** decoded payload CRC agrees with the journal-committed expected CRC.
- **R — replica corroboration:** a separately read backup independently decodes and matches the expected content.
- **J — metadata agreement:** the committed journal quorum agrees on task identity, generation, active/backup mapping and expected CRC.
- **B — bus/transport health:** timeout, BUSY, WEL and transport errors are distinguished from stable media corruption.

The recovery policy would be a fail-closed state machine, not a weighted probability score: unstable T or unhealthy B means defer without quarantine or spare consumption; valid T+E+C on the active block means continue with corrected data and schedule controlled scrub; stable active failure plus valid R+C+J allows transactional relocation; disagreement in J or multiple unverified replicas prevents destructive remapping and raises an explicit metadata-conflict state; no verified source means sticky fail-closed.

**Critical independence caveat:** repeated reads and active/backup reads on the same NOR die, SPI bus, MCU and supply are not independent physical failure domains. ECRG must label evidence provenance and must not multiply correlated observations as if they were independent probabilities. True independent corroboration requires a second die or domain and remains a hardware architecture decision.

### Falsifiable evaluation plan

1. Build a truth-table test matrix for every T/E/C/R/J/B combination reachable through the fault model; assert the only legal destructive transition is verified relocation with durable journal quorum.
2. Inject read-instability, stable single-bit, stable multi-bit, CRC-only, backup corruption, journal replica disagreement, bus timeout and combined faults; assert no false quarantine and no spare consumption on uncertain evidence.
3. Add power-cut injection before and after every ECRG state transition; cold boot must reconstruct the same decision from durable state.
4. Compare fixed-read TRC against ECRG for false-quarantine rate, recovery latency, extra SPI reads, journal writes and spare consumption under identical paired schedules.
5. Run the same campaign with correlated common-cause faults and explicitly show where same-die evidence fails to provide independence.

**Status:** research proposal only. ECRG is not implemented and no performance or safety improvement is claimed. TRC remains the implemented mechanism until the state machine, negative tests and target-resource budget are independently verified.

The verifier additionally regenerates each expected `(task, word, bit)` schedule from the recorded seed and checks the declared trial-index range. It does not merely trust the raw CSV's schedule strings.
