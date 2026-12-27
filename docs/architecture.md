# AegisMem — Software & System Architecture

**Engine:** Zero-Heap Deterministic C99 Core (`c_core/`)  
**Memory Model:** 16 Logical Blocks (Block 0 = Immutable Golden Core, Blocks 1–15 = Active/Backup/Spare Pool)

---

## 1. Layered Architecture

```
+-------------------------------------------------------------------+
|  Application / Experiment Harness (Python ctypes / UART Ground)   |
+-------------------------------------------------------------------+
|  Layer 4: Self-Healing FSM & Task Manager (aegismem_engine.c)     |
|   - Scrubbing, Fault Discrimination, Atomic Relocation, Shedding  |
|   - Golden-Core Safe Mode, 20-byte Delta-Telemetry Encoder        |
+-------------------------------------------------------------------+
|  Layer 3: TMR Versioned Fault-Map Journal (aegismem_journal.c)    |
|   - 3-Copy FRAM Storage, Monotonic Seq#, CRC32C, Auto-Healing     |
+-------------------------------------------------------------------+
|  Layer 2: Dual-Tier Integrity Codec (aegismem_ecc.c)              |
|   - Hamming(72,64) SECDED + IEEE/Castagnoli CRC32C (0x82F63B78)   |
+-------------------------------------------------------------------+
|  Layer 1: Hardware Abstraction Layer (aegismem_hal.h / sim_hal.c) |
|   - Swappable HAL: Simulated Fault Backend <-> STM32 SPI Drivers  |
+-------------------------------------------------------------------+
```

---

## 2. Self-Healing State Machine

```mermaid
stateDiagram-v2
    [*] --> SYS_NORMAL
    SYS_NORMAL --> SYS_FAULT_DETECTED: SECDED/CRC mismatch
    SYS_FAULT_DETECTED --> SYS_NORMAL: 1-bit SEU scrubbed OK OR 0xAA/0x55 probe passes
    SYS_FAULT_DETECTED --> SYS_ISOLATING: Permanent stuck-at or wear-out confirmed
    SYS_ISOLATING --> SYS_RELOCATING: Mark BLOCK_DEAD + Atomic TMR FRAM commit
    SYS_RELOCATING --> SYS_NORMAL: Healthy spare verified & switched
    SYS_RELOCATING --> SYS_DEGRADED: Spares exhausted -> Shed OPTIONAL/IMPORTANT task
    SYS_DEGRADED --> SYS_GOLDEN_CORE_SAFE_MODE: Critical task has no healthy block left
    SYS_GOLDEN_CORE_SAFE_MODE --> SYS_GOLDEN_CORE_SAFE_MODE: Emit 20-byte emergency delta-telemetry
```

---

## 3. Core Data Structures (Zero-Heap, Bounded Static Allocation)

- `aegis_ecc_word_t` (9 B logical): 64-bit data word + 8-bit Hamming(72,64) SECDED byte (7 Hamming parity bits + 1 overall parity bit).
- `aegis_fault_map_t` (**112 B exact**): `magic` (`"AEGS"`), monotonic `seq_num`, `phase`, `sys_state`, `block_state[16]`, `fail_count[16]`, `tasks[4]` (`aegis_reloc_entry_t`), and `record_crc32c`.
- `aegis_telemetry_pkt_t` (**20 B exact**): `magic` (`0xA55A`), sequence number, system state, healthy/dead block counts, active/shed task masks, last fault block & type, SECDED/relocation/power-cut counters, and trailing 4-byte CRC32C.

---

## 4. Key Engineering Design Decisions

1. **Zero `malloc` / Bounded Memory:** Embedded safety-critical firmware cannot risk heap fragmentation or OOM crashes during fault recovery. Every structure in `c_core/` is statically bounded and verified clean under AddressSanitizer & UndefinedBehaviorSanitizer.
2. **Sequential TMR FRAM Commit:** Writing 3 FRAM slots sequentially with per-slot CRC32C and monotonic `seq_num` guarantees that a power cut at *any* byte boundary leaves at least 2 intact copies—allowing `aegis_journal_load()` to recover the freshest valid state and auto-heal the torn slot on next boot.
3. **Wear-Aware Spare Selection:** `find_best_free_spare()` selects the healthy unassigned block with the lowest `erase_count`, extending overall NOR Flash lifetime.

---

## 5. Honest Known Limitations

1. **Simulated Timing & Power:** Current latency (ms) and power (mW) numbers are derived from datasheet constants in the C99 HAL simulator; physical oscilloscope and INA219 bench validation on STM32L432KC + MB85RS64V + W25Q16JV is planned for Round 2.
2. **Triple-Slot Simultaneous FRAM Destruction:** If *all 3* TMR FRAM slots are corrupted simultaneously before any boot-time auto-heal occurs, `aegis_journal_load()` intentionally refuses to boot with stale/corrupt metadata (`AEGIS_ERR_JOURNAL_CORRUPT`) rather than risking silent corruption.
3. **Position-Independent Code (PIC) on Real MCU:** Relocating executable machine code across physical Flash addresses on Cortex-M4 requires compiling tasks with `-fPIC` / relocatable vector tables or staging code from external NOR into internal SRAM execution buffers; the current C99 engine validates the full data/state/relocation metadata layer.
4. **Immutable Reference Image Assumption:** The simulator models clean task recovery images stored in a protected read-only bank/Golden ROM; on real hardware, an uncorrupted backup bank or compact ground-uploaded delta patch supplies the clean bytes.
