> **Superseded by Rev B2-J (2026-12-30):** This B2i document describes the earlier PA5/PA6/PA7 SPI routing and SB16/SB18-off assembly constraint. Do not use it for the current B2-J carrier. The current design routes SPI1 on PB3/PB4/PB5; see docs/nucleo-l432kc-prototype.md and hardware/kicad/aegismem-nucleo-carrier-rev-b2j/README.md.

# AegisMem - Physical Validation Plan (Rev B2-I)

**Purpose:** turn the CAD-verified design into a reproducible physical demonstrator. No physical tests below have been run yet.

## Gate 0 - Pre-power inspection

- Verify exact NUCLEO-L432KC board revision.
- Verify CN3/CN4 pin-1 orientation from the component side against ST UM1956.
- Set/check SB16 and SB18 OFF so PA5/PA6 SPI routing remains isolated from PB6/PB7.
- Inspect U1/U2/U3 package markings and pin-1 orientation.
- Inspect solder joints, solder bridges, lifted pads and connector alignment.
- Check continuity for +3V3/GND, NRST, SPI, CS# and WDI.
- Measure resistance from +3V3 to GND before power.

**Pass evidence:** signed inspection sheet, continuity table and clear top/bottom board photographs.

## Gate 1 - Controlled power-up

- Use a current-limited 3.3 V supply for first power-up.
- Record rail voltage at U1/U2/U3 and idle/peak current.
- Verify no unexpected heating.
- Confirm RESET# release after the supervisor startup interval.

**Pass evidence:** voltage/current readings and oscilloscope capture of NRST.

## Gate 2 - SPI NOR

- Read JEDEC ID with command 0x9F; expected bytes: EF 40 15.
- Verify status-register reads.
- Erase one test sector, program deterministic patterns and read back.
- Repeat at conservative SPI clock and configured firmware clock.
- Verify WP#/HOLD# inactive levels and chip-select jumper operation.

**Pass criteria:** correct ID; 100% byte-for-byte readback; no bus contention or unexplained timeout.

## Gate 3 - SPI FRAM

- Write/read 0x00, 0xFF, walking-bit, alternating-bit and pseudorandom patterns.
- Repeat across the full address range and across power cycles.
- Verify CS# isolation and WP#/HOLD# inactive levels.

**Pass criteria:** 100% readback match across repeated passes and power cycles.

## Gate 4 - Watchdog and reset supervisor

- Measure VDD, WDI and RESET# during power-up.
- Toggle WDI and confirm no unintended reset.
- Stop WDI transitions and measure RESET# assertion against the TPS3828-33 datasheet.
- Restart WDI and verify reset release.
- Verify external NRST pull-up and MCU reset polarity.

**Pass criteria:** measured timeout and reset behavior within the selected supervisor datasheet limits.

## Gate 5 - Persistent recovery and power interruption

- Store a known-good payload and backup.
- Interrupt power at controlled points before, during and after journal commit.
- Reboot and verify valid old or new committed state.
- Repeat during NOR erase/program and FRAM journal update.
- Record recovery state transitions and checksums.

**Pass criteria:** no silent corruption; every reboot yields a valid committed record or explicit fail-closed state.

## Gate 6 - Fault injection

- Inject correctable and uncorrectable data corruption in a test record.
- Corrupt CRC/ECC metadata independently.
- Invalidate a backup and verify recovery refuses unsafe restoration.
- Use J5/J6 fault links only in documented safe positions.
- Exhaust spare capacity and verify TASK_FAILED_CLOSED / SYS_FAIL_CLOSED.
- Confirm telemetry remains available where specified.

**Pass criteria:** faulty blocks quarantined; relocated records verified; no silent Golden Core substitution; critical no-spare case fails closed.

## Gate 7 - Runtime stack watermark

The target instrumentation is implemented in:
- `firmware/src/aegismem_stack_watermark.c`
- `firmware/include/aegismem_stack_watermark.h`

It initializes before `main()`, paints unused MSP stack words, and samples after each main-loop health cycle. Inspect these debugger-visible symbols after the workload:
- `aegis_stack_watermark_peak_used_bytes`
- `aegis_stack_watermark_initialized`
- `aegis_stack_watermark_overflow_detected`

Run the maximum nested recovery path, telemetry, interrupt activity and fault handling. Repeat from cold boot and record the highest observed value.

**Acceptance target:** peak usage <= 6,553 bytes (80% of the 8,192-byte reserved stack), with at least 20% measured margin. This is a target, not a measured result.

## Required test report fields

Board revision/serial, NUCLEO revision, component MPN/top marking, supplier lot, supply voltage, idle/peak current, SPI clock, NOR JEDEC ID, FRAM pattern count, RESET# timing, WDI timeout, power-cut count, recovery outcomes, injected faults, fail-closed outcomes, peak stack bytes, remaining stack margin, test operator and date.

**Current status:** Gate 0-7 NOT RUN on physical hardware. Firmware stack instrumentation is build-verified, but no runtime watermark measurement exists.
