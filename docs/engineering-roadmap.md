# Engineering Roadmap

## Official five-stage completion gates

The first physical demonstrator uses the NUCLEO-L432KC with external SPI NOR, SPI FRAM, and a separate watchdog/reset supervisor. The custom Rev A PCB is deferred and is not a dependency for this prototype.

| Stage | Scope | Status | Required exit evidence |
|---|---|---|---|
| 1 | Design and architecture verification | In progress | Frozen architecture; exact orderable MPNs; reviewed power, reset, pin, and signal integrity assumptions; signed BOM |
| 2 | Firmware and simulation verification | In progress | Reproducible tests; both board-profile runtime/factory builds; protocol and interruption models; static analysis; residual-risk review |
| 3 | Development-board assembly and electrical validation | Pending | Physical board and modules; measured supply; verified NOR/FRAM IDs; UART/SPI waveforms; reset and watchdog timing |
| 4 | Physical fault injection and recovery testing | Pending | Controlled real-device faults; observed detection, quarantine, relocation and recovery; raw logs and instrument traces |
| 5 | Reliability testing and research evidence | Pending | Repeated recovery and power-interruption trials; endurance and environmental data; statistical analysis; reproducible dataset and final report |

A passing host test or cross-build never substitutes for a physical-stage exit criterion.

## Phase A - Persistence correctness

- Separate volatile controller state from persistent NOR and FRAM images.
- Define explicit storage interfaces and persistent transaction records.
- Use alternating journal slots, commit marker last, exact quorum rules, and a documented generation-wrap policy.
- Recreate controller state from persistent media in every cold-boot test.

## Phase B - Safe diagnosis and relocation

- Keep destructive checkerboard tests out of active data paths.
- Validate backup data independently before destructive action.
- Make relocation restartable and quarantine destinations until verified.
- Commit active mapping only after complete readback verification.

## Phase C - Physical storage model

- Enforce NOR page-program and sector-erase geometry.
- Model 1-to-0 programming, erase-before-reprogram, busy polling, timeouts, and interrupted operations.
- Model FRAM byte writes, address bounds, and power sequencing assumptions.
- Bind geometry to an explicit part profile; do not imply analog or silicon-level accuracy.

## Phase D - Verification

- Unit, integration, property-based, fuzz, and differential tests.
- Sanitizers, static analysis, and strict compiler warnings.
- Exhaustive modeled interruption at every persistent mutation boundary.
- Reproducible Monte Carlo experiments with failure traces and statistical intervals.
- Track test provenance, seeds, tool versions, and exact firmware hashes.

## Phase E - Target and research evidence

- Freeze the NUCLEO-L432KC as the first physical platform and sign off exact external component MPNs.
- Maintain separate Rev A and Nucleo board profiles.
- Verify onboard ST-LINK VCP, SPI NOR/FRAM, and the independent watchdog/reset path on the real board.
- Measure worst-case healthy-cycle duration against the external watchdog timeout using the target timing budget in target-timing-budget.md.
- Run physical power-cut HIL tests before claiming hardware validation.
- Publish raw data, traces, diagrams, reproducible analysis, and the final research report.

## Definition of done

The project is complete only when each critical invariant maps to a passing test, each benchmark is reproducible, hardware claims have physical evidence, and residual risks are explicit. A software-only green test report is not a hardware completion claim.
