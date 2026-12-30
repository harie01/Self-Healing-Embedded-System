# AegisMem Rev B2-L engineering candidate

**Status: experimental, incomplete, and NOT a fabrication release.** B2-L is an exploratory PCB revision derived from the B2-K carrier. It is preserved separately from B2-J and B2-K. Do not order or assemble this revision.

## Intended engineering changes

The current candidate attempts to add bulk decoupling (C4), a local ESD-array bypass (C5), a TPD3E001 three-channel ESD device (U4), 47-ohm series elements on the expansion signals (R12-R14), optional unpopulated 4.7-kohm pull-ups (R15-R16), a 47-kohm MISO bias candidate (R17), and five SPI test points (TP5-TP9). The extension header routes PB6, PB7 and auxiliary chip-select signals through the protection/series network.

These are design-intent descriptions, not evidence that the implementation is electrically correct. The schematic, footprint assignments, pin mapping, routing, BOM and physical behaviour still require review.

## Current reproducible CAD evidence

KiCad CLI 10.0.6, run on the current B2-L PCB and schematic on 2026-12-30:

| Check | Result |
|---|---:|
| Schematic ERC | 0 errors, 0 warnings |
| PCB DRC | **71 violations** |
| Unconnected pads | **3** |
| Footprint errors | **17** |
| Physical fit / signal integrity / electrical validation | Not performed |

The complete current DRC report is `verification/drc.rpt`. Historical iteration reports (`drc-pass*.rpt`, `erc-pass*.rpt`) are retained as development history; they are not substitutes for the current report. In particular, the earlier pass-10 report is not the final state.

## BOM state

The BOM reference coverage has been expanded to include all 46 current PCB footprint references. Several passive component manufacturer part numbers remain explicitly `TBD`; R15/R16 are designated DNP. BOM reference coverage is not a sourcing approval. The current checker record is `verification/bom-validation.txt`.

## Verification limitations

- The B2-K pin-map result was inherited during the initial B2-L copy and is not valid B2-L evidence. The B2-L pin-map checker requires the KiCad `pcbnew` Python module, which was unavailable in the active system Python during this audit; `verification/pin-map.txt` records this as NOT RUN.
- The current DRC report includes footprint-symbol mismatch and net-connectivity findings. Resolve these before claiming schematic/PCB parity.
- No 1:1 connector overlay, actual NUCLEO-L432KC mating fit, assembly, DMM/scope measurement, power-cycle, watchdog, SPI signal-integrity, brownout or physical fault-injection test has been completed.
- Do not use the B2-L BOM for purchasing until every TBD MPN, footprint, polarity, voltage/current rating and assembly option has been reviewed.

## Release gate

B2-L remains an engineering sandbox. It must not be treated as a successor release to B2-K until the schematic/PCB connectivity and footprint discrepancies are corrected, current ERC/DRC and BOM checks pass, and the required physical and DFM gates are signed off.
