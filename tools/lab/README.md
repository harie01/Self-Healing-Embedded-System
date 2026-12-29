# AegisMem Local Engineering Lab

A native desktop GUI for Windows and Linux. It uses Python Tkinter for controls and display, but the simulation source of truth is the repository's compiled C99 engine—not the separate Python teaching simulator.

## Requirements

- Python 3.10+
- GCC on PATH (MSYS2 UCRT64 GCC on Windows)
- Tkinter (normally included with Python; on Debian/Ubuntu install `python3-tk`)
- No pip packages required

## Run on Windows (PowerShell)

From the repository root:

~~~powershell
python tools\lab\aegismem_lab.py
~~~

If GCC is not found, install MSYS2 UCRT64 GCC, add `C:\msys64\ucrt64\bin` to PATH, then reopen PowerShell.

## Run on Linux

~~~bash
sudo apt install python3-tk build-essential
python3 tools/lab/aegismem_lab.py
~~~

## What it runs

The GUI invokes `experiments/build_library.py`, compiling the current C sources into a shared library. It then calls the existing `aegis_ffi_*` interface through `ctypes`.

The live fault lab supports factory initialisation, single-bit and double-bit transient injection, persistent stuck-at injection, health ticks, and a power-cut/cold-boot recovery sequence. It displays the actual C engine's 16 block states, task-to-block allocation, system state, telemetry liveness, counters and digital model time.

The benchmark tab runs `tools/engineering/run_fault_campaign.py`: 2,304 single-bit SECDED positions, 2,556 double-bit SECDED pairs, 64 persistent single-bit stuck-at cases, one persistent double-bit case, and 15 power-cut mutation boundaries. Results are written to `results/local_lab/fault_campaign.json` and can be exported as JSON/CSV.

## Evidence boundary

- The GUI executes the actual C99 engine and digital storage fault model. It is not an analog circuit simulator or STM32 instruction-set emulator.
- Model time is accumulated from operation timing constants; it is not measured wall-clock latency, MCU execution time, or logic-analyser timing.
- Fault injection changes simulated storage state, not a physical NOR/FRAM chip.
- Campaign pass counts are exercised cases and observed outcomes, not field reliability percentages.
- The current FFI does not expose raw block payload bytes, per-word ECC details, journal replica internals or a full event trace. The GUI intentionally does not fabricate those views.
- Physical board assembly, electrical bring-up, SPI signal integrity, power integrity, thermal behaviour and endurance remain separate validation tasks.

The Vercel React console remains a public read-only project/evidence viewer and STEP geometry explorer. Keep this local execution GUI on your PC; do not expose a local simulator endpoint to the public internet without a deliberate authentication and security design.
