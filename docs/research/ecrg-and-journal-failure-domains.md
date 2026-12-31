# Evidence-Convergent Recovery Gate and Journal Failure Domains

## Status

The firmware implementation of the Evidence-Convergent Recovery Gate (ECRG) is present on `challenge`. Host C99 tests exercise its decision table and the existing end-to-end recovery/power-cut tests exercise the integrated path. This is software/simulation evidence, not physical validation.

## ECRG policy

ECRG is a fail-closed authorization point before AegisMem quarantines an active NOR block or begins relocation. It consumes six explicit evidence predicates:

1. **Temporal stability** ? the active block's raw codewords and block CRC agree across the initial read and two complete confirmation reads. A changing sample defers recovery.
2. **Fault classification** ? uncorrectable SECDED and task-payload CRC mismatch are separate fault classifiers. Either can support a hard integrity-fault decision after temporal stability is established. Correctable single-bit events do not retire a block individually; they must reach the persisted suspect threshold.
3. **Recovery-source integrity** ? the backup must pass ECC and task CRC validation. A failed backup cannot authorize overwrite/remap.
4. **Transport health** ? timeout and bus errors abort evidence collection. A transport failure is not evidence of a bad NOR block.
5. **Metadata authority** ? a read-only journal preflight must establish a matching 2-of-3 logical replica quorum. The later journal commit independently rechecks quorum and readback before any NOR erase/program step.
6. **Convergent decision** ? only all required predicates authorize destructive recovery. Incomplete evidence returns `DEFER`; contradictory or insufficient fault/recovery-source evidence returns `REJECT`.

The gate is exposed as `aegis_ecrg_evaluate()` so its policy can be unit-tested independently. `aegis_journal_validate_quorum_storage()` is read-only and performs no healing or writes. The commit path remains the final durability barrier; a failed quorum commit prevents subsequent destructive NOR operations.

### Decision semantics

| Condition | Decision | Allowed action |
|---|---|---|
| Read instability, transport error, or no journal quorum | `DEFER` | Preserve mapping; retry on a later health cycle |
| No hard integrity fault and no persistent-suspect threshold | `REJECT` | Do not quarantine or relocate |
| Backup invalid | `REJECT` | Preserve source; enter existing fail-closed/degradation handling |
| Stable fault + verified backup + healthy transport + journal quorum | `AUTHORIZE` | Persist quarantine intent, then perform bounded relocation |

A successful ECRG decision does not itself modify storage. The subsequent journal commit is still mandatory and must succeed before destructive NOR work.

## Journal redundancy: actual versus logical

The current journal has three logical replicas, each with two alternating slots, but all six slots are stored on the same MB85RS64TP FRAM device and share its SPI path, MCU, supply and reset environment. The 2-of-3 quorum tolerates selected slot/record failures; it does **not** tolerate a FRAM-die failure, common SPI fault, common supply fault, or MCU failure. The software must not describe this as independent physical redundancy.

### Required hardware evolution for independent redundancy

A true independent journal design needs at least one additional persistent device in a separately characterized failure domain. The preferred next revision is a two-device journal arrangement:

- FRAM-A: primary metadata journal.
- FRAM-B: independently powered/isolated secondary metadata journal, with a separately routed chip-select and explicit device identity.
- Each device maintains its own alternating slots, generation counter, CRC and commit marker.
- The protocol must define synchronous two-domain commit, recovery from one-domain write failure, split-brain generation handling, and safe behavior when only one domain is reachable.
- Power and reset isolation must be reviewed; merely adding a second chip on the same rail and SPI bus reduces die-level risk but does not remove shared-bus, MCU or supply common causes.
- If the second device cannot be read or committed, critical metadata updates must stop before NOR destructive operations. Do not silently downgrade the system's declared fault-tolerance level.

This hardware change requires PCB/BOM/pinout review, signal-integrity checks, power-domain analysis, firmware driver support, and fault-injection tests. It is **not implemented or physically validated** by the current firmware patch.

## Novelty and research positioning

ECC, CRC, temporal rereads, replicated journals and bad-block remapping are established techniques. ECRG's defensible contribution is the explicit, testable conjunction of temporal evidence, fault classification, verified recovery-source integrity, transport-health gating and metadata-quorum authority at the destructive-action boundary, with defer/reject/authorize semantics. Novelty must be claimed narrowly and compared experimentally against ablations; this implementation alone does not establish priority over prior art.

## Validation limits

Host tests can validate decision logic, modeled transport faults, journal quorum behavior and power-cut sequencing. They cannot prove independent physical failure domains, FRAM retention, SPI signal integrity, real brownout behavior, watchdog timing, or MCU failure recovery. Those remain hardware acceptance gates.
