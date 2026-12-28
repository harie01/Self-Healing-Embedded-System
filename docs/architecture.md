# AegisMem system architecture

## System purpose

AegisMem is a self-healing embedded memory prototype. It detects corrupted or unreliable memory blocks, validates a persistent backup, quarantines the failed block, relocates the record to a spare sector, and commits the new mapping to persistent metadata. If recovery resources are exhausted, it degrades non-critical work or enters a limited safe state.

It is not a general-purpose flash translation layer and does not repair defective silicon. It isolates logical storage blocks that fail integrity checks and keeps operating while valid backups and spare blocks remain.

## Layered design

~~~text
Application tasks
      |
      v
C99 recovery engine
  - SECDED and CRC validation
  - fault classification and quarantine
  - backup verification
  - spare selection and relocation
  - priority-aware degradation
      |
      v
aegis_storage_ops_t
      |                              |
      v                              v
Host simulator                Physical storage adapter
                                      |
                         +------------+------------+
                         |                         |
                         v                         v
                   SPI NOR Flash             SPI FRAM
                   task records               journal
                                      |
                                      v
                             STM32L432 board HAL
                         SPI / GPIO / SysTick / UART
                         external watchdog supervisor
~~~

### Layer 1 ? Recovery core

Location: c_core/

- aegismem_engine.c: scrub, fault handling, backup validation, relocation and telemetry.
- aegismem_ecc.c: Hamming(72,64) SECDED and CRC32C.
- aegismem_journal.c: versioned fixed-endian journal codec, three-replica quorum and alternating slots.
- aegismem_storage.h: backend-neutral storage operations.
- aegismem_sim_hal.c: host simulator implementation; excluded from target firmware with AEGIS_TARGET_NO_SIM.

The target engine context is 240 bytes under the ARM target ABI. The host simulator structure is much larger because it embeds test state and reference images; that host size is not MCU RAM usage.

### Layer 2 ? Storage adapter

The physical adapter maps the engine storage interface onto:

- W25Q16JV-compatible SPI NOR: 256-byte pages, 4-KiB erase sectors.
- MB85RS64V SPI FRAM: 8-KiB persistent metadata storage.

The current board allocates 16 dedicated NOR sectors to 16 logical blocks. Each record stores 256 payload bytes, 32 bytes of SECDED and 4 bytes of CRC32C. The one-sector-per-block policy prioritises simple fault isolation and erase semantics over density.

### Layer 3 ? MCU and board HAL

Location: firmware/

The implemented target is STM32L432KC. The board HAL owns clock and SysTick setup, SPI transactions with bounded waits, chip-select handling, UART diagnostics, GPIO, reset-cause capture and external TPS3823 WDI control.

Only the STM32L432KC target is implemented. Other MCU families require a board HAL, startup/linker setup, pin mapping and hardware validation.

## Recovery transaction

1. Read the active block.
2. Validate SECDED and CRC32C.
3. Verify the persistent backup.
4. Persist the quarantine state in the FRAM journal.
5. Erase and program a spare NOR sector.
6. Read back and verify the destination.
7. Commit the new active mapping.
8. Continue critical tasks or enter the defined degraded/safe state.

The active block is not overwritten as a diagnostic. The backup is not reused as a spare. The mapping is not changed until the destination passes readback verification. If the backup or journal quorum is invalid, the engine fails closed.

## Persistent metadata

The target journal uses three replicas with two alternating 128-byte slots per replica: six slots, 768 bytes total. A replica contributes one vote; its two slots are generations, not independent votes. The load path requires an exact two-of-three quorum. A corrupt nonblank journal is not treated as virgin media.

## Golden Core boundary

The MCU internal .golden_core section is currently an 80-byte header and integrity-check payload. It is not executable recovery firmware and has no programmed hardware write protection.

The recovery engine's Golden data reference is separately provisioned into external NOR logical block 0. The runtime image verifies that block against the deterministic reference CRC during cold boot. Block 0 is guarded by firmware policy; it is not hardware immutable. A complete independent recovery image and Flash WRP policy remain future work.

## Evidence and limits

- Host tests and simulation validate algorithms and failure schedules, not silicon.
- ARM target builds validate compilation and linked memory layout, not physical execution.
- Static stack analysis estimates reviewed call paths, not the runtime stack high-water mark.
- KiCad ERC/DRC findings are limited by the configured rule exclusions.
- No physical PCB assembly, power-up, SWD flash, instrumented timing or HIL has been completed.

See docs/board-portability.md, docs/first-boot-provisioning.md and docs/release-readiness.md.
