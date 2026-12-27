# Round 1 Design Draft - EC-02

**Self-Healing Embedded Systems When Memory Hardware Fails Permanently**
Design Hacks 2026, Track 4 (Electronics and Communication Engineering)

> Status: **draft**. Sections follow the six Round 1 submission requirements
> (Problem Analysis & Root Cause, Objectives & Scope, Proposed Solution,
> Methodology & Technical Representation, Novelty & Feasibility, Testing &
> Validation Plan). Round 1 "will primarily assess problem understanding,
> engineering approach, technical reasoning, innovation, and feasibility rather
> than expecting a fully developed or validated prototype."

---

## 1. Problem Analysis & Root Cause Identification

### 1.1 Real-world case
In 2023-2024, NASA's **Voyager 1** Flight Data Subsystem (FDS) developed a
memory fault. A small permanently corrupted part of memory caused the spacecraft
to transmit meaningless data for months, until engineers relocated the affected
code into healthy memory, sending commands across a link with a round-trip time
of roughly two days.

### 1.2 Root causes of permanent memory failure
- **Radiation:** high-energy particles and accumulated dose damage memory cells
  (total ionising dose, displacement damage), especially in deep space.
- **Thermal cycling:** repeated heating and cooling stresses the silicon and
  interconnects.
- **Wear-out and ageing:** flash memory cells wear out after many erase/write
  cycles; oxide breakdown can leave cells unable to change state.
- **Manufacturing defects** that only appear after long operation.

These produce **permanent stuck-at faults**: a bit is frozen at 0 or at 1 and
ignores writes. This is different from a **soft error**, a temporary bit flip
where the cell itself is still healthy.

### 1.3 Why existing fixes fall short
- **Radiation-hardened, triple-redundant aerospace computers** tolerate faults
  but are very expensive, power-hungry and bulky for small satellites or remote
  sensors.
- **Ordinary watchdog timers** only reboot the processor. If the program or its
  data sits in permanently broken memory, every reboot returns to the same
  broken addresses and the crash repeats forever (crash-reboot loop).
- **ECC (error-correcting codes)** correct a limited number of bit errors per
  word, but a fully stuck region can exceed what ECC can correct, and ECC alone
  does not move code away from a dead region.

### 1.4 Impact
Loss of telemetry and control in systems nobody can physically reach: deep-space
probes, subsea observatories, nuclear-plant monitors and remote weather relays.
Communication links are slow or intermittent, so recovery must be autonomous and
must not depend on large uploads from the ground.

---

## 2. Objectives & Scope

### 2.1 Objectives
1. **Detect** permanent memory-region faults, not only single-bit glitches.
2. **Distinguish** permanent stuck-at faults from temporary soft errors.
3. **Isolate** dead blocks so they are never used again.
4. **Relocate** critical tasks to healthy spare blocks without bricking the node.
5. **Recover** into a safe degraded mode that keeps core telemetry/control alive.
6. Do all of this **autonomously**, with minimal ground-operator bandwidth.

### 2.2 Constraints (from the EC-02 statement)
| Constraint | Requirement |
|---|---|
| Platform & power | Resource-constrained microcontroller or FPGA node, **<= 2 W** |
| Communication | Slow, intermittent links |
| Autonomy | Automatic detection, isolation and safe degraded operation |
| Anti-bricking | Recovery must never permanently brick the node during relocation |
| Hardware | Commercially available (COTS) chips or synthesizable firmware/digital architectures |

### 2.3 Scope
- **In scope for Round 1:** firmware-first architecture, data structures,
  algorithms, diagrams, and a Python simulation as early evidence.
- **Later (prototype):** ESP32 proof-of-concept with software fault injection,
  serial telemetry dashboard and USB power measurement.
- **Out of scope:** building radiation-hardened silicon; physically damaging
  real flash chips.

---

## 3. Proposed Solution

A **self-checking bootloader plus background memory scrubber** running on a COTS
microcontroller. Memory is divided into fixed-size **blocks**. The firmware keeps
four data structures.

### 3.1 Data structure 1: Memory Block layout

```c
struct MemoryBlock {
    uint8_t  block_id;       // block number (0..15)
    uint32_t start_addr;     // where this block starts in memory
    uint16_t size_bytes;     // size of the block
    uint8_t  role;           // FAULT_MAP, GOLDEN, ACTIVE, BACKUP or SPARE
    uint8_t  data[SIZE];     // program code or data
    uint32_t stored_crc32;   // CRC32 fingerprint saved when the block was healthy
};
```

Proposed 16-block layout (as used in the simulator):

| Blocks | Role |
|---|---|
| 0, 1, 2 | Three redundant copies of the Fault Map |
| 3 | Golden Core safe-mode program |
| 4-7 | Active blocks of TELEMETRY, CONTROL (critical), SCIENCE_LOG, DIAGNOSTICS (optional) |
| 8-11 | Clean backup copies of those four tasks |
| 12-15 | Spare blocks, ready to take over |

### 3.2 Data structure 2: CRC32 fingerprint
Each block stores a **CRC32** of its contents. On every boot and during idle
"scrubbing" cycles, the firmware recomputes the CRC32. A mismatch means the
block is corrupted. A **write/read-back pattern test** (write `0xAA`, read back;
write `0x55`, read back) then decides whether the fault is a soft error
(repair by rewriting) or permanent (blacklist).

### 3.3 Data structure 3: redundant Fault Map (blacklist)

```c
struct FaultMap {
    uint8_t  block_status[16]; // 0 = HEALTHY, 1 = SUSPECT, 2 = DEAD
    uint8_t  fail_count[16];   // how many times each block failed a check
    uint8_t  generation;       // increases on every save (newest copy wins)
    uint32_t map_crc32;        // fingerprint of this copy of the Fault Map
};
```

Three copies are stored in separate blocks. Copies with a bad CRC32 are ignored,
and each entry is decided by **majority vote**. A corrupted copy that is still
writable is rewritten; a stuck copy is blacklisted. The Relocation Table is
stored together with the Fault Map so it is also triply redundant.

### 3.4 Data structure 4: Relocation Table

```c
struct RelocationEntry {
    uint8_t task_id;       // which task (Telemetry, Control, ...)
    uint8_t priority;      // 1 = CRITICAL (never drop), 2 = OPTIONAL (drop first)
    uint8_t active_block;  // healthy block the task currently runs from
    uint8_t backup_block;  // block holding the clean master copy
    uint8_t mode;          // NORMAL, RELOCATED, SHED or LOST
};
```

### 3.5 Golden Core safe mode
A tiny emergency program stored in its own block. If the critical telemetry task
cannot be restored anywhere, the bootloader starts the Golden Core, which:
- sends a very small health/status packet (dead-block list, mode, reset count),
- accepts small **delta patches** or commands from the ground,
- can itself be relocated to a spare block if its own block fails.

### 3.6 The four self-healing steps
1. **Detect:** CRC32 check of active blocks, backups and Fault Map copies.
2. **Isolate:** pattern test; permanent faults are marked DEAD in all copies of the Fault Map.
3. **Relocate:** atomic **write -> verify -> switch** into a healthy spare; if the
   spare fails verification it is rejected and the next spare is tried.
4. **Recover:** resume telemetry; if no spare is left, shed OPTIONAL tasks to
   free their blocks; if telemetry still cannot be restored, enter Golden Core.

---

## 4. Methodology & Technical Representation

### 4.1 Memory layout

```mermaid
flowchart LR
    subgraph FM["Fault Map (3 redundant copies)"]
        B0["Block 0<br/>Fault Map copy A"]
        B1["Block 1<br/>Fault Map copy B"]
        B2["Block 2<br/>Fault Map copy C"]
    end
    B3["Block 3<br/>Golden Core"]
    subgraph ACT["Active tasks"]
        B4["Block 4<br/>TELEMETRY (critical)"]
        B5["Block 5<br/>CONTROL (critical)"]
        B6["Block 6<br/>SCIENCE_LOG (optional)"]
        B7["Block 7<br/>DIAGNOSTICS (optional)"]
    end
    subgraph BAK["Clean backups"]
        B8["Block 8<br/>TELEMETRY backup"]
        B9["Block 9<br/>CONTROL backup"]
        B10["Block 10<br/>SCIENCE_LOG backup"]
        B11["Block 11<br/>DIAGNOSTICS backup"]
    end
    subgraph SP["Spare blocks"]
        B12["Block 12"]
        B13["Block 13"]
        B14["Block 14"]
        B15["Block 15"]
    end
```

### 4.2 Four-step self-healing flowchart

```mermaid
flowchart TD
    A["Boot or idle scrub cycle"] --> B["Load Fault Map: 3 copies, majority vote"]
    B --> C["1. DETECT: recompute CRC32 of each block"]
    C -->|"CRC matches"| Z["Continue normal operation"]
    C -->|"CRC mismatch"| D["Write/read-back test: 0xAA then 0x55"]
    D -->|"Writable: soft error"| E["Rewrite block from clean copy"]
    E --> Z
    D -->|"Stuck: permanent"| F["2. ISOLATE: mark block DEAD in Fault Map"]
    F --> G{"Clean backup available?"}
    G -->|"Yes"| H["3. RELOCATE: WRITE clean copy to healthy spare"]
    H --> I{"VERIFY spare read-back + CRC32"}
    I -->|"Spare bad"| J["Blacklist spare, try next spare"]
    J --> H
    I -->|"OK"| K["SWITCH: update Relocation Table (atomic commit)"]
    K --> L["4. RECOVER: resume telemetry, send health report"]
    G -->|"No spare left"| M{"Optional task still running?"}
    M -->|"Yes"| N["Shed OPTIONAL task, free its blocks"]
    N --> H
    M -->|"No"| O["4. RECOVER: GOLDEN CORE safe mode<br/>minimal telemetry + delta patches"]
```

### 4.3 System state machine

```mermaid
stateDiagram-v2
    [*] --> Boot
    Boot --> Normal: all critical blocks healthy
    Boot --> FaultDetected: CRC mismatch found at boot
    Normal --> FaultDetected: scrub finds CRC mismatch
    FaultDetected --> Normal: soft error, rewritten in place
    FaultDetected --> Relocating: permanent fault confirmed
    Relocating --> Normal: task moved to verified spare
    Relocating --> Degraded: no spare, optional task shed
    Degraded --> Relocating: freed block used as spare
    Degraded --> GoldenCore: critical telemetry cannot be restored
    Relocating --> GoldenCore: critical telemetry cannot be restored
    GoldenCore --> Degraded: repair patch received from ground
    GoldenCore --> [*]: Golden Core lost and no spare left
```

### 4.4 Anti-bricking rules
- Never overwrite the only clean copy of a task.
- Never change the Relocation Table until the new copy is written **and** verified.
- Save the Fault Map + Relocation Table copy by copy, with a generation counter,
  so a power loss during saving leaves at least one older valid copy.
- Keep the bootloader and Golden Core small so they are unlikely to be hit, and
  allow the Golden Core itself to be relocated.

---

## 5. Novelty & Feasibility

### 5.1 Novelty
- **Firmware-first healing on COTS parts:** instead of expensive
  radiation-hardened, triple-redundant computers, ordinary microcontrollers gain
  self-healing through a checking bootloader, scrubbing, and block relocation.
- **Permanent vs soft fault diagnosis:** the pattern test avoids blacklisting
  healthy blocks that only suffered a temporary flip.
- **Self-protecting blacklist:** triple Fault Map with majority voting.
- **Priority-aware degradation:** optional tasks are sacrificed first, and the
  Golden Core keeps a minimal link to the ground for tiny delta patches.
- **Safe updates:** atomic write-verify-switch prevents bricking during relocation.

### 5.2 Comparison

| Approach | Cost | Power | Handles permanent block faults | Fits small nodes |
|---|---|---|---|---|
| Rad-hard triple-redundant computer | Very high | High | Yes | Poor |
| Watchdog only | Very low | Low | No (crash loop) | Yes |
| ECC only | Low-medium | Low | Only limited bit errors | Yes |
| **Proposed COTS firmware-first design** | **Low** | **Low (target <= 2 W)** | **Yes, by isolation + relocation** | **Yes** |

### 5.3 Feasibility and estimated bill of materials (INR, ballpark)

| Item | Purpose | Approx. cost (INR) |
|---|---|---|
| ESP32 DevKit | Main COTS microcontroller | 350 - 600 |
| Push buttons (3-4) | Fault-injection triggers | 20 - 50 |
| LEDs + resistors | Show NORMAL / DEGRADED / GOLDEN states | 20 - 50 |
| SSD1306 OLED (optional) | Show memory map and status | 150 - 300 |
| Breadboard + jumper wires | Assembly | 150 - 250 |
| USB cable | Power and serial link | 100 - 200 |
| USB power meter (optional, can be shared/borrowed) | Measure power against the 2 W budget | 300 - 800 |
| **Total** | | **about 1,000 - 3,500** |

Prices are rough estimates from Indian hobby electronics sellers and should be
checked before buying.

### 5.4 Simulation evidence (already available)
The Python simulator in `simulator/self_healing_sim.py` implements all four data
structures and steps. Results from one run (simulated timing model, **not**
hardware measurements):

| Scenario / phase | Detection (ms) | Recovery (ms) | Telemetry uptime | Faults handled |
|---|---|---|---|---|
| A: Standard watchdog, 1 permanent fault | n/a | never | 23.1 % | 0 |
| B: Soft error in block 5 | 3.60 | 1.50 | 100 % | 1 |
| B: 1-block failure (block 4) | 1.60 | 5.40 | 100 % | 1 |
| B: 2-block failure (blocks 9 and 1) | 1.40 | 3.50 | 100 % | 1 |
| B: Bad spare during relocation | 1.60 | 8.40 | 100 % | 1 |
| B: Multi-block failure, optional task shed | 1.60 | 10.60 | 100 % | 2 |
| B: Heavy damage, Golden Core safe mode | 1.80 | 5.30 | 100 % | 2 |

Overall in Scenario B: telemetry uptime **100 %**, **7** faults handled, dead
blocks blacklisted: 1, 4, 5, 7, 9, 12, 13, 14, 15. The watchdog in Scenario A
crashed 7 times and kept rebooting into the broken block.

### 5.5 Risks and limitations
- Real stuck-at faults cannot be created safely inside a real chip, so the
  prototype will **emulate** them in software; this must be explained to judges.
- Internal ESP32 flash is accessed through a cache and erased in sectors, so the
  hardware version must adapt the write/read-back test (for example, test a
  reserved spare sector, or use external SPI flash/FRAM).
- Pattern tests add erase/write cycles; they are only run after a CRC mismatch.
- If the bootloader itself is damaged, healing cannot start; mitigated by keeping
  it small and optionally duplicated.
- Timing and power figures must be measured on hardware.

---

## 6. Testing & Validation Plan

### 6.1 Fault-injection test matrix

| # | Test case | Injection | Expected result | Simulator test |
|---|---|---|---|---|
| T1 | Normal boot | None | Mode NORMAL, no dead blocks | `test_normal_boot_is_clean` |
| T2 | CRC mismatch detection | Corrupt one active block | Fault detected and logged | `test_crc_mismatch_is_detected` |
| T3 | Soft vs permanent | Soft flip vs stuck-at | Soft repaired in place; permanent blacklisted | `test_soft_error_is_repaired_in_place_not_blacklisted`, `test_permanent_fault_is_blacklisted_and_relocated` |
| T4 | Fault Map redundancy | Corrupt 1 or 2 copies | Majority vote recovers the map | `TestFaultMapRedundancy` |
| T5 | Atomic relocation | Power loss before switch | Table unchanged, retry succeeds later | `test_relocation_is_atomic_when_interrupted_before_switch` |
| T6 | Anti-bricking | Spare also stuck | Bad spare rejected, next spare used | `test_anti_bricking_when_spare_is_also_bad` |
| T7 | Task shedding | No spares left + critical fault | Optional task shed, critical task relocated | `test_optional_task_is_shed_to_save_critical_task` |
| T8 | Golden Core fallback | All task blocks dead | Golden Core keeps minimal telemetry | `test_golden_core_fallback_when_telemetry_cannot_be_restored` |
| T9 | Golden Core damaged | Golden block stuck | Golden Core relocated to spare | `test_damaged_golden_core_is_relocated` |
| T10 | Baseline comparison | Permanent fault, watchdog only | Crash-reboot loop | `test_watchdog_crash_loops_on_permanent_fault` |

### 6.2 Measurable KPIs

| KPI | Definition | Target |
|---|---|---|
| Fault detection time | Time from start of check to confirmed fault type | As short as possible; measure on ESP32 |
| Recovery time | Time from confirmed fault to telemetry running again | Short compared with a telemetry cycle |
| Telemetry uptime | Telemetry cycles with valid telemetry / total cycles | Close to 100 % across injected faults |
| Recovery overhead | Extra memory used by backups, spares and Fault Map; size of health report sent to ground | Small reports suitable for slow links |
| Faults survived | Number of injected permanent faults handled without losing telemetry | All injected faults until Golden Core is also lost |
| Power | Average and peak power of the node | **< 2 W** (measured with USB power meter) |

### 6.3 Validation stages
1. **Simulation (done, Python):** all matrix tests pass in `tests/test_simulator.py`.
2. **Hardware prototype (ESP32):** port the same data structures to C/C++; emulate
   stuck-at faults by forcing bits in the read path; trigger faults with buttons.
3. **Measurement:** log detection and recovery times over serial; measure power;
   repeat each test several times and report averages.
4. **Demo:** show the watchdog crash loop first, then enable self-healing and
   show isolation, relocation, shedding and Golden Core live.
