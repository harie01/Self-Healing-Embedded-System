# AegisMem ? Evidence-Bound Research and Feasibility Review

**Status date:** 2026-12-29
**Authoritative detailed review:** [Feasibility and Innovation Research Review](feasibility-innovation-research-review.md)
**Current software evidence:** [M2 current-source benchmark provenance](audit/m2-current-source-benchmark-2026-12-29.md) and [journal power-cut audit](audit/journal-powercut-recovery-2026-12-29.md).

> **Correction notice:** This document supersedes the earlier draft's broad claims. Do not cite its former claims of 2?12+ cascading-fault tolerance, 0.28 W peak power, ?2,460 BOM, 0% bricking across 300 torn writes, a hardware-probed 0xAA/0x55 discriminator, independent TMR devices, or hardware-write-protected Golden Core. Those claims were not established by the current evidence.

## 1. What AegisMem actually is

AegisMem is a portable C99 firmware-level fault-containment and recovery manager for a small external non-volatile storage region. The demonstrator uses an STM32L432KC/NUCLEO-L432KC, W25Q16RV-family SPI NOR for payload blocks, MB85RS64T SPI FeRAM for journal metadata, and a TPS3828 external reset/watchdog supervisor. It is not a memory IC, internal-flash BISR, a general-purpose flash translation layer, or a certified safety subsystem.

The defensible contribution is the bounded orchestration of integrity evidence, backup validation, persistent recovery intent, verified relocation, journal reconstruction and task-level fail-closed/crash policy on a constrained MCU. A critical task with no verified source is marked crashed; an explicit SYS_FAIL_CLOSED state is used for a different class of unrecoverable service condition, where diagnostics can remain alive. ECC, CRC, journaling, redundancy, watchdogs and block remapping are established techniques; AegisMem does not claim to invent them.

## 2. Implemented mechanisms and precise boundaries

| Mechanism | Current implementation | Evidence boundary / limitation |
|---|---|---|
| Data integrity | Extended Hamming SECDED over 64-bit words plus block CRC32C | Detects/corrects covered data faults; does not authenticate data or prove address/bus integrity. |
| Recovery source | Backup is checked before destructive relocation | Backup and active payload share the same NOR die and failure domain. |
| Transactional relocation | Durable intent, spare reservation/erase, program, readback verification and mapping commit | Host/model power-cut campaigns are not physical brownout tests. |
| Journal | Three logical replicas, two alternating slots per replica; v3 record is 192 bytes, six slots use 1,152 bytes of 8-KiB FRAM | All replicas share one FeRAM die, SPI bus, MCU and supply; this is not independent physical TMR. |
| Wear policy | Persistent 32-bit erase-intent counters in the journal plus dual-slot 80-byte FRAM wear metadata; commit/verify before NOR erase; least-worn eligible spare selection; refuse at the selected 100,000-cycle policy threshold | Counters cover the prototype's mapped sectors; they are not silicon telemetry, remaining-life estimates or full-array wear levelling. FRAM journal quorum and wear records still share one die/bus. |
| Fault classification | Corrected SECDED plus independent CRC evidence can mark a block SUSPECT; uncorrectable integrity faults take a stricter quarantine path | A SUSPECT block is not proven transient and is not automatically requalified/reused. |
| Service policy | Criticality-aware task state and explicit fail-closed when no trusted recovery path exists | Software state-machine evidence only; application safety analysis is still required. |
| Watchdog gate | WDI service is allowed on `AEGIS_OK`, explicit `AEGIS_ERR_NO_SPARE` + `SYS_FAIL_CLOSED`, and `AEGIS_ERR_RECOVERY_PENDING` only when the persistent logical recovery map changes during that tick | The new map-delta gate rejects sequence/CRC-only churn and withholds WDI on unchanged pending state. It is software-state progress evidence, not proof that every critical task is healthy or that the engine's durable commit implementation is fault-free. Physical TPS3828 timing remains unvalidated; see [watchdog progress-gate audit](audit/watchdog-progress-gate-2026-12-29.md). |
| Fault history | Eight-entry fault-event ring in runtime memory | Volatile; it does not survive reset and is not a persistent forensic log. |
| Telemetry | 20-byte binary health packet with integrity check | Encoding/host verification is not proof of UART link reliability or field diagnostic usability. |
| Golden Core | Logical integrity anchor in external NOR Block 0 | Same NOR die as payload; not an independent boot ROM and not established as hardware write-protected. |

## 3. Hardware and resource feasibility

- **MCU:** STM32L432KC provides up to 256 KiB Flash and 64 KiB SRAM, Cortex-M4 up to 80 MHz, two SPI interfaces and a QSPI interface. The current firmware profile starts at 4 MHz MSI and uses 2 MHz SPI1; headline MCU capability is not a measured project performance result.
- **NOR:** W25Q16RVCNJM is a 16-Mbit (2-MiB), 2.7?3.6 V SPI NOR part. The exact datasheet revision and orderable suffix must govern page/erase timing and electrical limits. It has no built-in SECDED protection.
- **FeRAM:** MB85RS64T is 64 Kbit (8 KiB), up to 10 MHz SPI, with a stated 10^13 total read/write endurance at +85 ?C. Reads count toward endurance because the read is destructive and internally rewritten; retention at +85 ?C is specified as 10 years in the current datasheet.
- **Supervisor:** TPS3828 family is specified for -40 ?C to +85 ?C and includes watchdog/reset supervision. The selected 1.6 s watchdog figure is nominal; tolerance and board-level timing must be measured.
- **Temperature intersection:** the current FeRAM and TPS3828 limits constrain the present subsystem to at most -40 ?C to +85 ?C, even though the NOR part has a higher upper rating.
- **Timing:** current estimates use the firmware's 4 MHz / 2 MHz profile and datasheet maxima. They are analytical lower/upper bounds, not measured end-to-end recovery times or proven watchdog margin.
- **Power and cost:** there is no assembled-board current measurement or complete, dated, supplier-backed BOM cost evidence. Do not claim a 0.28 W peak, a less-than-2 W pass, or a ?2,460 BOM.
- **Manufacturing:** Rev B2-J is an unassembled carrier candidate. KiCad ERC/DRC and CAD checks do not replace independent Gerber/drill/BOM/connector/DFM review, assembly inspection or electrical bring-up. Fabrication remains on hold pending sign-off.

## 4. Innovation: what is defensible

AegisMem's novelty claim should be limited to an auditable firmware recovery policy that combines: (1) word-level ECC and block-level integrity evidence; (2) recovery-source validation before destructive operations; (3) persistent intent and reboot reconstruction; (4) verified-spare relocation; (5) wear-aware spare choice; and (6) task-criticality-aware service degradation/fail-closed behaviour. The integration and bounded policy are the contribution?not a new ECC algorithm, TMR primitive, flash translation layer or watchdog concept.

Existing vendor EEPROM-emulation software already addresses page swapping, wear levelling and recovery after asynchronous reset/power loss (for example ST AN4894 Rev 12). Commercial NAND/FTL implementations also provide mature ECC, mapping, bad-block management and wear levelling. Comparisons must therefore be specific: show which application-level policy AegisMem adds, and do not imply that commodity flash controllers lack these mechanisms.

The new 1,800/900 source-built M2 campaigns show 100% verified recovery for AegisMem and the software dual-bank baseline across the five recoverable scenarios. AegisMem is not faster in this model: p95 is roughly 140?273 ms versus 12?14.6 ms for dual bank, with 5?9 journal commits and 1?2 erases versus one commit and no erase. This is the measured complexity/latency/write-cost trade-off; it is not evidence of a success-rate advantage. The evidence and exact trial tables are in [the M2 provenance report](audit/m2-current-source-benchmark-2026-12-29.md).

## 5. Historical claims that are not accepted as current evidence

- **2?12+ cascading faults:** current M2 scenario set includes one- and two-critical-block cases; it does not establish arbitrary 12-fault tolerance.
- **0% bricking / 300 torn-write trials:** use only the latest journal power-cut audit's exact scenario count and simulator boundary. Never generalise it to physical power loss.
- **0xAA/0x55 hardware probe:** not part of the accepted current feature list; do not claim a physical diagnostic unless a real driver implementation and target test are produced.
- **TMR independence:** three replicas on one FeRAM chip are logical replicas, not independent hardware copies.
- **Golden Core:** a logical integrity anchor in the same NOR is not a physically independent immutable recovery root.
- **Wear levelling:** the current code implements wear-aware spare selection for the mapped pool, not global/static/dynamic wear levelling across the full 2-MiB array.
- **Telemetry:** a 20-byte packet is a protocol artifact, not a demonstrated deep-space/subsea link.
- **Power/cost:** no verified board-level measurement or complete dated BOM currently supports numerical claims.

## 6. Highest-value next engineering work

1. Restore the exact historical M2 DLL and original raw CSV streams if available; otherwise preserve the historical data as unresolved and use the separately versioned current-source benchmark.
2. Build physical NUCLEO + carrier prototype and test JEDEC/SFDP identity, NOR page/sector boundaries, FRAM RDID, rail transients, SPI timing and WDI/RESET behaviour.
3. Run instrumented brownout/power-cut tests at every NOR and FRAM mutation boundary, including repeated interruption during boot recovery.
4. Measure complete health-cycle worst-case time, current, watchdog margin and runtime stack watermark over voltage/temperature.
5. Complete independent DFM, BOM exact-suffix/availability, connector and assembly review before fabrication.
6. Add an independent recovery root/failure domain, persistent fault history and a broader sector pool only after their cost and failure-mode trade-offs are quantified.

## 7. Primary references

- [ST AN4894 Rev 12 ? EEPROM emulation on STM32 MCUs](https://www.st.com/resource/en/application_note/dm00311483.pdf)
- [STM32L432KC product page and datasheet](https://www.st.com/en/microcontrollers-microprocessors/stm32l432kc.html)
- [RAMXEED MB85RS64T datasheet](https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v2-E.pdf)
- [RAMXEED MB85RS64T product family](https://www.ramxeed.com/products/feram/s3.html)
- [TI TPS3828 product page and datasheet](https://www.ti.com/product/TPS3828)
- [Winbond W25Q16RV datasheet](https://cdn.ozdisan.com/public/product/assets/W25Q16RV.pdf)
- [Renesas NOR flash endurance and retention application note](https://www.renesas.com/en/document/apn/nor-flash-data-retention-and-endurance)


## Watchdog policy audit — software progress gate implemented; physical gate open

The firmware now snapshots the persistent logical recovery map around each `aegis_engine_tick()`. A pending result may service WDI only when the map's meaningful state changes: system state, block state/failure count/erase intent, or task mapping/mode/version. Journal sequence, CRC and padding changes alone do not count. An unchanged pending cycle withholds WDI. Explicit `SYS_FAIL_CLOSED` remains a terminal diagnostic mode; this does not assert that the failed critical application task is healthy.

The policy is now accurately described as **progress-gated recovery-aware watchdog servicing** at the software-state level. Host policy tests and both target-integration profiles cover positive progress, no-progress, metadata-only churn, fail-closed and crashed cases. The complete audit and hardware test procedure are in [watchdog progress-gate audit](audit/watchdog-progress-gate-2026-12-29.md). The assembled TPS3828 timeout tolerance, worst-case tick duration, WDI edge and RESET pulse still require physical measurement.
