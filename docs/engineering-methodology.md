# Engineering Methodology

## 1. Research stance

The branch uses established engineering patterns as references, not as borrowed guarantees:

- **littlefs:** copy-on-write metadata and power-loss testing. AegisMem is not a filesystem and does not inherit littlefs guarantees.
- **Zephyr:** device/flash abstraction, flash partition maps, automated tests and CI discipline.
- **MCUboot:** persistent boot-state records, interrupted-operation resumption and rollback. MCUboot addresses firmware update/boot, not arbitrary live data relocation.
- **Renode:** future virtual-platform testing after a real target firmware and supported board/peripheral model exist.
- **SHiFT:** firmware-aware fuzzing concepts for parsers, state machines and fault schedules.

Reference links: littlefs design (https://github.com/littlefs-project/littlefs/blob/master/DESIGN.md); Zephyr NVS (https://docs.zephyrproject.org/latest/services/storage/nvs/nvs.html); MCUboot design (https://docs.mcuboot.com/design.html); Renode (https://renode.io/).

The contribution is not a new ECC code, watchdog, flash translation layer or journaling primitive. It is the constrained system integration of integrity detection, recovery-source validation, transactional remapping, persistent intent, health-gated supervision and explicit degraded/fail-closed policy.

## 2. Storage protocol rules

The current B2-J BOM uses Winbond W25Q16RV SPI NOR and RAMXEED MB85RS64T SPI FeRAM. W25Q16RV storage is organized as 256-byte programmable pages and 4-KiB sectors; programming must respect page boundaries and erase is sector-granular. MB85RS64T is byte-addressable SPI FeRAM. Exact ordering, timing, current and electrical behaviour must be taken from the selected part/package datasheet revision.

The model distinguishes:
- byte-addressable FeRAM writes;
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

## 5. Circuit-level SPICE validation

The B2-J carrier has an additional analogue validation layer in simulation/spice/. It is deliberately tied to the committed KiCad release netlist and BOM by verify_netlist.py, which checks the actual memory/supervisor part values, decoupling, WDI, reset and shared-SPI net membership. It also checks that the firmware uses the 2 MHz SPI profile and low GPIO speed on PB3/PB4/PB5 for NUCLEO-L432KC (legacy Rev A uses PA5/PA6/PA7).

The reproducible matrix models:
- 3V3 source impedance sweep and flash/FRAM/supervisor load envelope;
- TPS3828 threshold, hysteresis and reset-delay bounds;
- WDI worst-case input-current bias against 1 kΩ and 10 kΩ pull-downs;
- watchdog timeout at minimum/typical/maximum datasheet bounds;
- 2 MHz SPI SCK/MOSI edges with memory input capacitance and swept driver/trace parasitics;
- deliberate simultaneous NOR/FRAM chip-select assertion as a negative MISO-contention test.

Run:

~~~powershell
python simulation\spice\verify_netlist.py
python simulation\spice\run_spice.py
python scripts\run_all_tests.py --with-spice
~~~

The runner uses KiCad's bundled ngspice shared library when available, otherwise an ngspice CLI executable. It stores raw transient data, a JSON summary, a Markdown report and plots under results/spice/. matplotlib is optional; raw data and summary generation do not depend on it.

**Model boundary:** this is a lumped, datasheet-bounded engineering model, not a transistor-level vendor macromodel, extracted PCB field solver, regulator-stability analysis or physical HIL. The TPS3828's comparator/timer behaviour is represented by behavioural switches and RC timing. NOR/FeRAM use current and input-capacitance envelopes, not internal memory-cell SPICE models. NUCLEO source impedance, GPIO output impedance, reset loading and trace parasitics are stated assumptions. No SPICE result proves data integrity during a real power cut, EMI compliance, physical signal integrity or field reliability.

## 6. Statistical reporting

For latency/throughput samples, report median, mean, standard deviation, minimum, maximum and a confidence interval appropriate to the distribution. For Bernoulli success rates, report the numerator/denominator and a binomial confidence interval; do not report a naked percentage. Keep baselines under identical workloads and seeds.

## 7. Release gates

- **R0:** branch baseline and source inventory captured.
- **R1:** static audit and known-issue register published.
- **R2:** reference storage model passes deterministic crash-consistency tests.
- **R3:** C persistence architecture matches the model's invariants.
- **R4:** cold-boot power-cut campaign passes and raw traces are archived.
- **R5:** compiled target firmware and virtual-platform evidence are available.
- **R5a:** datasheet-bounded circuit SPICE matrix passes and raw outputs are archived.
- **R6:** hardware HIL results are measured and reproducible.
- **R7:** research report and release README are synchronized to the evidence ledger.
