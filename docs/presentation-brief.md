# AegisMem presentation brief

## One-sentence description

AegisMem is an embedded memory-fault recovery prototype that detects corrupted or unreliable storage blocks, verifies a persistent backup, relocates data to a spare block, records the new mapping, and degrades non-critical work when recovery resources run low.

## Recommended 10-slide structure

### 1. Title and objective
- AegisMem ? Self-Healing Embedded Memory Prototype.
- EC-02 problem: permanent memory faults can cause repeated failure even after a watchdog reset.
- Visual: Rev A PCB 3D top render.

### 2. The failure problem
- A watchdog can restart a processor but does not repair a permanently failing storage address.
- Rebooting into the same faulty block can repeat the failure.
- Visual: simple active-block ? fault ? reboot loop diagram.

### 3. Proposed architecture
- C99 recovery engine.
- Storage abstraction separates recovery policy from NOR/FRAM and MCU-specific drivers.
- STM32L432KC target adapter.
- SPI NOR for task records; SPI FRAM for persistent journal.
- Visual: architecture diagram in README or a clean editable slide diagram.

### 4. Recovery transaction
- Detect using read status, SECDED ECC and CRC32C.
- Verify backup before touching the active copy.
- Persist quarantine, program and verify a spare, then commit the new mapping.
- Visual: eight-step recovery sequence.

### 5. Hardware implementation
- Rev A 80 mm ? 60 mm, four copper layers.
- STM32L432KC, W25Q16JV-compatible NOR, MB85RS64V FRAM, TPS3823 supervisor.
- SWD, UART, test points and removable chip-select links.
- Visuals: PCB 3D top/bottom and schematic PDF.
- Explicitly state that the board has not been fabricated or bench-tested.

### 6. Memory and resource budget
- Target engine context: 240 bytes.
- Fault map: 112 bytes.
- Telemetry: 20 bytes.
- FRAM journal wire format: 768 bytes of 8 KiB (9.375%).
- Stack: 8 KiB reserved; 3,524-byte worst reviewed static path; 4,668-byte static margin.
- NOR layout: 16 sectors = 64 KiB allocated; 4 KiB payload across 16 logical blocks. Explain the isolation-over-density trade-off.

### 7. Software and verification
- 9/9 host/integration steps passed after the Golden reference boot fix.
- ARM runtime image and one-time factory image cross-build and ELF checks pass.
- KiCad ERC/DRC run: 11/11 combined host + CAD steps passed; configured exclusions remain.
- 84 compiler stack-usage records classified static.
- Visual: concise verification matrix, not a wall of terminal screenshots.

### 8. Comparative experiments
- 100 trials per fault count, 1?12 permanent block faults, three software policy models.
- At 8 faults: watchdog 16%, static A/B 50%, AegisMem 71% simulated telemetry survival.
- At 5 faults: 38%, 74%, 85%, respectively.
- Visual: results/plots/survival_vs_faults.png.
- State clearly that these are simulated model comparisons, not hardware benchmarks or commercial-product measurements.

### 9. Power-cut and metadata stress
- 300 modeled torn-write trials: 100% integrity retained.
- TMR journal model: 0/3 and 1/3 replica corruption recover; 2/3 and 3/3 are rejected as unrecoverable.
- 50 modeled wear runs; no physical endurance claim.
- Visual: results/plots/power_loss_integrity.png.

### 10. Limits, next steps and conclusion
- No physical assembly, SWD flash, measured current, SPI waveform, WDI timing or HIL has been completed.
- Only STM32L432KC target firmware exists; other boards require a HAL/board port.
- Golden Core is not an executable bootloader and WRP is not programmed.
- Next: exact MPN sign-off, board assembly, current-limited power-up, SWD/UART/SPI tests, power-cut HIL, stack watermark, then Rev B improvements.
- Visual: release-gate checklist.

## Evidence wording

Use these exact terms:

- **Host test** for compiled desktop tests and peripheral mocks.
- **Simulation** for generated fault schedules and modeled timing.
- **Target build** for the ARM ELF and linker verification.
- **Static analysis** for stack, memory map and source checks.
- **Physical measurement** only after real instruments are used on an assembled board.

Do not say "works on all development boards", "100% reliable", "2 W measured", "real-time benchmark", "physically self-healing", "fabrication ready", or "Golden Core bootloader" in the current presentation.

## Visual assets

- PCB top: hardware/kicad/aegismem-rev-a/renders/pcb-3d-top.png
- PCB bottom: hardware/kicad/aegismem-rev-a/renders/pcb-3d-bottom.png
- Schematic: hardware/kicad/aegismem-rev-a/aegismem-rev-a-schematic.pdf
- Survival comparison: results/plots/survival_vs_faults.png
- Power-loss and journal stress: results/plots/power_loss_integrity.png
- Recovery latency model: results/plots/recovery_latency_dist.png
- Memory and telemetry overhead: results/plots/memory_and_telemetry_overhead.png


KiCad share archive: releases/aegismem-rev-a-kicad-source.zip (SHA-256 is recorded in releases/README.md).
