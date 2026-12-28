# AegisMem Hardware-in-the-Loop (HIL) Test Procedure (S-06 / S-07)

**Status:** Procedure ready; **0 physical runs completed** (no assembled Rev A board yet).

## Equipment Required
- Assembled AegisMem Rev A PCB (or NUCLEO-L432KC + W25Q16JV + MB85RS64V + TPS3823 breadboard)
- Regulated 3.3 V current-limited bench power supply (set current limit to **100 mA** initially; **never apply 5 V to J3**)
- ST-LINK/V2 or V3 programmer wired to `J1` (SWD: `3V3`, `SWDIO`, `SWCLK`, `NRST`, `GND`)
- 3.3 V USB-UART adapter wired to `J2` (`GND`, `TX`→adapter RX, `RX`←adapter TX)
- Digital multimeter (to measure millivolts across `R14 = 0.1 Ω`)

## Test Sequence

1. **Cold visual & continuity check:** Verify no shorts between `VIN_3V3`, `+3V3`, and `GND`. Confirm `J4` and `J5` jumpers are fitted.
2. **Power-up & quiescent current:** Apply 3.3 V to `J3`. Confirm `D3` (POWER) illuminates. Measure voltage across `R14` (`TP1`–`TP2`) and compute `I = V / 0.1 Ω`. Record raw mV and mA.
3. **SWD flash:** Flash `aegismem_stm32l432.elf` via ST-LINK on `J1`.
4. **UART banner check:** Run `python tools/hil/hil_runner.py --port <COMx>`. Verify:
   - `NOR JEDEC ID : 0x00EF4015`
   - `FRAM RDID    : 0x047F0302`
   - `VDD` between 3200–3400 mV
5. **Manual reset test:** Press `SW1` (pulls `TPS3823` `MR#` low). Verify clean reboot and banner re-emission.
6. **Fault-injection test — J4 open (NOR CS disconnected):** Remove `J4` jumper, reset board. Verify `D1` (FAULT) asserts and `NOR JEDEC ID` reads `0x00FFFFFF` / `0x00000000`. Refit `J4`.
7. **Fault-injection test — J5 open (FRAM CS disconnected):** Remove `J5` jumper, reset board. Verify `D1` (FAULT) asserts and `FRAM RDID` fails. Refit `J5`.
8. **Watchdog test:** Halt CPU in debugger so `PB1` stops toggling; verify `TPS3823` resets MCU after ~1.6 s.
