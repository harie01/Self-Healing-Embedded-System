# Primary-Source Research, Failure Analysis & Engineering Gap (EC-02)

**Project:** **AegisMem** — Deterministic, Zero-Heap, Dual-Tier Self-Healing Memory Architecture  
**Competition:** Design Hacks — Beyond the Blueprint (Track EC-02)  
**Team:** The Maniacs | Panimalar Engineering College, ECE

---

## 1. Real-World Failure Evidence (Verified Primary Sources)

Permanent memory hardware failure in unreachable embedded systems is not theoretical—it has repeatedly crippled flagship deep-space and remote missions.

### Case Study 1: NASA Voyager 1 Flight Data Subsystem (FDS) Permanent Memory Chip Failure (2023–2024)
- **What happened:** In November 2023, Voyager 1 began transmitting an unreadable, repeating binary pattern instead of valid science and engineering telemetry. In March 2024, JPL engineers sent a "poke" command to dump FDS memory and pinpointed the root cause: **a single permanently failed memory chip** holding roughly **3% of FDS memory**, including critical software code that packaged telemetry.
- **How it was fixed:** Because the chip could not be repaired or swapped at >24 billion km from Earth, NASA engineers spent **five months** manually splitting the affected code into smaller chunks, relocating them into healthy sections of FDS memory, and updating all memory references—restoring engineering telemetry in April 2024 and all four science instruments by June 2024.
- **Primary Sources:**
  - NASA Voyager Blog (April 4, 2024): [Engineers Pinpoint Cause of Voyager 1 Issue, Are Working on Solution](https://blogs.nasa.gov/voyager/2024/04/04/engineers-pinpoint-cause-of-voyager-1-issue-are-working-on-solution/)
  - NASA JPL News (April 22, 2024): [NASA's Voyager 1 Resumes Sending Engineering Updates to Earth](https://www.jpl.nasa.gov/news/nasas-voyager-1-resumes-sending-engineering-updates-to-earth/)
  - NASA JPL News (June 13, 2024): [Voyager 1 Returning Science Data From All Four Instruments](https://www.jpl.nasa.gov/news/voyager-1-returning-science-data-from-all-four-instruments/)
- **Design Decision Informed:** AegisMem automates exactly what JPL had to do manually over 5 months—**autonomous on-board permanent fault localization, bad-block isolation, and atomic task relocation**—while transmitting a compact **20-byte delta-telemetry packet** so ground operators stay informed even over slow/intermittent links.

### Case Study 2: NASA Mars Exploration Rover Opportunity Flash Memory Wear-Out & "Amnesia" (2014–2015)
- **What happened:** After >10 years on Mars, one of Opportunity's **seven flash memory banks (Bank 7)** permanently degraded and stopped accepting writes. Attempting to use the failing bank caused **persistent computer resets and "amnesia" events**, forcing the rover into a degraded "no-flash" (RAM-only) mode until engineers uploaded a software patch to wall off Bank 7 completely.
- **Primary Sources:**
  - NASA JPL News (Dec 11, 2014): [Opportunity Working in No-Flash Mode for Now](https://www.jpl.nasa.gov/news/opportunity-working-in-no-flash-mode-for-now/)
  - NASA JPL News (March 23, 2015): [NASA Reformats Memory of Longest-Running Mars Rover](https://www.jpl.nasa.gov/news/nasa-reformats-memory-of-longest-running-mars-rover/)
- **Design Decision Informed:** Flash wear-out and stuck-at faults cause reset loops if the firmware keeps targeting the worn bank. AegisMem tracks **per-block erase wear** (preferring lowest-wear spares), isolates worn banks permanently in a **non-volatile TMR Fault Map**, and supports **graceful degraded operation** down to a protected **Golden Core** rather than crashing.

### Case Study 3: Semiconductor & Academic Fault-Tolerance Literature
- **Transient vs. Permanent Fault Discrimination & ECC Scrubbing:** Adaptive fault-tolerance literature highlights that naive block blacklisting on *transient* Single-Event Upsets (SEUs) prematurely exhausts spare memory, whereas ignoring *permanent* stuck-at faults traps systems in crash loops.
  - Reference: *Electronics* (MDPI, 2020), [Proposal of an Adaptive Fault Tolerance Mechanism to Tolerate Intermittent Faults in RAM](https://www.mdpi.com/2079-9292/9/12/2074)
- **Semiconductor Memory Physics (Verified Datasheets):**
  - NOR Flash (e.g., [Winbond W25Q16JV](https://www.digikey.com/htmldatasheets/production/3221237/0/0/1/w25q16jv.html)) has ~100,000 erase cycles/sector and 45 ms typical 4-KB sector erase latency—making it poor for frequently updated metadata journals.
  - SPI FRAM (e.g., [Fujitsu MB85RS64V](https://www.fujitsu.com/uk/Images/MB85RS64V.pdf)) provides **$10^{12}$ read/write cycles/byte** with zero erase wait time at 1.5 mA typ—making it ideal for a Triple-Modular-Redundant (TMR) Fault-Map Journal.
  - Ultra-low-power MCU ([STMicroelectronics STM32L432KC](https://www.st.com/en/microcontrollers-microprocessors/stm32l432kc.html), 84 µA/MHz) + external watchdog supervisor ([TI TPS3823](https://www.ti.com/product/TPS3823), 1.6 s WDI) achieve full self-healing far below the EC-02 **2 W** power ceiling.

---

## 2. The Engineering Gap & What Is Genuinely New in AegisMem

Existing solutions fail EC-02 because they sit at two extremes: either **too weak** to survive permanent stuck-at faults (watchdogs, static A/B bootloaders) or **too expensive/power-hungry** for <= 2 W COTS nodes (radiation-hardened TMR hardware), while NAND FTLs protect *storage* rather than *live mission tasks + metadata anti-bricking*.

| Capability | Standard Watchdog Timer | Static Dual-Bank A/B Bootloader | Radiation-Hardened TMR Hardware | NAND FTL Wear-Leveling | **AegisMem (Ours)** |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **Survives 1 permanent stuck-at fault** | No (infinite crash loop) | Yes (1 static fallback) | Yes | Partial (data only) | **Yes (100% simulated)** |
| **Survives cascading multi-block faults (2–12+)** | No | No (dies when backup fails) | Only up to hardware redundancy | Partial | **Yes (100% simulated via spare pool + shedding + Golden Core)** |
| **Separates transient SEU from permanent stuck-at** | No | No | Hardware voting only | No (often retires healthy blocks) | **Yes (Hamming(72,64) SECDED + 0xAA/0x55 probe)** |
| **Metadata anti-bricking under power loss** | N/A | Fragile boot-flag flip | Hardware-dependent | Vulnerable to torn FTL tables | **Yes (TMR FRAM Journal, 0% bricking in 300 torn-write trials)** |
| **Priority-weighted task shedding + Golden Core** | No | No | Rare / custom | No | **Yes (CRITICAL > IMPORTANT > OPTIONAL -> Block 0 Golden Core)** |
| **Power & COTS Cost** | < 0.2 W / Low | < 0.3 W / Low | 5–50+ W / $50k–$200k+ | 0.5–3 W / Medium | **~0.28 W peak (datasheet calc.) / ~₹2,460 BOM** |

**Core Innovation Summary:** AegisMem unifies **six** normally separate reliability primitives into a single **zero-heap (`malloc`-free), deterministic C99 engine** sized for a 32-bit COTS microcontroller:
1. **Dual-Tier Integrity:** Word-level **Hamming(72,64) SECDED** (fixes 1-bit SEUs on the fly, flags 2-bit errors) + block-level **CRC32C (Castagnoli)**.
2. **Active Fault Discrimination:** Complementary `0xAA`/`0x55` stuck-at hardware probing prevents transient SEUs from wasting scarce spare blocks.
3. **Heterogeneous Non-Volatile Memory Split:** High-endurance ($10^{12}$ cycle) **SPI FRAM** stores the **3-copy TMR Versioned Fault-Map Journal** (336 B), eliminating metadata wear-out and torn-write bricking.
4. **Atomic Write-Verify-Switch Relocation:** Candidate spare blocks are written, read back word-for-word, and verified *before* updating the Relocation Table; secretly dead spares are rejected and blacklisted automatically.
5. **Graceful Degradation & Immutable Golden Core:** Priority-weighted task shedding reclaims healthy blocks for critical tasks before falling back deterministically to a hardware write-protected Block 0 Golden Core.
6. **20-Byte Binary Delta-Telemetry:** CRC32C-protected compact health frames fit comfortably over slow or intermittent deep-space/subsea links.
