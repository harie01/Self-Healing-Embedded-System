# AegisMem System Architecture

## Purpose

AegisMem is a fault-aware embedded storage controller demonstrator. It monitors persistent storage, detects selected data-integrity faults, records recovery metadata, and attempts a controlled recovery path. The first physical implementation uses a commercial development board and external memory/supervisor parts; a custom PCB is not required to validate the core concept.

## System block diagram

~~~mermaid
flowchart LR
    HOST["PC / serial console"] <-->|USB virtual COM| STLINK["Onboard ST-LINK"]
    STLINK <-->|SWD + VCP| MCU["STM32L432KC<br/>NUCLEO-L432KC"]
    MCU <-->|SPI1 + separate CS| NOR["SPI NOR<br/>W25Q16RVCNJM (W25Q16RV family)"]
    MCU <-->|SPI1 + separate CS| FRAM["SPI FRAM<br/>MB85RS64T"]
    MCU -->|WDI heartbeat after healthy cycle| WD["TPS3828-33<br/>external watchdog"]
    WD -->|open-drain RESET#| NRST["MCU NRST"]
    NRST --> MCU
    PWR["USB / regulated 3.3 V"] --> MCU
    PWR --> NOR
    PWR --> FRAM
    PWR --> WD
~~~

## Firmware control flow

~~~mermaid
flowchart TD
    BOOT["Reset / startup"] --> INIT["Initialize clocks, GPIO, SPI and UART"]
    INIT --> PROBE["Probe NOR JEDEC ID and FRAM RDID"]
    PROBE --> LOAD["Load persistent journal and mapping"]
    LOAD --> VERIFY["Verify Golden reference and storage metadata"]
    VERIFY --> HEALTH{"Healthy state?"}
    HEALTH -->|Yes| SERVICE["Run one complete health cycle"]
    SERVICE --> KICK["Toggle external WDI"]
    KICK --> WAIT["Bounded delay / next cycle"]
    WAIT --> HEALTH
    HEALTH -->|No| RECOVER["Diagnose, quarantine, restore or relocate"]
    RECOVER --> CHECK{"Recovery verified?"}
    CHECK -->|Yes| SERVICE
    CHECK -->|No| NO_KICK["Do not service WDI"]
    NO_KICK --> RESET["External watchdog asserts RESET#"]
    RESET --> BOOT
~~~

The watchdog is serviced only after a successful complete health cycle. Driver polling loops do not refresh it. The worst-case healthy-cycle execution time must be measured on the physical target and shown to fit safely within the supervisor's timeout.

The persistent journal uses format v2: six 160-byte FRAM slots (960 bytes total) store the recovery map and 16 saturating 16-bit erase-intent counters. Spare selection uses the persisted counters on both host and physical backends. Before a runtime NOR erase, the engine commits the updated counter and recovery map to a 2-of-3 journal quorum. A power cut after that commit but before the erase can over-count one erase intent; this conservative bias is intentional. Journal v2 is not in-place compatible with v1, so existing media require factory re-provisioning in this prototype.

## Physical prototype wiring summary

| Signal | Nucleo | Device |
|---|---|---|
| SPI SCK / MISO / MOSI | PA5 / PA6 / PA7 | Shared NOR and FRAM bus |
| NOR CS# | PA4 | W25Q16RVCNJM |
| FRAM CS# | PB0 | MB85RS64T |
| Watchdog WDI | PB1 | TPS3828 pin 4 |
| Reset | NRST | TPS3828 pin 1, open-drain |
| UART | PA2 / PA15 via ST-LINK | USB VCP |

Use the dedicated wiring guide for bridge states, pin numbers, pull-ups, power sequencing, and first-boot steps: [NUCLEO-L432KC prototype guide](nucleo-l432kc-prototype.md).

## Boundaries and non-claims

- The NOR and FRAM are separate external devices; neither is built into the Nucleo board. They share the MCU, SPI bus, PCB and supply, so they are not independent failure domains. Logical journal replicas on one FRAM die do not provide protection against complete FRAM, bus, MCU or common-power failure.
- The TPS3828 is an independent reset/watchdog supervisor, not a storage-health detector.
- The firmware's host simulations are models, not electrical simulation or proof of silicon behavior.
- The current carrier is Rev B2-J (2-layer, 62.1 × 48.1 mm) and remains subject to independent DFM and electrical sign-off.
- Physical recovery, reset timing, power-cut tolerance, endurance, power consumption, watchdog margin and reliability remain unverified until real hardware tests are captured. The lowest-rated external component limits the system temperature range; the current TPS3828-33 and MB85RS64T combination is rated to +85°C.
