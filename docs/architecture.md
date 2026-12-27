# AegisMem — Software and System Architecture

**Scope:** C99 reference engine, persistent-state journal, simulated storage backend and Python crash-consistency model.  
**Current implementation class:** host-side software model. No physical MCU or flash-driver claim is made.

## 1. System boundary

AegisMem separates the controller state from the simulated non-volatile image:

```text
              Volatile controller state
       +--------------------------------------+
       | aegis_engine_t                       |
       |                                      |
       | task scheduler / fault monitor       |
       | recovery state machine               |
       | runtime metrics / telemetry sequence |
       | immutable reference metadata         |
       +------------------+-------------------+
                          |
                   HAL interface
                          |
       +------------------v-------------------+
       | Caller-owned simulated NVM image     |
       |                                      |
       | NOR-like logical blocks              |
       | FRAM journal slots                   |
       | fault masks / erase counters         |
       +--------------------------------------+
```

The ordinary `aegis_engine_init()` API keeps the HAL inside the engine for simple tests. The persistence-aware path uses:

- `aegis_engine_factory_init_with_hal()` to provision a new caller-owned NVM image.
- `aegis_engine_cold_boot()` to clear and reconstruct the engine object while retaining that image.

The cold-boot path reloads the journal, validates active task blocks and resumes relocation if the committed map records a quarantined active block. This proves separation of the C objects in the host model; it does not prove that physical NOR/FRAM survives real power removal.

## 2. Runtime layers

| Layer | Module | Responsibility |
|---|---|---|
| Policy and task manager | `aegismem_engine.c` | Scrub active blocks, detect integrity faults, isolate failures, choose spares, shed optional work and preserve emergency telemetry |
| Persistent map journal | `aegismem_journal.c` | Generation-tagged fault map, CRC32C validation, alternating slots and exact replica quorum |
| Integrity codec | `aegismem_ecc.c` | Hamming(72,64) SECDED and CRC32C |
| Storage abstraction | `aegismem_sim_hal.c` | Logical block reads, erase/program operations, FRAM records and deterministic fault injection |
| Experiment interface | `aegismem_cli.c`, `experiments/run_experiments.py` | Static C ABI for ctypes and repeatable software experiments |
| Independent reference model | `challenge_model/` | Python NOR/FRAM geometry, crash-consistency rules and model-level tests |

The C storage abstraction is currently logical-block based. The Python reference model has physical page/sector constraints; these are not yet equivalent implementations.

## 3. Recovery transaction

```text
ACTIVE BLOCK
    |
    v
SECDED / CRC32C / read failure
    |
    v
VERIFY PERSISTENT BACKUP
    | invalid
    +----------------------> FAIL CLOSED
    |
    v
COMMIT QUARANTINE INTENT
(active mapping still points at failed block;
block state is durably marked DEAD)
    |
    v
RESERVE HEALTHY SPARE
    |
    v
ERASE -> PROGRAM -> READ BACK -> VERIFY
    | failure / power cut
    +----------------------> retain backup and retry after cold boot
    |
    v
COMMIT NEW ACTIVE MAPPING
    |
    v
RELOCATED
```

Key invariants:

1. Recovery data is read from a persistent backup and checked with SECDED and CRC32C.
2. The live active block is not overwritten by a destructive diagnostic pattern.
3. The backup is not allocated as a spare, including when its task is shed.
4. A destination is not made active until write, readback and integrity verification succeed.
5. The previous active mapping remains in the journal until a new mapping reaches replica quorum.
6. A cold boot can recognize a durably quarantined active block and resume relocation from the backup.
7. If the backup cannot be verified or the journal has no quorum, the engine fails closed.

The current transaction records quarantine by persisting the block-state transition while retaining the old active-block field. It does not yet use a separately serialized multi-phase transaction record. The C power-cut model injects torn logical-block erase/program operations and torn FRAM writes; exhaustive physical byte-level behavior is not yet represented.

## 4. FRAM journal design

The C journal uses **three replicas with two alternating slots per replica** (six physical slots in the simulator).

- Each replica selects its newest valid slot using wrap-safe 32-bit serial-number comparison.
- A same-generation conflict or half-range ambiguity invalidates that replica.
- The loaded state must match exactly across at least two of the three replicas.
- Commit writes the inactive slot, preserving the prior valid slot.
- The journal loader is read-only. It does not silently repair damaged replicas.
- If no valid quorum exists, boot fails closed.
- An all-blank journal may be initialized. Nonblank media containing only corrupt records must not be treated as virgin storage.

The quorum is **two of three replicas**, not two of six slots. The two slots within a replica provide alternating generations; they are not independent votes.

## 5. Integrity and metadata

| Mechanism | Purpose | Limitation |
|---|---|---|
| Hamming(72,64) SECDED | Correct one-bit errors and detect two-bit errors per 64-bit word | Does not guarantee detection of every higher-order corruption pattern |
| CRC32C | Detect accidental block and journal corruption | Not an authentication mechanism |
| SHA-256 | Content identity in the Python reference model and research artifacts | Hashing alone does not authenticate an adversarial writer |
| MAC / digital signature | Required if hostile modification or origin authenticity is in scope | Not implemented in the current C engine |

The fault map records block states, task priorities, active/backup locations, task mode, expected CRC32C, task version, system state and journal generation. The compact telemetry packet is 20 bytes and has its own CRC32C.

## 6. Golden Core boundary

Block 0 is a simulated read-only recovery anchor. The C engine regenerates its deterministic reference image in controller memory during startup and validates the stored block; it does not erase or rewrite the anchor during a scrub.

This is **not yet** a protected internal-flash supervisor or immutable ROM implementation. A target design still needs a linker/startup layout, write-protected recovery region, boot policy, watchdog/BOR behavior and a separately verified firmware update path.

## 7. Hardware fidelity and open boundaries

| Feature | Current state |
|---|---|
| C99 engine and deterministic fault injection | Implemented; latest changes await local execution |
| C cold-boot reconstruction over caller-owned NVM image | Implemented in the host model; regression added, execution pending |
| Three-replica / six-slot journal | Implemented; latest semantic-validation changes await execution |
| C W25Q page-program and 4 KiB sector-erase enforcement | Not implemented |
| NOR 1-to-0 programming and erase-before-program enforcement in C HAL | Not implemented |
| Device busy/status polling and command-level SPI behavior | Not implemented |
| Physical MB85RS64V FRAM driver | Not implemented |
| STM32 target backend, linker script and boot supervisor | Not implemented |
| Renode/QEMU target firmware execution | Not established |
| KiCad source project and electrical HIL evidence | Not established |
| Physical power, latency, endurance and reliability measurements | Not established |

Do not infer physical behavior from the current timing constants. They are model parameters, not measurements. Pin the exact component suffix and datasheet revision before implementing geometry or making timing claims.

## 8. Design references

- [littlefs](https://github.com/littlefs-project/littlefs) — copy-on-write metadata and power-loss testing.
- [Zephyr Flash API](https://docs.zephyrproject.org/latest/hardware/peripherals/flash.html) — flash abstraction and device capability model.
- [MCUboot design](https://docs.mcuboot.com/design.html) — boot-state persistence and interrupted image update recovery.
- [Renode](https://github.com/renode/renode) — virtual platform once a target firmware exists.

These projects are design references, not evidence that AegisMem currently provides equivalent guarantees.
