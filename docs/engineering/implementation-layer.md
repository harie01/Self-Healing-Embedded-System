# AegisMem feasibility and innovation implementation layer

**Scope:** firmware policy, host-compiled C-engine simulation and architecture/power models. This is not hardware qualification.

## 1. Fault-event ledger

The C engine maintains a bounded eight-event diagnostic ring. Each record contains a 32-bit sequence, millisecond timestamp, diagnostic fault-event type, task ID, source block, evidence bitmask, confidence classification and recovery outcome.

Evidence bits cover SECDED correction, block CRC agreement, task-reference CRC agreement, verified backup, verified replacement readback and persisted SUSPECT state. Confidence is OBSERVED or CORROBORATED; outcome is PENDING, RECOVERED or FAILED.

The API aegis_engine_fault_event_get(engine, newest_index) exposes newest-first history. Firmware forwards each new event to the UART service console with sequence, timestamp, fault type, task/block, evidence, confidence and outcome fields. The ring is volatile and is not represented as power-fail-persistent history. Target builds place the ring in a separate static allocation so sizeof(aegis_engine_t) stays within the existing 320-byte target ABI budget. Host builds keep it with the engine instance for deterministic tests.

A corrected SECDED event is recorded as CORRECTABLE_SINGLE_BIT, not as proven transient: SECDED cannot distinguish a transient upset from a persistent weak/stuck cell. The source is conservatively retired as SUSPECT. The event is marked corroborated only after independent CRC checks and backup validation succeed. A replacement is marked recovered only after replacement readback succeeds. A failed backup or exhausted spare is recorded as failed. A power cut can interrupt a pending event; after reset the volatile ring is lost, while the persistent fault map and journal remain the recovery authority.

## 2. Recovery invariant enforcement

Before a runtime NOR erase/program transaction, the engine checks:
1. fault-map magic, committed phase and system-state range;
2. legal block-state values and exclusive Golden Core reservation;
3. task IDs, priority and mode ranges;
4. active/backup block bounds and non-aliasing;
5. unique backup ownership and no live task active-block/backup-block alias;
6. every task backup remains BLOCK_HEALTHY;
7. the physical Golden Core still passes its stored integrity check.

After the erase-intent journal commit and before NOR mutation, the engine reloads the journal through the normal 2-of-3 decoder and checks that the committed sequence and canonical map CRC match the in-memory erase-intent map. A missing quorum or mismatched map aborts before the erase call.

A quarantined active block may remain SUSPECT or DEAD while relocation is pending; this permits interrupted recovery to resume. The checker does not claim independence between physical failure domains.

## 3. Executable power budget

Run: python tools/engineering/power_budget.py

Pass a JSON manifest with per-component modes, maximum current and duty cycle:
python tools/engineering/power_budget.py --manifest my_board_power.json --out power_result.json

The estimator computes duty-weighted average current/power and a conservative sum of each component's highest specified mode current. PASS is possible only when every component and mode has a valid maximum current, every duty cycle is known and sums to one per component, and both average and peak-sum power are within the configured limit. Unknown current or duty cycle produces INCOMPLETE; it cannot produce a 2-W pass.

### Datasheet points and known gaps

The current project firmware configures MSI at 4 MHz and SPI1 at 1 MHz (PCLK/4). The model records:

| Component | Operating point | Datasheet current |
|---|---|---:|
| STM32L432KC | Range 2, 4 MHz, Flash/ART, 85 °C max; peripherals disabled | 0.8 mA max |
| MB85RS64T | SCK = 1 MHz | 100 µA max |
| MB85RS64T | Standby | 12 µA max |
| W25Q16RV | Standby | 35 µA max |
| W25Q16RV | Page program / sector erase | 15 mA max |
| TPS3828-33DBVR | WDI, MR and outputs unconnected (reference condition only) | 25 µA max |
| TPS3828 WDI input | WDI high/low input-current maximum | 190 µA max |
| External WDI 1k pull-down | WDI high at 3.3 V nominal | 3.3 mA instantaneous; 1.65 mA nominal average at 50% duty |

The W25Q16RV read-current table starts at 50 MHz (12 mA max); firmware SPI reads run at 1 MHz, so the tool does not silently reuse the 50-MHz figure as an exact 1-MHz specification. The TPS3828 25-µA supply-current condition does not match the driven WDI interface; the WDI input-current maximum and the external 1-kΩ pull-down load are modeled separately. The 50/50 pull-down duty is code-derived for steady healthy cycles, not a measured worst-case duty. MCU peripheral overhead, board LEDs/pull-ups, regulator loss, board leakage and real NOR/FRAM duty cycles remain missing. Therefore the default board result is INCOMPLETE, not a 2-W pass.

Datasheets:
- ST STM32L432KC DS11451: https://www.st.com/resource/en/datasheet/stm32l432kc.pdf
- RAMXEED MB85RS64T DS3v1-E: https://ramxeed-cn.com/home/wp-content/uploads/2025/04/MB85RS64T-DS3v1-E.pdf
- Winbond W25Q16RV Revision J: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf
- TI TPS382x SLVS165O: https://www.ti.com/lit/ds/symlink/tps3828.pdf

## 4. Failure-domain model

Run: python tools/engineering/failure_domains.py

The deterministic model maps required physical domains to service capabilities. Current single-domain impacts are:

| Failed physical domain | Service capabilities lost |
|---|---:|
| MCU | 6 / 6 |
| 3.3-V rail | 6 / 6 |
| SPI bus | 4 / 6 |
| NOR die | 3 / 6 |
| FRAM die | 2 / 6 |
| Supervisor | 1 / 6 |
| UART path | 1 / 6 |

This exposes the actual common-mode limitations:
- Three logical journal replicas are all on one MB85RS64T package. They are not three independent physical fault domains.
- Active data, backup data and Golden Core share one NOR die.
- MCU, power and SPI are common cut sets.
- UART may still support service diagnostics after an SPI failure, but not after MCU or 3.3-V loss.

No FIT rates, failure probabilities, diagnostic coverage or independence factors are fabricated. This is an architecture dependency analysis, not an FMEDA or reliability prediction.

## 5. Expanded C-engine fault campaign

Run: python tools/engineering/run_fault_campaign.py --out fault_campaign.json

The host-compiled C-engine harness injects a single upset at each of the 72 payload/ECC bit positions in every one of the 32 words (2,304 independent initializations), every pair of two-bit positions in one 72-bit SECDED codeword (2,556 cases), persistent single-bit stuck-at faults at all 64 payload positions, a persistent double-bit stuck-at fault, and all 15 simulated mutation cut points spanning quarantine, journal intent, erase/program and map switch. Each case checks mapping change, source quarantine state, task image verification and telemetry availability.

This is deterministic simulation against the same C engine, not a physical upset test. It does not establish radiation tolerance, real NOR brownout behavior, FRAM power-fail behavior, board-level power compliance or field reliability.

## 6. Remaining hardware evidence

The following require the assembled board and instruments and cannot be proven by a software model:
- power-rail brownout and recovery waveforms;
- real NOR interrupted erase/program behavior and FRAM interrupted-write behavior;
- MCU reset/watchdog timing under maximum recovery load;
- current measurement in idle, read, program, erase and recovery modes;
- WDI and pull-up current measurement;
- thermal, ESD, EFT, conducted/radiated EMI and connector/cable tests;
- component lot, lifecycle and alternate-source qualification.

Do not describe the prototype as automotive, medical, aviation or industrially qualified until the relevant standards, safety case and physical verification are complete.
