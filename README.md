# Self-Healing-Embedded-System
Self-Healing Embedded Systems When Memory Hardware Fails Permanently

**Design Hacks 2026 - Track 4 (ECE) - Problem EC-02**

This repository holds our team's work on EC-02: designing a low-power (2 W or less)
embedded system, built from ordinary commercial (COTS) chips, that can **detect**
permanently dead memory blocks, **isolate** them, **relocate** critical tasks to
healthy memory, and **recover** into a safe degraded mode, all by itself.

The idea comes from NASA's **Voyager 1** Flight Data Subsystem memory fault
(2023-2024), where a small permanently corrupted piece of memory made the
spacecraft send meaningless data for months, until engineers relocated the code
into healthy memory from billions of kilometres away.

---

## What is in this repository

| Path | What it is |
|---|---|
| `README.md` | This file: overview, setup, roadmap |
| `docs/lesson1-basics.md` | **Start here.** Beginner lesson: boot sequence, Flash vs RAM, soft vs permanent faults, watchdogs, CRC32, fault map, safe relocation |
| `docs/round1-design.md` | Round 1 submission draft, organised in the 6 sections required by Design Hacks 2026 |
| `simulator/self_healing_sim.py` | Python simulation of the self-healing system (no hardware needed) |
| `tests/test_simulator.py` | Automated tests that check every core behaviour of the simulator |

---

## How to open and run it in PyCharm (Windows)

You only need **Python 3.8 or newer**. No extra packages are required: everything
uses the Python standard library (`zlib`, `dataclasses`, `enum`, `unittest`).

1. **Get the project**
   - In PyCharm: **Git > Clone...**, paste
     `https://github.com/harie01/Self-Healing-Embedded-System.git`, click **Clone**.
   - Or download the ZIP from GitHub and open the folder in PyCharm with **File > Open**.
2. **Choose the Python interpreter** (first time only):
   **File > Settings > Project > Python Interpreter > Add Interpreter > Add Local Interpreter**,
   pick your installed Python 3.
3. **Run the simulator**
   - Open `simulator/self_healing_sim.py`.
   - Right-click inside the file and choose **Run 'self_healing_sim'**.
   - The Run window shows Scenario A (a normal watchdog stuck in a crash loop),
     Scenario B (the self-healing engine surviving more and more damage) and a
     summary KPI table.
4. **Run the tests**
   - Right-click `tests/test_simulator.py` and choose **Run 'Unittests in test_simulator'**.
   - All tests should show green.

From a terminal (Command Prompt or the PyCharm Terminal), in the project folder:

```
python simulator\self_healing_sim.py
python -m unittest discover -s tests -v
```

---

## What the simulator shows

- **Memory model:** 16 blocks of 256 bytes. Blocks 0-2 hold three copies of the
  fault map, block 3 holds the Golden Core, blocks 4-11 hold four tasks
  (TELEMETRY and CONTROL are critical; SCIENCE_LOG and DIAGNOSTICS are optional)
  and their backups, and blocks 12-15 are spare blocks.
- **Fault injection:** any block can be given a permanent stuck-at-0 or
  stuck-at-1 fault, or a temporary soft bit flip.
- **Scenario A:** a standard watchdog keeps rebooting into the same broken block
  and never recovers.
- **Scenario B:** the self-healing engine repairs a soft error, survives a
  1-block failure, a 2-block failure (including a damaged fault-map copy), a
  spare block that is secretly broken (anti-bricking), a multi-block failure
  that forces optional tasks to be shed, and finally heavy damage that makes it
  fall back to Golden Core safe mode while telemetry keeps going.

**Honest limits:** the milliseconds in the output come from a *simulated* timing
model, not from a real chip. Power is not simulated; the 2 W budget must be
measured on real hardware later. Faults are injected in software because real
stuck-at faults cannot be created safely inside a real chip's flash.

---

## Zero-to-Hero roadmap

| Phase | Days | Goal |
|---|---|---|
| **1. Embedded memory fundamentals** | 1-2 | How a microcontroller boots (reset vector, bootloader, application), Flash vs RAM, soft errors vs permanent stuck-at faults, why watchdogs crash-loop. Read `docs/lesson1-basics.md`. |
| **2. Self-healing architecture and safety rules** | 3-4 | CRC32 checks, the 0xAA/0x55 write/read-back test, the redundant fault map, atomic write-verify-switch relocation, graceful degradation and the Golden Core. |
| **3. Python simulator in PyCharm** | 5-7 | Run, read and modify `simulator/self_healing_sim.py`; run the tests; collect detection time, recovery time and uptime for 1-, 2- and multi-block failures. |
| **4. Round 1 design document** | 8-10 | Finish `docs/round1-design.md` in the 6 required sections, add diagrams, and back the claims with simulator results. |
| **5. ESP32 hardware proof-of-concept** | Round 2 / live demo | Port the same data structures to C/C++ on an ESP32 DevKit, add fault-injection buttons and a dashboard, and measure power with a USB power meter. |

---

## Problem requirements (from the EC-02 statement, page 14)

- **Platform and power:** resource-constrained microcontroller or FPGA node, 2 W or less, slow or intermittent communication.
- **Autonomous self-healing:** detect permanent memory-region faults (beyond single-bit glitches), isolate bad blocks, keep core telemetry/control alive in a safe degraded mode.
- **Anti-bricking safety:** recovery needs minimal ground-operator bandwidth and must never permanently brick the node during code/state relocation.
- **Accessible hardware:** commercially available (COTS) chips or synthesizable digital/firmware architectures.
