# Verification Matrix

This matrix is the gate list for changes in the challenge branch. A checked test means an executable test exists and passes on the named revision; a design requirement is not a passed test.

| ID | Property | Verification method | Evidence artifact | Status |
|---|---|---|---|---|
| V-01 | NOR read/program range checks | Boundary and invalid-length tests | `tests/test_challenge_model.py` | Implemented in Python reference model |
| V-02 | NOR page boundary respected | Cross-page program rejection | Same | Implemented in Python reference model |
| V-03 | NOR cannot program 0 to 1 | State-transition test | Same | Implemented in Python reference model |
| V-04 | NOR erase sector alignment | Alignment/range tests | Same | Implemented in Python reference model |
| V-05 | FRAM read/write bounds | Negative and end-of-device tests | Same | Implemented in Python reference model |
| V-06 | Journal commit marker written last | Byte-cut campaign | Same | Implemented in Python reference model |
| V-07 | Interrupted journal commit yields old or new quorum | Exhaustive modeled FRAM mutation cut positions | Same | Implemented in Python reference model; run CI to confirm |
| V-08 | Two replica losses fail closed | Replica corruption test | Same | Implemented in Python reference model |
| V-09 | Mapping fields are range-checked | Invalid sector/digest tests | Same | Implemented in Python reference model |
| V-10 | Relocation verifies destination before mapping commit | End-to-end relocation test | Same | Implemented in Python reference model |
| V-11 | Controller can cold-boot from persistent state | New controller instance over same NOR/FRAM images | Same | Implemented in Python reference model |
| V-12 | C engine recovery survives loss of controller SRAM | Recreate engine over persistent NVM only | C integration test | Open — C HAL embeds NVM in engine |
| V-13 | C journal uses exact 2-of-3 replica quorum | Replica disagreement, alternating-slot and interrupted-commit tests | `tests/test_c_core.c` | Implemented; latest observed run passed these journal tests |
| V-14 | Live recovery path never destructively probes active data | Fault-injection tests verify backup-preserving relocation and fail-closed backup corruption | `tests/test_c_core.c` | Implemented; follow-up deterministic corruption-injection test has not yet been executed |
| V-15 | C model enforces W25Q page/sector geometry | HAL geometry tests | C HAL tests | Open — current C logical-block interface abstracts physical geometry |
| V-16 | Physical target firmware boots and recovers | Board-level power-cut HIL | Raw traces, board revision, firmware hash | Not started |
| V-17 | Timing and power are measured | Instrumented repeated measurements | Raw CSV + instrument setup | Not started |

## Required CI gates

1. Strict C99 compile with warnings as errors.
2. C unit/integration tests.
3. AddressSanitizer and UndefinedBehaviorSanitizer on host.
4. Python unit tests for reference model and teaching simulator.
5. Static analysis with tool version and findings recorded.
6. Deterministic property/fault campaigns with retained seeds and traces.
7. Regression check that no benchmark artifact is published from a failed run.

## Reporting rule

Do not write "verified" in the README unless the row has a passing run tied to a commit SHA and an archived log. "Implemented" means code/test exists; "passed" means it was executed and its result retained.


## Current execution record

- Commit `d82f9c7`: Python reference-model suite **13/13 passed**.
- Commit `d82f9c7`: C suite **16 passed, 1 failed**. The failing case was traced to a test-injection setup that could select a stuck-at polarity already matching the seeded bit, so the intended backup corruption was not guaranteed.
- Follow-up commit: the test now derives the stuck-at polarity from the current bit value, guaranteeing a state change. This correction is **not yet verified by execution**.
- The local execution environment used for this work cannot resolve `github.com`; therefore no claim of a local C pass is made. Do not trigger additional hosted runs solely to repeat this known diagnostic until local reproduction is available.

