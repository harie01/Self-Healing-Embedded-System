# AegisMem Rev A — four-layer prototype

## Purpose
A standalone embedded memory-integrity and recovery demonstrator. The STM32 controls external SPI NOR and FRAM, detects data errors in firmware, and records recovery state. This PCB does not itself prove that recovery firmware works.

## Main devices
- U1 STM32L432KCU6: controller.
- U2 W25Q16JVSS: 16-Mbit (2-MiB) SPI NOR Flash.
- U3 MB85RS64V: 64-Kbit (8-KiB) SPI FRAM. FRAM is for journal/metadata and small critical records, not a full mirror of the 2-MiB NOR.
- U4 TPS3823-33DBVR: 3.3-V supervisor, active-low push-pull reset, 2.93-V nominal threshold, 200-ms reset delay and 1.6-s watchdog.

## Board stack-up
Four copper layers:
1. F.Cu — components and signal routing.
2. In1.Cu — dedicated GND plane; no routed signals.
3. In2.Cu — dedicated +3V3 plane; no routed signals.
4. B.Cu — signal routing.
The autorouter is deliberately restricted to F.Cu and B.Cu. Inner planes are added after routing and filled separately.

## MCU allocation
- PA0 (pin 6): FAULT LED.
- PA1 (pin 7): RECOVERED LED.
- PA4 (pin 10): NOR chip-select through removable J4 link.
- PA5/PA6/PA7 (pins 11/12/13): SPI SCK/MISO/MOSI.
- PB0 (pin 14): FRAM chip-select through removable J5 link.
- PB1 (pin 15): TPS3823 WDI.
- PA9/PA10 (pins 19/20): UART TX/RX.
- PA13/PA14 (pins 23/24): SWDIO/SWCLK.
- NRST (pin 4): supervisor reset output and SWD reset.
- PH3/BOOT0 (pin 31): 10k pull-down.

## Watchdog behaviour
R7's fixed 100k pull-down has been removed. TI states that a static WDI level beyond the watchdog timeout triggers reset; a floating WDI input internally generates pulses to prevent an unintended watchdog reset. PB1 remains connected so firmware can deliberately service the watchdog. Firmware must toggle WDI within the 1.6-s timeout if watchdog operation is enabled.

## Power
J3 accepts a regulated 3.3-V input only; 5 V must never be applied. There is no onboard regulator or reverse-polarity protection. R14 is a 0.1-ohm series shunt; measure the voltage across R14 and calculate current using I = V/R. Use a current-limited bench supply and confirm polarity before power-up.

## Fault-injection and observability
- J4 disconnects NOR chip-select when its jumper is removed.
- J5 disconnects FRAM chip-select when its jumper is removed.
- TP1-TP9 expose input/output rails, GND, NRST and SPI/chip-select signals.
- D3 indicates power; D1 indicates fault; D2 indicates recovered state.
- SW1 pulls supervisor MR low for a manual reset.

## Memory limitations
W25Q16JV is 16 Mbit = 2 MiB. MB85RS64V is 64 Kbit = 8 KiB. The FRAM can hold a journal and selected critical records, but cannot mirror the full NOR device. The firmware architecture must define a trusted backup strategy and must never claim recovery where no valid copy exists.

## Datasheet verification references
- ST STM32L432KB/KC datasheet: https://www.st.com/resource/en/datasheet/stm32l432kc.pdf
- Winbond W25Q16JV datasheet: https://www.winbond.com/pdf-c9/w25q16jvssiq.pdf
- Fujitsu/RAMXEED MB85RS64V datasheet: https://www.fujitsu.com/uk/Images/MB85RS64V.pdf
- TI TPS382x datasheet: https://www.ti.com/lit/ds/symlink/tps3823.pdf

## Open release gates
- Confirm exact orderable package suffixes and footprints against the purchased reels.
- Confirm selected LED MPNs and tactile-switch MPN.
- Confirm the chosen PCB manufacturer's 0.12-mm minimum track width, 0.20-mm clearance and via capability.
- Review current shunt dissipation and actual load current.
- Run ERC/DRC after every change and inspect the final schematic, copper stack-up and 3D renders.
- Physical power-up, SPI, reset, watchdog and fault-recovery testing remain outstanding.
- This is a prototype design, not yet a fabrication release.
