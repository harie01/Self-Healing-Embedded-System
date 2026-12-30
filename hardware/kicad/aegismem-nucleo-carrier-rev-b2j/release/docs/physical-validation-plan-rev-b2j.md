# AegisMem - Physical Validation Plan (Rev B2-J)

**Purpose:** convert the CAD-verified B2-J carrier into a measured physical demonstrator. This plan is a test procedure, not evidence that the tests have passed.

**Current state:** Gates 0-8 are **NOT RUN** on populated hardware. CAD, firmware build, host fault campaigns and behavioural SPICE are not substitutes for the measurements below.

## Hardware under test

- Carrier: AegisMem Rev B2-J, 2-layer PCB, CAD extents 62.1 x 48.1 mm.
- Controller: separate ST NUCLEO-L432KC carrying the STM32L432KC.
- NOR: Winbond W25Q16RVCNJM, 16 Mbit. Logical block n maps to 4-KiB sector 16n (64-KiB spacing; sectors 0, 16, 32, ... 240).
- FRAM: RAMXEED MB85RS64TPNF-G-AME2, 64 Kbit. Journal slots occupy 0x0000..0x047F; dual-slot 80-byte wear metadata occupies 0x0500 and 0x0550.
- Supervisor: TI TPS3828-33DBVR.
- Firmware SPI profile: 2 MHz, low-speed STM32 GPIO output setting.
- Interface: 3.3 V only. Do not apply 5 V to the carrier.
- J7 pin order: 1=3V3, 2=GND, 3=PB6, 4=PB7, 5=CS_AUX#. J7 is unprotected; use short bench leads only and do not connect field cables.

## Gate 0 - Assembly and pre-power inspection

- Record PCB revision, NUCLEO-L432KC revision, device top markings, MPNs and lot codes.
- Confirm J1/J2 pin-1 orientation and mating height against the exact NUCLEO board revision.
- Confirm SPI1 continuity from CN3-14/CN3-15/CN4-15 to the memory devices (PB5/PB4/PB3). SB16/SB18 may remain factory-fitted because PA5/PA6/PA7 are disconnected from SPI. Record SB15 state and measure SCK edge quality with LD3 connected; open SB15 only if the measured load is unacceptable.
- Inspect U1/U2/U3 orientation, C1 placement beside U1 VDD, solder joints, bridges, lifted pads and connector alignment.
- Verify the four M2.5 mounting holes and mechanical clearance before installing hardware.
- Check continuity and resistance for +3V3/GND, NRST, SPI, NOR_CS#, FRAM_CS#, WDI and J7.
- Verify J5/J6 fault-injection links are in the documented normal operating positions before normal boot.

**Pass evidence:** signed inspection checklist, continuity/resistance table, clear top/bottom photographs and a board/NUCLEO revision record.

## Gate 1 - Controlled power-up and rail measurements

- First power-up from a current-limited 3.3 V bench source; set a conservative current limit and record the source boundary.
- Measure +3V3 at U1, U2 and U3; record idle, read, program, erase and recovery current.
- Observe startup inrush, rail droop, ripple and transient minima with an oscilloscope/current probe.
- Check for unexpected heating and verify RESET# release after the supervisor startup delay.
- Separately evaluate the documented USB CN1 power envelope only with SB1 OFF, successful USB enumeration and J7/external loads disconnected. Measure input voltage/current at CN1; do not add the carrier subtotal to this complete-node input measurement.
- Capture both average input power and transient peaks. A USB allocation is not a measured current clamp.

**Pass evidence:** calibrated instrument details, wiring diagram, voltage/current tables and oscilloscope captures. The 2 W compliance claim remains blocked until the complete node is measured under the evaluator's actual input boundary.

## Gate 2 - SPI NOR characterization

- Read JEDEC ID using command 0x9F; expected W25Q16RV-M bytes for BOM MPN W25Q16RVCNJM: `EF 70 15`.
- Verify status-register reads and WP#/HOLD# inactive levels.
- Erase a dedicated test sector, program deterministic and pseudorandom patterns, then read back and compare every byte.
- Repeat at the configured 2 MHz SPI rate and at a conservative diagnostic rate.
- Measure SCK/MOSI/MISO and NOR_CS# at the device pins; record overshoot, undershoot, ringing, rise/fall time and setup/hold margin.
- Exercise J5 only under controlled fault-injection procedure; restore normal chip-select routing afterward.
- Verify logical block addresses against the 64-KiB-spaced sector map; test sectors 0, 16, 32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224 and 240. Do not infer die-level independence from this spacing.

**Pass criteria:** correct JEDEC ID, complete byte-for-byte readback, no unexplained timeout, no illegal voltage excursion and no unintended simultaneous chip-select assertion.

## Gate 3 - SPI FRAM characterization

- Write/read all-zero, all-one, walking-one, walking-zero, alternating and seeded pseudorandom patterns.
- Exercise low, middle and final addresses, then perform a full-range test.
- Repeat across cold power cycles and verify WP#/HOLD# inactive levels.
- Measure FRAM_CS# and shared SPI waveforms at U3 pins; confirm no NOR/FRAM MISO contention.
- Verify the persistent journal's three logical copies are on one physical FRAM die; do not interpret them as independent physical failure domains.

**Pass criteria:** 100% readback match for the defined test matrix, correct chip-select isolation and no bus contention.

## Gate 4 - Supervisor, watchdog and reset

- Capture VDD, WDI and RESET# during cold start, warm reset and slow supply ramp.
- Toggle WDI at the firmware heartbeat interval and confirm no unintended reset.
- Stop WDI transitions and measure timeout to RESET# assertion; compare against TPS3828-33 datasheet limits and the selected timing corner.
- Measure reset delay/release after VDD crosses the supervisor threshold.
- Verify R1 NRST pull-up, R2 WDI bias and open-drain reset behavior under minimum/maximum supply and temperature conditions available to the lab.
- Repeat with the MCU held in reset and with watchdog servicing deliberately stopped.

**Pass evidence:** oscilloscope captures, measured WDI timeout/reset delay, VDD thresholds and datasheet comparison.

## Gate 5 - Brownout and power interruption

- Store a known-good payload and recovery metadata; record their CRC/ECC and journal sequence.
- Interrupt power at controlled points before, during and after journal intent, FRAM commit, NOR program and NOR erase.
- Repeat with slow ramp-down, fast removal and repeated brownout pulses within safe device limits.
- Reboot after every interruption and verify either the prior committed state, the new committed state or an explicit fail-closed state.
- Record the number of interrupted operations, recovery state, data checksums and supervisor output.

**Pass criteria:** no silent corruption; no unverified recovery copy is accepted; every reboot resolves to a verified committed state or explicit fail-closed outcome.

## Gate 6 - Runtime fault injection and recovery

- Inject single-bit and multi-bit data faults, CRC/ECC metadata faults and permanent stuck-at faults in a sacrificial test region.
- Corrupt the primary and backup independently; then test the documented active-plus-backup unrecoverable case.
- Use J5/J6 only with power removed before changing jumper positions; document the exact fault configuration.
- Exhaust spare capacity and verify `TASK_FAILED_CLOSED` / `SYS_FAIL_CLOSED` behavior.
- Confirm telemetry and diagnostic state remain available only where the firmware contract specifies.
- Verify relocated data by readback before releasing the recovered record to the application.

**Pass criteria:** faulty logical blocks are quarantined, recovered data is verified, unsafe restoration is refused and critical no-spare cases fail closed.

## Gate 7 - SPI bus and connector integrity

- Probe at U2/U3 and at the NUCLEO header, not only at the MCU pin.
- Verify shared SCK/MOSI/MISO routing and separate NOR/FRAM chip-select timing at 2 MHz.
- Check MISO high-impedance behavior while each device is deselected.
- Verify all 16 NUCLEO connector assignments and all five J7 pin assignments against the native PCB and schematic.
- Inspect J7 labeling against the pin order; never expose J7 to ESD-prone external wiring without adding a qualified protection/interface stage in a future revision.

**Pass evidence:** pin-to-net continuity matrix, logic-analyzer capture and scope screenshots.

## Gate 8 - Runtime stack watermark and worst-case execution

Instrumentation is implemented in:
- `firmware/src/aegismem_stack_watermark.c`
- `firmware/include/aegismem_stack_watermark.h`

It initializes before `main()`, paints unused MSP stack words and samples after each main-loop health cycle. Inspect:
- `aegis_stack_watermark_peak_used_bytes`
- `aegis_stack_watermark_initialized`
- `aegis_stack_watermark_overflow_detected`

Run maximum nested recovery, telemetry, interrupt activity, repeated fault handling and worst-case watchdog health cycles from cold boot. Record the highest observed value.

**Acceptance target:** peak usage <= 6,553 bytes (80% of the 8,192-byte reserved stack), with at least 20% measured margin. This is an acceptance target, not a measured result.

## Required test report

Record board/NUCLEO revisions, PCB serial, component MPNs and lot codes, instrument calibration, supply boundary, voltage/current and transient data, NOR JEDEC ID, FRAM pattern count, SPI clock and waveforms, RESET#/WDI timing, power-cut count, fault schedules, recovery outcomes, fail-closed outcomes, peak stack bytes, remaining stack margin, operator, date and attached raw captures.

**Release gate:** do not claim physical qualification, runtime recovery performance or complete-node 2 W compliance until the corresponding measured evidence is reviewed and signed off.
