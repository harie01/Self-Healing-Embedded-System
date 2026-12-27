# Known Issues, Audit Findings and Evidence Ledger

**Current review:** `challenge` branch; latest documentation update follows the C recovery, journal and reference-model changes.  
**Scope:** source inspection of the C engine, journal, simulated HAL, Python reference model, experiment harness and README. This is a static review; it is not a complete security audit.

## Confirmed findings

| ID | Severity | Area | Finding | Consequence | State |
|---|---|---|---|---|---|
| AEG-001 | Critical | C engine | Factory provisioning and Golden Core still use RAM reference images; the HAL itself remains embedded in the controller object, so true controller-SRAM-loss reconstruction is not yet implemented | Current relocation now reads and validates the persistent backup, but full cold-boot separation remains open | Partially mitigated |
| AEG-002 | Critical | C engine | Destructive checkerboard probing has been removed from the recovery path; suspect blocks are quarantined and relocation reads a CRC32C + SECDED-validated persistent backup | Avoids destructive diagnostic writes; permanent-fault classification is intentionally deferred until a safe isolated spare-probe protocol exists | Fixed in challenge C recovery path |
| AEG-003 | High | C journal | `aegis_journal_load()` previously selected the highest valid sequence among three slots | Replaced with per-replica newest-record selection and exact 2-of-3 map agreement across six alternating FRAM slots | Implemented; journal regression tests passed in the latest observed C run |
| AEG-004 | High | C journal | The previous single-slot design overwrote each replica in place | Each replica now retains its previous valid record while the inactive slot is written; a new state is accepted only after two replicas agree | Implemented; journal interruption regression passed in the latest observed C run |
| AEG-005 | High | C HAL | Logical block write/erase operations do not model page boundaries, sector geometry, NOR 1-to-0 programming or status/busy polling | Timing and power-loss behavior cannot be treated as W25Q16JV device-accurate | Open |
| AEG-006 | High | Experiment harness | FFI experiment runs reboot/recover functions against a process-global engine rather than serializing NVM and reconstructing controller SRAM | Results do not establish cold-power-cycle recovery | Open |
| AEG-007 | Medium | Python model | FRAM range checks were absent; mapping fields were weakly validated; journal generation progression was not enforced | Invalid offsets/metadata and malformed state could enter the reference model | Fixed in the Python reference model; all 13 reference-model tests passed in the latest observed run |
| AEG-008 | Medium | Documentation | Root README badge referenced a workflow path that did not match the actual challenge workflow; legacy simulated results were described too strongly | Misleading CI/evidence presentation | Fixed in README rewrite; inherited plot embeds removed and replaced with original authored SVG diagrams |
| AEG-009 | High | Hardware | Current hardware artifacts include a BOM and SVG illustration, but no verified KiCad source project, target firmware backend or physical HIL results | No claim of a complete physical prototype is justified | Open |

## Changes in this update

- Removed live-block checkerboard probing and in-place rewrite from the AegisMem recovery path.
- Added persistent-backup readback, SECDED validation and CRC32C verification before relocation.
- Added an explicit storage-integrity fault classification.
- Added C regression tests for backup-preserving relocation and fail-closed behaviour when the backup is corrupt.
- The C engine still embeds simulated NVM in its controller object; this is not yet a real cold-power-cycle implementation.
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

1. Redesign the C persistence boundary so controller SRAM can be destroyed while NOR/FRAM images remain.
2. Reproduce the current C suite locally, including sanitizers; the last hosted run had 16 passing C tests and one failing backup-corruption test, and the deterministic test correction has not yet been executed.
3. Redesign the C persistence boundary so controller SRAM can be destroyed while NOR/FRAM images remain.
4. Add a physical-geometry NOR HAL and operation-level power-cut scheduler.
5. Rework experiment trials to export/recreate persistent images and cold-start a new controller object.
6. Add safe diagnostics on quarantined spares; never probe live data destructively.
7. Regenerate benchmarks and publish plots only after the corrected implementation passes reproducible tests.
