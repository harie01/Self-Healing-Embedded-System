# Known Issues, Audit Findings and Evidence Ledger

**Current review:** `challenge` branch; latest documentation update follows the C recovery, journal and reference-model changes.  
**Scope:** source inspection of the C engine, journal, simulated HAL, Python reference model, experiment harness and README. This is a static review; it is not a complete security audit.

## Confirmed findings

| ID | Severity | Area | Finding | Consequence | State |
|---|---|---|---|---|---|
| AEG-001 | Critical | C engine | Golden Core reference metadata is still regenerated in RAM and the physical storage backend is not implemented | External-NVM factory provisioning and cold-boot reconstruction now exist in the C simulation; cold-boot regression is added but not yet executed. This is not physical persistence | Implemented in host model; pending execution |
| AEG-002 | Critical | C engine | Destructive checkerboard probing has been removed from the recovery path; suspect blocks are quarantined and relocation reads a CRC32C + SECDED-validated persistent backup | Avoids destructive diagnostic writes; permanent-fault classification is intentionally deferred until a safe isolated spare-probe protocol exists | Fixed in challenge C recovery path |
| AEG-003 | High | C journal | `aegis_journal_load()` previously selected the highest valid sequence among three slots | Replaced with per-replica newest-record selection and exact 2-of-3 map agreement across six alternating FRAM slots | Implemented; journal regression tests passed in the latest observed C run |
| AEG-004 | High | C journal | The previous single-slot design overwrote each replica in place | Each replica now retains its previous valid record while the inactive slot is written; a new state is accepted only after two replicas agree | Implemented; journal interruption regression passed in the latest observed C run |
| AEG-005 | High | C HAL | Logical block write/erase operations do not model page boundaries, sector geometry, NOR 1-to-0 programming or status/busy polling | Timing and power-loss behavior cannot be treated as W25Q16JV device-accurate | Open |
| AEG-006 | High | Experiment harness | The prior FFI harness reused a process-global engine during recovery | The power-loss sweep now calls `aegis_ffi_cold_boot()` over a separate caller-owned NVM image; latest harness changes have not been executed | Implemented in host model; pending execution |
| AEG-007 | Medium | Python model | FRAM range checks were absent; mapping fields were weakly validated; journal generation progression was not enforced | Invalid offsets/metadata and malformed state could enter the reference model | Fixed in the Python reference model; all 13 reference-model tests passed in the latest observed run |
| AEG-008 | Medium | Documentation | Root README badge referenced a workflow path that did not match the actual challenge workflow; legacy simulated results were described too strongly | Misleading CI/evidence presentation | Fixed in README rewrite; inherited plot embeds removed and replaced with original authored SVG diagrams |
| AEG-009 | High | Hardware | Current hardware artifacts include a BOM and SVG illustration, but no verified KiCad source project, target firmware backend or physical HIL results | No claim of a complete physical prototype is justified | Open |
| AEG-010 | High | C journal | Commit treated media with no valid records as blank, even when every FRAM slot had been initialized and corrupted | Could overwrite evidence of a damaged journal as if it were virgin storage | Fixed in code; regression added, execution pending |
| AEG-011 | Medium | C journal | Journal CRC validation did not validate semantic ranges for task IDs, block references, modes or system state | A CRC-valid malformed record could carry invalid indexes into recovery code | Fixed in code; regression coverage and execution pending |

## Changes in this update

- Removed live-block checkerboard probing and in-place rewrite from the AegisMem recovery path.
- Added persistent-backup readback, SECDED validation and CRC32C verification before relocation.
- Added an explicit storage-integrity fault classification.
- Added C regression tests for backup-preserving relocation and fail-closed behaviour when the backup is corrupt.
- Added an external-NVM C API: factory provisioning uses a caller-owned HAL image, and `aegis_engine_cold_boot()` reconstructs the engine object without reinitializing that image.
- Cold boot validates active blocks and resumes relocation when the persisted map shows a quarantined active block. A regression test cuts power during spare erase and boots a second engine object over the retained NVM image; it has not yet been executed.
- The FFI power-loss experiment now calls `aegis_ffi_cold_boot()` rather than reloading a journal into the same engine object. The experiment harness has not yet been run after this change.
- Journal commit now distinguishes blank FRAM from initialized-but-corrupt FRAM and validates semantic map fields before accepting a record.
- The FRAM journal now uses three replicas with two alternating slots per replica and exact 2-of-3 agreement.
- Spare allocation now reserves persistent backup blocks even when their tasks are shed.
- Golden Core checking no longer performs destructive write/erase scrubbing; the reference image itself is still RAM-backed in the C simulation.
- The backup-corruption regression now derives the stuck-at polarity from the current stored bit so the injected corruption cannot silently become a no-op.


- Rewrote root README as a challenge-branch engineering/research entry point.
- Added a threat model and verification matrix.
- Replaced the Python reference model with strict NOR/FRAM bounds checks, mapping validation, generation monotonicity, and a cold-controller boot path.
- Expanded reference-model regression tests for invalid addresses, malformed metadata and generation skips.
- Kept the C-engine defects visible rather than implying they were fixed by documentation.

## Evidence handling

The old `results/` directory is preserved as a historical baseline. Its CSV/JSON/plots must be regenerated after the C engine and experiment harness are corrected. The README labels the existing figures as legacy and does not repeat their headline values as verified claims.

## Next implementation order

1. Execute the latest strict C suite, ASan/UBSan build, Python suite and FFI smoke test in a local build environment; record exact commit and logs.
2. Fix every compile, sanitizer and regression failure before proceeding.
3. Implement W25Q-compatible page/sector geometry, 1-to-0 programming, erase-before-program, status/busy behavior and operation-level cut points in the C HAL.
4. Differentially test the C and Python models using identical deterministic fault traces.
5. Add a concrete STM32 backend, linker/startup layout, protected supervisor and target build.
6. Add Renode execution, editable KiCad source and a reproducible hardware-in-the-loop procedure.
7. Regenerate benchmark data and plots only from passing revisions with raw inputs, seeds and scripts retained.
