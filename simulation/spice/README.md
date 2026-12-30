# AegisMem B2-J circuit-level SPICE validation

This directory contains a reproducible ngspice testbench mapped to the current Rev B2-J KiCad release netlist. It complements, but does not replace, the C-engine fault simulator, virtual SPI HIL, KiCad ERC/DRC or physical HIL.

## Run

From the repository root:

~~~powershell
python simulation\spice\verify_netlist.py
python simulation\spice\run_spice.py
~~~

Run it as part of the full local validation suite:

~~~powershell
python scripts\run_all_tests.py --with-spice
~~~

The runner prefers the ngspice shared library bundled with KiCad 10.0 on Windows. It also supports an ngspice command-line executable on PATH or via NGSPICE_EXE. Set AEGISMEM_NGSPICE_DLL if the shared library is installed elsewhere. On Linux, install ngspice with the distribution package manager. matplotlib is optional and is used only to render plots; the raw data and JSON report do not require it.

## What is modelled

| Test | Model and acceptance condition |
|---|---|
| 3V3 rail | Three 100 nF carrier capacitors, source R sweep 0.25/1/2/5 ohm, 100 nH source L, 5 mA assumed background, 15 mA NOR program/erase pulse, 0.8 mA conservative FRAM current envelope and a 25 uA provisional supervisor placeholder (not a guaranteed bound with WDI driven). Rail must remain above 3.00 V. |
| Brownout/reset | 2.86/2.93/3.00 V supervisor falling-threshold corners, 30 mV hysteresis for TPS3828-33, 10 kOhm RESET pull-up, 50 pF assumed reset load, and 120/200/300 ms reset-release delay corners. |

The ngspice switch model uses Vh=15 mV (half-band) with a +15 mV behavioural offset, giving 30 mV total hysteresis. Do not set Vh=30 mV: ngspice's switch hysteresis parameter is a half-width, not the full rising/falling separation.
| WDI bias | 190 uA worst-case WDI input-current equivalent compared with the fitted 1 kOhm pull-down and a 10 kOhm counterexample. Uses TI 0.3/0.7 VDD WDI thresholds. |
| Watchdog timing | Abstract edge-reset timer at 0.9/1.6/2.5 s. A healthy case receives WDI falling-edge events every 500 ms; a stalled case receives none. |
| SPI edges | 2 MHz clock, 25 ns low-speed GPIO edge envelope, 6 pF per memory input, 3 pF assumed trace capacitance, 20/40/80 ohm driver and 5/20/50 nH trace-inductance corners. The stricter FRAM VIH/VIL values (0.8/0.2 VDD) are used. |
| MISO contention | Negative test intentionally asserts both chip-selects and uses 50 ohm illustrative output resistance per memory device. It demonstrates a firmware mutual-exclusion requirement; it is not a vendor output-stage model. |

## Netlist-to-model traceability

verify_netlist.py parses the committed B2-J schematic.net release export and checks:
- U1 = TPS3828-33DBVR, U2 = W25Q16RVCNJM, U3 = MB85RS64TPNF-G-AME2;
- R1 = 10 kOhm, R2 = 1 kOhm, C1/C2/C3 = 100 nF;
- +3V3, GND, WDI, NRST, SPI_SCK, SPI_MOSI, SPI_MISO, NOR_CS_N and FRAM_CS_N pin membership;
- the firmware's 2 MHz SPI profile and explicit low-speed PB3/PB4/PB5 GPIO configuration for NUCLEO-L432KC (legacy Rev A retains PA5/PA6/PA7).

A mapping check failure aborts the SPICE run. The testbench is a simplified lumped abstraction, not a netlist auto-generated from every transistor/passive in the PCB.

## Datasheet basis

- TI TPS382x Rev O: VIT- min/typ/max 2.86/2.93/3.00 V; 30 mV VDD hysteresis for TPS3828-33; reset delay 120/200/300 ms; watchdog timeout 0.9/1.6/2.5 s; WDI input-current maximum 190 uA. https://www.ti.com/lit/ds/symlink/tps3828.pdf
- Winbond W25Q16RV Rev J: 256-byte page, 4 KiB sector, page-program/erase current envelope and 15 mA maximum program/erase load used here. https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf
- RAMXEED MB85RS64T: 10 MHz SPI maximum, 6 pF input capacitance and 0.8 mA maximum operating current at 10 MHz. The 0.8 mA value is used conservatively as a 2 MHz upper envelope. https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v1-E.pdf
- ST STM32L432KC DS11451 Rev 4, Table 59: low-speed GPIO mode has a 5 MHz maximum frequency at 50 pF and up to 25 ns rise/fall at 50 pF. The firmware selects low speed for 2 MHz SPI. https://www.st.com/resource/en/datasheet/stm32l432kc.pdf

## Explicit model limitations

- The NUCLEO 3V3 regulator is represented by a Thevenin source. Source resistance/inductance and the 5 mA background load are assumptions, not measured NUCLEO characteristics.
- The TPS3828 is represented by behavioural switches and RC timing fitted to datasheet min/typ/max values. The rail model's 25 uA VDD-current placeholder is not a guaranteed bound for the populated driven-WDI condition. TI's Rev O datasheet states that a TPS382x SPICE model is available in the product folder under Tools & Software; that exact vendor model has not yet been retrieved and validated with this ngspice runner, so the current result must remain labelled behavioural. This is not a transistor-level TI macromodel.
- NOR and FeRAM are represented by current and input-capacitance envelopes. Their internal memory cells, charge pumps, sense amplifiers and detailed dynamic currents are not simulated.
- The MCU is not transistor-level modelled. GPIO source resistance and trace parasitics are swept engineering assumptions.
- The 50 ohm MISO output resistance is illustrative only. It is used to expose the consequence of overlapping chip-selects, not to predict actual silicon contention current.
- The model does not establish power-fail data integrity, physical SPI signal integrity, regulator stability, EMC/ESD compliance, thermal performance, assembly quality or product reliability.

## Generated evidence

The runner writes:
- results/spice/summary.json — machine-readable pass/fail and metrics;
- results/spice/report.md — human-readable summary and limitations;
- results/spice/raw/*.dat — raw transient vectors;
- results/spice/*.png — optional plots.

Keep the source commit, generated report and raw data together. A finite set of passing simulations is not a hardware qualification.
