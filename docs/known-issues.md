# Known Issues, Audit Findings and Evidence Ledger

**Current review:** `challenge` branch; latest documentation update follows the C recovery, journal and reference-model changes.  
**Scope:** source inspection of the C engine, journal, simulated HAL, Python reference model, experiment harness and README. This is a static review; it is not a complete security audit.

## Confirmed findings

| ID | Severity | Area | Finding | Consequence | State |
|---|---|---|---|---|---|
| AEG-001 | Critical | C engine | Golden Core reference metadata is still regenerated in RAM and the physical storage backend is not implemented | External-NVM factory provisioning and cold-boot reconstruction now exist in the C simulation; this is not physical persistence | Implemented in host model; C regression passed locally |
| AEG-002 | Critical | C engine | Destructive checkerboard probing has been removed from the recovery path; suspect blocks are quarantined and relocation reads a CRC32C + SECDED-validated persistent backup | Avoids destructive diagnostic writes; permanent-fault classification is intentionally deferred until a safe isolated spare-probe protocol exists | Fixed in challenge C recovery path |
| AEG-003 | High | C journal | `aegis_journal_load()` previously selected the highest valid sequence among three slots | Replaced with per-replica newest-record selection and exact 2-of-3 map agreement across six alternating FRAM slots | Implemented; journal regression tests passed in the latest observed C run |
| AEG-004 | High | C journal | The previous single-slot design overwrote each replica in place | Each replica now retains its previous valid record while the inactive slot is written; a new state is accepted only after two replicas agree | Implemented; journal interruption regression passed in the latest observed C run |
| AEG-005 | High | C HAL | Logical block write/erase operations do not model page boundaries, sector geometry, NOR 1-to-0 programming or status/busy polling | Timing and power-loss behavior cannot be treated as W25Q16JV device-accurate | Open |
| AEG-006 | High | Experiment harness | The prior FFI harness reused a process-global engine during recovery | The power-loss sweep now calls `aegis_ffi_cold_boot()` over a separate caller-owned NVM image | Implemented in host model; harness passed locally |
| AEG-007 | Medium | Python model | FRAM range checks were absent; mapping fields were weakly validated; journal generation progression was not enforced | Invalid offsets/metadata and malformed state could enter the reference model | Fixed in the Python reference model; all 13 reference-model tests passed in the latest observed run |
| AEG-008 | Medium | Documentation | Root README badge referenced a workflow path that did not match the actual challenge workflow; legacy simulated results were described too strongly | Misleading CI/evidence presentation | Fixed in README rewrite; inherited plot embeds removed and replaced with original authored SVG diagrams |
| AEG-009 | High | Hardware | Rev B2-I KiCad source, target firmware and virtual SPI HIL exist, but the carrier has not been fabricated or electrically qualified | Physical connector fit, rail behaviour, SPI timing, watchdog/brownout response and measured power remain unverified | Physical validation open |
| AEG-010 | High | C journal | Commit treated media with no valid records as blank, even when every FRAM slot had been initialized and corrupted | Could overwrite evidence of a damaged journal as if it were virgin storage | Fixed in code; regression passed locally |
| AEG-011 | Medium | C journal | Journal CRC validation did not validate semantic ranges for task IDs, block references, modes or system state | A CRC-valid malformed record could carry invalid indexes into recovery code | Fixed in code; regression coverage passed locally |
| AEG-012 | High | C engine | Unrecoverable non-critical task loss escalated the whole system to `SYS_CRASHED`, and several journal/relocation errors were not propagated consistently | Optional-task failure could unnecessarily stop healthy critical telemetry/control; metrics could report recovery that was not committed | Fixed in challenge branch; priority-aware regression, 21-test C suite and ASan/UBSan suite passed |
| AEG-013 | High | Experiment FFI | M2 comparative harness used platform-sized `ctypes.c_ulong` for C `uint32_t` metrics | LP64 hosts misread metric offsets and corrupt campaign output | Fixed with fixed-width ctypes fields and a 104-byte ABI guard; CI smoke test added |
| AEG-014 | High | FRAM journal | Blank-media detection treated a failed fallback `journal_read()` as if the slot were blank | An unreadable initialized journal could be mistaken for virgin media | Fixed: propagate read errors and fail closed |
| AEG-015 | Medium | C engine metrics | SECDED single-bit corrections in a verified persistent backup were not counted | Recovery telemetry understated ECC correction activity | Fixed: count a correction only after the backup CRC validates |
| AEG-016 | High | CI / validation | Challenge CI omitted the full test runner, virtual SPI HIL and M2 ABI smoke test | Cross-platform and integration regressions could pass CI unnoticed | Fixed in workflow; pending first green run |
| AEG-017 | Medium | Carrier DFM | BOM review identifies no bulk rail capacitor, a 1 kΩ WDI pull-down and mixed 0402/0603 decoupling footprints; exposed headers have no listed ESD parts | Potential transient margin, unnecessary static current, assembly friction and connector ESD exposure | Open; validate against TPS3828 datasheet, schematic, layout and load profile before revising PCB |
| AEG-018 | High | Manufacturing | Current Rev B2-I source/evidence set does not include a verified fabrication release package (Gerbers, drill files, CPL and released schematic PDF) | Board cannot be sent to fabrication from the repository alone with controlled revision provenance | Open; generate from the final KiCad revision and archive ERC/DRC plus fabrication outputs |

## Changes in this update

- Removed live-block checkerboard probing and in-place rewrite from the AegisMem recovery path.
- Added persistent-backup readback, SECDED validation and CRC32C verification before relocation.
- Added an explicit storage-integrity fault classification.
- Added C regression tests for backup-preserving relocation and fail-closed behaviour when the backup is corrupt.
- Added an external-NVM C API: factory provisioning uses a caller-owned HAL image, and `aegis_engine_cold_boot()` reconstructs the engine object without reinitializing that image.
- Cold boot validates active blocks and resumes relocation when the persisted map shows a quarantined active block. A regression test cuts power during spare erase and boots a second engine object over the retained NVM image; it passed locally.
- The FFI power-loss experiment now calls `aegis_ffi_cold_boot()` rather than reloading a journal into the same engine object. The experiment harness completed locally and regenerated raw artifacts.
- Journal commit now distinguishes blank FRAM from initialized-but-corrupt FRAM and validates semantic map fields before accepting a record.
- The FRAM journal now uses three replicas with two alternating slots per replica and exact 2-of-3 agreement.
- The M2 FFI metrics structure now uses fixed-width C-compatible ctypes types with an explicit size guard.
- Blank-media detection propagates FRAM read failures rather than treating unreadable slots as blank.
- Verified single-bit corrections recovered from persistent backups are included in the ECC correction metric.
- Challenge CI now runs the full Python suite, cross-platform integration runner, virtual SPI HIL, M2 ABI smoke campaign and reproducible experiment checks.
- Spare allocation now reserves persistent backup blocks even when their tasks are shed.
- Golden Core checking no longer performs destructive write/erase scrubbing; the reference image itself is still RAM-backed in the C simulation.
- The backup-corruption regression now derives the stuck-at polarity from the current stored bit so the injected corruption cannot silently become a no-op.
- Non-critical active/backup loss now persists `TASK_SHED`/`SYS_DEGRADED` instead of bricking healthy critical tasks; critical-task loss remains fail-closed.
- Journal commit and relocation errors are propagated, commit counters increment only after successful commits, and recovery counters exclude failed or shed tasks.


- Rewrote root README as a challenge-branch engineering/research entry point.
- Added a threat model and verification matrix.
- Replaced the Python reference model with strict NOR/FRAM bounds checks, mapping validation, generation monotonicity, and a cold-controller boot path.
- Expanded reference-model regression tests for invalid addresses, malformed metadata and generation skips.
- Kept the C-engine defects visible rather than implying they were fixed by documentation.

## Evidence handling

The current `results/` CSV/JSON/plots and logs were regenerated after the priority-aware C engine changes. They remain simulated host-engine evidence, not physical validation; every headline value in the README and acceptance report is labeled with that boundary.

## Next implementation order

1. Keep the strict C suite, ASan/UBSan, Python suite and FFI experiment logs tied to each change.
2. Implement W25Q-compatible page/sector geometry, 1-to-0 programming, erase-before-program, status/busy behavior and operation-level cut points in the C HAL.
4. Differentially test the C and Python models using identical deterministic fault traces.
5. Add a concrete STM32 backend, linker/startup layout, protected supervisor and target build.
6. Add Renode execution, editable KiCad source and a reproducible hardware-in-the-loop procedure.
7. Regenerate benchmark data and plots only from passing revisions with raw inputs, seeds and scripts retained.
