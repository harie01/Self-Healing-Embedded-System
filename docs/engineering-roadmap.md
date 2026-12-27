# Engineering Roadmap

## Phase A — Make persistence real
- Separate volatile controller state from persistent NOR and FRAM images.
- Define explicit storage interfaces and a persistent transaction record.
- Implement alternating journal slots per replica, commit marker last, exact 2-of-3 agreement and generation-wrap policy.
- Recreate controller state from persistent media in every cold-boot test.

## Phase B — Safe diagnosis and relocation
- Remove destructive checkerboard probing from active data paths.
- Validate backup independently before any destructive operation.
- Implement restartable relocation phases and destination quarantine.
- Commit active mapping only after full readback verification.

## Phase C — Physical storage model
- Enforce NOR page-program and sector-erase geometry.
- Model 1-to-0 programming, erase-before-reprogram, busy polling/timeouts and operation interruption.
- Model FRAM byte writes, address bounds and power sequencing assumptions.
- Bind geometry to an explicit part profile; do not imply analog/silicon accuracy.

## Phase D — Verification
- Unit, integration, property-based and fuzz tests.
- Sanitizers, static analysis and strict compiler warnings.
- Exhaustive modeled interruption at each persistent mutation boundary.
- Differential tests between C and Python protocol implementations.
- Reproducible Monte Carlo with failure traces and statistical intervals.

## Phase E — Target and public evidence
- Select one MCU and freeze the exact BOM/part/package.
- Add linker map, startup, watchdog/BOR integration and real SPI NOR/FRAM drivers.
- Build a Renode model if the MCU/peripherals are supported.
- Create KiCad source, fabrication outputs and electrical review.
- Conduct physical power-cut HIL tests before claiming hardware validation.
- Publish dashboard, diagrams, result images, raw data and research report.

## Definition of done

The branch is not complete merely because CI is green. It is complete when each critical invariant is tied to a passing test, each benchmark is reproducible, hardware claims have physical evidence, and all residual risks are explicit.
