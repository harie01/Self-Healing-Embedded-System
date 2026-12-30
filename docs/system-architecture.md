# AegisMem System Architecture — Rev B2-J / Journal v3

**Current implementation reference:** `challenge` branch. The current carrier is Rev B2-J and the persistent journal wire format is v3. Earlier Rev A / v2 descriptions are historical and must not be used to assemble or provision the current prototype.

## Purpose and scope

AegisMem is a fault-aware embedded storage controller demonstrator. It detects selected persistent-data integrity failures, validates a recovery source, records recovery intent, quarantines a suspect logical block, relocates recoverable data to a tested spare, verifies the new copy, and enters a defined degraded or fail-closed state when recovery cannot be justified.

It is a firmware-managed external-storage prototype. It does not repair memory cells, repair arbitrary internal MCU flash, authenticate hostile writers, or establish safety certification.

## Current hardware configuration

| Function | Current design |
|---|---|
| MCU | STM32L432KC on NUCLEO-L432KC |
| External NOR | Winbond W25Q16RVCNJM, W25Q16RV family, 16 Mbit / 2 MiB |
| Journal | RAMXEED MB85RS64T, 64 Kbit / 8 KiB SPI FeRAM |
| Supervisor | TI TPS3828-33DBVR, active-low open-drain RESET |
| Carrier | KiCad Rev B2-J, 2-layer, 62.1 × 48.1 mm |
| Initial clocks | 4 MHz MSI SYSCLK; 1 MHz SPI1 |
| Firmware | Portable C99 recovery engine plus STM32L432 target adapter |

The NUCLEO supplies the MCU, ST-LINK/debug interface and USB virtual COM. The carrier adds external NOR, FRAM and reset/watchdog supervision. Confirm the exact NUCLEO board revision, solder bridges, component order codes and connector mating before assembly.

## Data and recovery path

```text
Application data
    |
    v
C99 recovery engine
    |-- SECDED / CRC integrity checks
    |-- recovery-source verification
    |-- fault classification and spare validation
    |-- durable journal intent
    |-- quarantine -> erase -> program -> readback verify
    |-- mapping commit -> degraded / fail-closed policy
    |
    +---- Host/model storage backend
    |
    +---- STM32 physical storage adapter
              |-- SPI NOR (W25Q16RV)
              +-- SPI FRAM (MB85RS64T)
```

The NOR and FRAM share the MCU, SPI bus, carrier PCB and power domain. They are separate devices, but they are **not independent failure domains**. Three logical journal replicas on one FRAM die do not protect against complete FRAM, MCU, SPI-bus, PCB or common-power failure.

## Journal v3 — current persistent format

The current serialized journal is **192 bytes per slot**, encoded explicitly in fixed-endian fields; firmware does not persist a compiler-dependent C struct image.

- Three logical replicas, each with two alternating slots: six slots total.
- Six journal slots consume 1,152 bytes of the 8,192-byte MB85RS64T (14.06%).
- Two additional 80-byte copy-on-write wear records live at FRAM offsets 0x0500 and 0x0550. Each NOR erase increments and verifies the inactive record before issuing the erase; factory re-provisioning imports the latest journal counters before clearing journal slots.
- The journal stores the recovery map, generation/sequence metadata, integrity fields and 16 saturating 32-bit erase-intent counters.\n- When a task is durably shed, its backup pointer is set to 0xFF and the block returns to the free-spare pool; critical-task backups remain reserved. A shed task's active location is retained for diagnosis but is not treated as an assigned running block.
- Physical NOR logical block n maps to sector 16n (64-KiB spacing). This separates local erase regions, not die/bus/power failure domains.
- Journal commits require a 2-of-3 replica quorum. Each replica alternates between its two slots.
- The commit marker is validated during decode; a torn/incomplete record is not accepted as committed.
- NOR erase intent is persisted before an erase that may start. A power cut after the journal commit but before the NOR erase can conservatively over-count one erase intent; the policy must not under-count an erase that may have started.
- The allocator refuses a spare/reclaimed sector at or above the configured 100,000-cycle minimum-endurance threshold for the selected W25Q16RV profile.
- Journal v1/v2 media are not migrated in place by this prototype. Provisioning must be treated as destructive and explicitly controlled; a deployed product needs a transactional migration procedure.

This is a logical redundancy scheme, not independent physical TMR. The FRAM is one physical component and one common failure domain.

## Transactional relocation

A recovery transaction is designed around durable, verifiable state transitions:

1. Verify the source/recovery copy before destructive work.
2. Commit quarantine/recovery intent to the journal quorum.
3. Select and reserve a spare using persisted wear counters.
4. Commit erase intent before NOR erase.
5. Erase and program using page-aware NOR operations.
6. Read back and verify the destination.
7. Commit the new mapping.
8. Retire/release the old mapping only after the new mapping is durable.

The exact implementation and error propagation are defined in `c_core/src/aegismem_engine.c`, `c_core/src/aegismem_journal.c` and the physical storage adapter. Host fault injection and virtual SPI tests exercise software interruption points; they do not reproduce analog supply collapse or silicon-internal flash behaviour.

## Watchdog policy

The TPS3828 watchdog is edge-triggered by a falling transition on WDI. The firmware keeps WDI inactive during early startup and services it only after a successful health cycle. Driver polling loops, delays and UART routines must not independently refresh the watchdog. Recovery is deliberately bounded so a bad spare candidate does not cause an unbounded blocking retry loop in one health cycle.

TI lists a **1.6-second nominal** watchdog timeout for TPS3828 and a 200-ms reset delay. Do not treat the nominal value as a guaranteed minimum. The acceptance budget must use the minimum timing limit and conditions in the exact TI datasheet revision and must be measured on the assembled target. The TPS3828 WDI high-impedance behaviour and external pull-down arrangement must match the schematic and bring-up guide.

The watchdog is a reset supervisor, not a memory-fault detector or independent recovery controller.

## Current firmware control flow

```text
Reset
  -> clocks / GPIO / SPI / UART init
  -> probe NOR JEDEC ID and FRAM RDID
  -> load and validate journal
  -> verify Golden Core integrity anchor
  -> execute one bounded health/recovery cycle
       -> successful cycle: service WDI
       -> recovery pending: preserve durable state; continue next cycle
       -> unsafe / invalid state: do not service WDI; fail closed
  -> repeat
```

The 80-byte Golden Core is an integrity anchor, not an executable bootloader or an independent recovery processor. It does not provide a second physical MCU or a separate power domain.

## Board interface summary

| Signal | NUCLEO-L432KC | Device |
|---|---|---|
| SPI SCK / MISO / MOSI | NUCLEO: PB3 / PB4 / PB5; legacy Rev A: PA5 / PA6 / PA7 | Shared NOR + FRAM |
| NOR CS# | PA4 | W25Q16RVCNJM |
| FRAM CS# | PB0 | MB85RS64T |
| Watchdog WDI | PB1 | TPS3828 pin 4 |
| RESET# | NRST | TPS3828 pin 1, open-drain |
| UART | ST-LINK VCP | USB serial diagnostics |

See `docs/nucleo-l432kc-prototype.md`, `docs/hardware-bring-up-guide.md` and `hardware/kicad/aegismem-nucleo-carrier-rev-b2j/` for the revision-specific wiring and CAD source.

## Evidence boundaries and non-claims

- C99 unit tests and sanitizer runs are host execution.
- Python campaign results are software simulation.
- Model-driven SPI tests are virtual HIL against software device models.
- ARM ELF/linker/stack checks are cross-build and static analysis, not target execution.
- KiCad ERC/DRC and release-manifest checks are CAD/static artifact checks, not physical assembly validation.
- Physical NOR/FRAM communication, power-cut recovery, brownout behaviour, reset timing, watchdog margin, power consumption, runtime stack watermark, thermal/environmental performance, EMI/ESD and endurance have **not** been measured on an assembled board.
- The <=2 W requirement remains an unmeasured design target; do not present a datasheet-based estimate as measured power.
- The current TPS3828 and MB85RS64T constrain the external-component temperature intersection to -40°C to +85°C; the selected NOR is specified to +105°C.
- The board and software are an engineering demonstrator, not a production-qualified or safety-certified product.



## Confidence-aware fault classification (implemented)

The engine distinguishes a correctable SECDED event from an uncorrectable integrity failure.

- A single-bit error is treated as a **transient/suspect** event only when SECDED corrects the codeword and the independent block CRC32C still matches the task's expected CRC.
- Before any destructive relocation work, the source block is marked `BLOCK_SUSPECT` and that state is committed to the FRAM journal quorum.
- Recovery data is read from the independently validated persistent task backup. A free spare is erased only after its erase-intent counter has been committed; the new copy is read back and verified before the task mapping is switched.
- The original source remains `BLOCK_SUSPECT`, excluded from allocation, rather than being mislabeled `BLOCK_DEAD`. The system remains explicitly degraded.
- An interrupted scrub resumes from the durable SUSPECT state after cold boot. A corrected event increments `transient_repairs` only after a replacement mapping is committed.
- Double-bit ECC errors, CRC mismatches, bus failures and other uncorrectable integrity outcomes continue through the permanent-failure path; a single corrected bit alone does not prove a permanent cell defect.

This is a firmware policy improvement, not physical proof that an error was transient. A persistent weak cell can also produce a correctable error; quarantining it as SUSPECT is deliberately conservative. The prototype does not yet perform a safe requalification/reuse test for suspect blocks.
