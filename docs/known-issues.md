# Known Issues, Audit Findings and Evidence Ledger

**Baseline inspected:** `challenge` branch at commit `53117f6c88eeff86fbc5cf8b15b91370c66f28a8950e97c87ee421bdf586fdd1` before this documentation/model update.  
**Scope:** source inspection of the C engine, journal, simulated HAL, Python reference model, experiment harness and README. This is a static review; it is not a complete security audit.

## Confirmed findings

| ID | Severity | Area | Finding | Consequence | State |
|---|---|---|---|---|---|
| AEG-001 | Critical | C engine | Factory provisioning and Golden Core still use RAM reference images; the HAL itself remains embedded in the controller object, so true controller-SRAM-loss reconstruction is not yet implemented | Current relocation now reads and validates the persistent backup, but full cold-boot separation remains open | Partially mitigated |
| AEG-002 | Critical | C engine | Destructive checkerboard probing has been removed from the recovery path; suspect blocks are quarantined and relocation reads a CRC32C + SECDED-validated persistent backup | Avoids destructive diagnostic writes; permanent-fault classification is intentionally deferred until a safe isolated spare-probe protocol exists | Fixed in challenge C recovery path |
| AEG-003 | High | C journal | `aegis_journal_load()` selects the highest valid sequence among three slots; it does not require two-of-three agreement | A single valid but stale/corrupted-by-writer replica can become authority; current implementation is not true majority TMR | Open |
| AEG-004 | High | C journal | A commit writes each entire replica in sequence without alternating slots or a commit marker | Torn writes are detectable by CRC in the current simulator, but old/new state atomicity and quorum behavior are not proven for all fault schedules | Open |
| AEG-005 | High | C HAL | Logical block write/erase operations do not model page boundaries, sector geometry, NOR 1-to-0 programming or status/busy polling | Timing and power-loss behavior cannot be treated as W25Q16JV device-accurate | Open |
| AEG-006 | High | Experiment harness | FFI experiment runs reboot/recover functions against a process-global engine rather than serializing NVM and reconstructing controller SRAM | Results do not establish cold-power-cycle recovery | Open |
| AEG-007 | Medium | Python model | FRAM range checks were absent; mapping fields were weakly validated; journal generation progression was not enforced | Invalid offsets/metadata and malformed state could enter the reference model | Fixed in this update; CI execution pending |
| AEG-008 | Medium | Documentation | Root README badge referenced a workflow path that did not match the actual challenge workflow; legacy simulated results were described too strongly | Misleading CI/evidence presentation | Fixed in README rewrite; legacy plots explicitly marked historical |
| AEG-009 | High | Hardware | Current hardware artifacts include a BOM and SVG illustration, but no verified KiCad source project, target firmware backend or physical HIL results | No claim of a complete physical prototype is justified | Open |

## Changes in this update\n\n- Removed live-block checkerboard probing and in-place rewrite from the AegisMem recovery path.\n- Added persistent-backup readback, SECDED validation and CRC32C verification before relocation.\n- Added an explicit storage-integrity fault classification.\n- Added C regression tests for backup-preserving relocation and fail-closed behaviour when the backup is corrupt.\n- The C engine still embeds simulated NVM in its controller object; this is not yet a real cold-power-cycle implementation.\n

- Rewrote root README as a challenge-branch engineering/research entry point.
- Added a threat model and verification matrix.
- Replaced the Python reference model with strict NOR/FRAM bounds checks, mapping validation, generation monotonicity, and a cold-controller boot path.
- Expanded reference-model regression tests for invalid addresses, malformed metadata and generation skips.
- Kept the C-engine defects visible rather than implying they were fixed by documentation.

## Evidence handling

The old `results/` directory is preserved as a historical baseline. Its CSV/JSON/plots must be regenerated after the C engine and experiment harness are corrected. The README labels the existing figures as legacy and does not repeat their headline values as verified claims.

## Next implementation order

1. Redesign the C persistence boundary so controller SRAM can be destroyed while NOR/FRAM images remain.
2. Replace the C journal with an alternating-slot, commit-last, exact-quorum protocol and wrap-safe generation ordering.
3. Implement a safe diagnostic strategy on quarantined spares; do not probe live data. (Live destructive probing has been removed.)
4. Add a physical-geometry NOR HAL and operation-level power-cut scheduler.
5. Rework experiment trials to export/recreate persistent images and cold-start a new controller object.
6. Run clean C/Python tests, sanitizers, static analysis and regenerated experiments.
7. Only then update benchmark claims and publish result plots.
