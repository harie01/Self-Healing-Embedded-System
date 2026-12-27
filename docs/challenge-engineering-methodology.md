# Challenge Engineering Methodology

## 1. Research stance

The branch uses established engineering patterns as references, not as borrowed guarantees:

- **littlefs:** copy-on-write metadata and power-loss testing. AegisMem is not a filesystem and does not inherit littlefs guarantees.
- **Zephyr:** device/flash abstraction, flash partition maps, automated tests and CI discipline.
- **MCUboot:** persistent boot-state records, interrupted-operation resumption and rollback. MCUboot addresses firmware update/boot, not arbitrary live data relocation.
- **Renode:** future virtual-platform testing after a real target firmware and supported board/peripheral model exist.
- **SHiFT:** firmware-aware fuzzing concepts for parsers, state machines and fault schedules.

## 2. Storage protocol rules

The target W25Q16JV family organizes storage into 256-byte programmable pages and 4-KiB sectors; programming must respect page boundaries and erase is sector-granular. The target FRAM MB85RS64V is byte-addressable SPI memory with high specified endurance, but its power-up/power-down timing and voltage requirements still matter. Exact ordering, timing and electrical behavior must be taken from the selected part/package datasheet revision.

The model must therefore distinguish:
- byte-addressable FRAM writes;
- NOR page-program commands;
- NOR sector erase;
- device busy/status polling;
- controller reset from persistent memory reset;
- operation-level interruption from byte-level abstract fault injection.

## 3. Transaction protocol to prove

The intended transaction is:

1. Read active and backup independently.
2. Verify backup against expected identity and integrity metadata.
3. Persist a transaction intent that identifies source, destination, generation and phase.
4. Reserve a spare and erase it.
5. Program each page without crossing page boundaries.
6. Read back the complete destination and verify its digest/ECC/CRC.
7. Commit the new mapping using a crash-consistent journal protocol.
8. On the next boot, resolve any incomplete intent before exposing the mapping to application tasks.
9. Retain the previous copy until the new mapping is durably committed and a later policy explicitly releases it.

A digest proves equality with an expected digest, not authenticity. If an attacker can modify both the data and metadata, add a MAC/signature rooted in protected key material.

## 4. Experiment design

Every experiment must publish:
- source commit SHA;
- compiler/interpreter and dependency versions;
- exact build flags and command;
- workload and fault distribution;
- deterministic seed and trial count;
- raw per-trial data and failure traces;
- summary statistics and confidence interval;
- excluded runs and reasons;
- model limitations.

A 100% finite-sample success rate is not proof of universal reliability. Host timing is not MCU timing. Datasheet-derived power is not measured power.

## 5. Statistical reporting

For latency/throughput samples, report median, mean, standard deviation, minimum, maximum and a confidence interval appropriate to the distribution. For Bernoulli success rates, report the numerator/denominator and a binomial confidence interval; do not report a naked percentage. Keep baselines under identical workloads and seeds.

## 6. Release gates

- **R0:** branch baseline and source inventory captured.
- **R1:** static audit and known-issue register published.
- **R2:** reference storage model passes deterministic crash-consistency tests.
- **R3:** C persistence architecture matches the model's invariants.
- **R4:** cold-boot power-cut campaign passes and raw traces are archived.
- **R5:** compiled target firmware and virtual-platform evidence are available.
- **R6:** hardware HIL results are measured and reproducible.
- **R7:** research report and release README are synchronized to the evidence ledger.
