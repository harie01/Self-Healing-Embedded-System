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

## 3. Executable, evidence-gated power budget

Run the historical Rev B2-J baseline carrier model (not a B2-M complete-node power measurement):

```sh
python tools/engineering/power_budget.py \
  --manifest hardware/power_budget_rev_b2j.json \
  --out power_budget_rev_b2j.json
```

The model reports (a) a known-load subtotal, (b) completeness of the datasheet peak-current model, (c) completeness of the calculated average model, and (d) physical complete-node measurement status. Unknown values remain null and force INCOMPLETE; they are never silently replaced with zero or a typical value.

### 3.1 Correct hardware boundary

The current KiCad Rev B2-J design is a carrier for a NUCLEO-L432KC. Its 3.3 V rail budget is not the complete-node input budget. For the bounded demonstrator configuration, define the complete-node boundary at NUCLEO CN1 USB VBUS/GND; this includes the NUCLEO board, ST-LINK/debug circuitry, onboard regulator/conversion losses and carrier. Confirm that the competition evaluator accepts this same input boundary. Any different external input or added load requires a new budget.

### 3.2 Complete-node input envelope (conditional pass)

A bounded operating configuration is now defined: power the NUCLEO-L432KC through USB CN1, keep SB1 OFF (the documented 300 mA profile), allow successful USB enumeration, attach only the AegisMem carrier, and leave J7 external loads disconnected.

ST UM1956 Rev 6 §7.4.1/Table 4 states that the NUCLEO-32 plus its shield consumes no more than 300 mA in this USB profile. USB-IF's USB 2.0 VBUS ECN gives a 5.5 V maximum. Therefore the complete-node input envelope is:

- 5.5 V × 0.300 A = 1.650 W
- 2.000 W limit minus 1.650 W = **0.350 W margin**
- 82.5% of the allowed power is consumed at the conservative envelope.

This is a **conditional design-envelope PASS**, not a measurement or proof of a hard on-board current clamp. The 300 mA figure is the documented steady-state USB bus-current allocation after enumeration; if the load exceeds it, the host may reject/limit power and the target may fail to power. It is not a measured transient/inrush peak. The ST current limit includes the NUCLEO target, ST-LINK and attached shield, so it bounds the whole node at CN1 and includes regulator losses. Do not add the carrier-only subtotal again. The bound does not apply to VIN, external +5 V, +3V3, a USB charger without enumeration, a changed SB1 setting, any extra J7 load, or modified NUCLEO power circuitry. ST lists external +5 V up to 500 mA and VIN up to 800 mA; those supply modes are not shown to meet 2 W.

The estimator reports design_envelope_status = PASS_CONDITIONAL and a 0.350 W margin while preserving physical_measurement_status = INCOMPLETE and pass_claim_permitted = false. This separation is deliberate: the manufacturer interface bound supports a conditional feasibility case, but measured complete-node power still requires bench data in all four modes.

### 3.3 Rev B2-J known-load subtotal

At a conservative 3.6 V carrier rail, the current evidence supports the following partial load subtotal:

| Load | Peak current used | Basis |
|---|---:|---|
| STM32L432KC core baseline | 0.800 mA | 4 MHz, Range 2, 85 °C MAX; all peripherals disabled |
| MB85RS64T | 0.800 mA | 10 MHz datasheet MAX; conservative upper envelope at the firmware's 2 MHz SCK |
| W25Q16RV program/erase | 15.000 mA | Datasheet maximum for specified operation |
| TPS3828 WDI input | 0.190 mA | WDI input-current maximum |
| R2 WDI pull-down | 3.636 mA | 3.6 V / 990 ohm |
| Two 1 kohm LED paths | 7.273 mA | Conservative resistor bound; LED Vf ignored |
| Seven 10 kohm pull-ups | 2.545 mA | Conservative simultaneous-low bound |
| **Known-load subtotal** | **30.245 mA** | **0.1089 W at 3.6 V** |

**This 0.1089 W is not total board power and is not a 2 W compliance result.** It is only the sum of currently quantifiable loads. In particular, it excludes unbounded MCU peripheral overhead, NOR read current at the firmware's 2 MHz clock, TPS3828 supply current in the actual driven-WDI condition, board leakage, NUCLEO/ST-LINK consumption, regulator loss and any external loads.

The WDI pull-down is 3.636 mA instantaneous at the maximum rail and minimum resistor tolerance. The healthy-loop 50% duty cycle is code-derived and nominal only. A stalled/faulted firmware state can hold the line at one level until the external watchdog resets the MCU, so 50% must not be used as the worst-case average.

The TPS3828 datasheet's 25 uA maximum supply-current condition explicitly has WDI, MR and outputs unconnected. It is therefore not a valid guaranteed supply-current figure for the populated board condition. The 190 uA WDI input-current bound is listed separately; it does not remove the unknown VDD supply-current term.

The STM32 0.8 mA figure is the 4 MHz, 85 °C maximum with peripherals disabled. The firmware enables SPI1, USART, SysTick and GPIO. Treating 0.8 mA as total MCU current would undercount.

### 3.4 Physical measurement gate

Use the empty, version-controlled template at `hardware/power_measurement_template.json`. Record four operating profiles at the complete-node input:
- idle after boot and all external interfaces in their defined idle state;
- nominal healthy workload with normal telemetry;
- recovery with the highest expected NOR/FRAM activity;
- worst-case simultaneous supported activity, including indicators, watchdog state and every fitted external interface.

For every profile record input voltage, average current, peak current, temperature, exact firmware/configuration, instrument model, calibration status/date, measurement date and uncertainty. Measure peak current with adequate bandwidth; a slow USB meter alone may miss short transients. Use a calibrated shunt/current probe or power analyzer and document sampling bandwidth, shunt value/tolerance and insertion burden. Repeat at the specified input-voltage and temperature extremes before treating the result as qualification evidence.

The estimator applies measurement uncertainty as an upper-bound multiplier to both average and peak power. It requires all four modes, an in-date instrument calibration and the complete-node input boundary before `complete_node_compliance_status` can become PASS. A carrier-only measurement cannot satisfy this gate.

For a release gate, run:

```sh
python tools/engineering/power_budget.py \
  --manifest hardware/power_measurement_template.json \
  --out power_measurement_report.json \
  --require-compliance
```

The template intentionally returns INCOMPLETE until genuine measurements are entered. Do not fill it with simulated, estimated or invented readings.

### 3.5 Datasheet and power-interface references

- ST UM1956 Rev 6 §7.4.1/Table 4 (USB-powered NUCLEO + shield 300 mA limit): https://www.st.com/resource/en/user_manual/dm00231744-stm32-nucleo32-boards-mb1180-stmicroelectronics.pdf
- USB-IF USB 2.0 VBUS maximum-voltage ECN (5.5 V): https://www.usb.org/sites/default/files/USB20_32_BC12_Drop_Droop_1_4_1.pdf
- ST STM32L432KC DS11451 Rev 4, Table 26: https://www.st.com/resource/en/datasheet/stm32l432kc.pdf
- RAMXEED MB85RS64T DS501-00051-3v1-E: https://www.ramxeed.com/assets/images/products/datasheet/FeRAM/s3/MB85RS64T-DS3v1-E.pdf
- Winbond W25Q16RV Revision J: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/8919/W25Q16RV.pdf
- TI TPS382x SLVS165O Rev O: https://www.ti.com/lit/ds/symlink/tps3828.pdf

## 4. Failure-domain model

Run: python tools/engineering/failure_domains.py

The deterministic model maps required physical domains to service capabilities. Current single-domain impacts are:

| Failed physical domain | Service capabilities lost |
|---|---:|
| MCU | 7 / 7 |
| 3.3-V rail | 7 / 7 |
| SPI bus | 4 / 7 |
| NOR die | 3 / 7 |
| FRAM die | 2 / 7 |
| Supervisor | 1 / 7 |
| UART path | 1 / 7 |

This exposes the actual common-mode limitations:
- Rev B2-J baseline: three logical journal replicas and persistent wear metadata shared one MB85RS64T package; they were not independent physical fault domains.
- Rev B2-M implementation: journal and wear replicas are distributed across three FRAM dies on SPI3, SPI1 and I2C1 with 2-of-3 commit and split-brain fail-closed handling. MCU and 3.3 V remain common-cause domains; SPI1 is shared with NOR.
- Active data, backup data and the repairable Golden Core cache share one NOR die. The authoritative Golden Core reference/anchor is in MCU internal flash; it survives a NOR-die fault but is not an independent recovery controller and does not survive MCU failure. The 80-byte flash anchor is not a standalone executable bootloader.
- MCU, power and SPI are common cut sets. The MCU-flash Golden Core reference is independent of the external NOR die, but not of the MCU package.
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
