# Evidence-Convergent Recovery Gate and Journal Failure Domains

## Status

The firmware implementation of the Evidence-Convergent Recovery Gate (ECRG) is present on `challenge`. Host C99 tests exercise its decision table and the existing end-to-end recovery/power-cut tests exercise the integrated path. This is software/simulation evidence, not physical validation.

## ECRG policy

ECRG is a fail-closed authorization point before AegisMem quarantines an active NOR block, relocates a task, or refreshes a damaged backup. It consumes explicit evidence predicates and distinguishes two actions:

1. **Temporal stability** ? the active/backup block's raw codewords and stored block CRC agree across the initial read and two complete confirmation reads. Correctable SECDED events now receive the same temporal corroboration as uncorrectable/CRC-failing reads. A changing sample defers recovery. These repeated reads are temporal evidence, not independent physical failure domains.
2. **Fault classification** ? uncorrectable SECDED and task-payload CRC mismatch are separate classifiers. Correctable single-bit events do not retire a block individually; they must reach the persisted suspect threshold. A corrupt backup can authorize a *backup refresh* only when the active payload independently passes ECC and task CRC.
3. **Recovery-source integrity** ? relocation requires a verified backup or a verified corrected active payload. Backup refresh must source only from a verified active payload; it never copies data from the suspect backup itself.
4. **Transport health** ? timeout and bus errors abort evidence collection. A transport failure is not evidence of a bad NOR block.
5. **Metadata authority** ? a read-only journal preflight must establish a matching 2-of-3 logical replica quorum. The later journal commit independently rechecks quorum and readback before any NOR erase/program step.
6. **Convergent decision** ? incomplete evidence returns `DEFER`; contradictory or insufficient fault/recovery-source evidence returns `REJECT`. `AUTHORIZE_BACKUP_REPAIR` permits only backup refresh. `AUTHORIZE_RELOCATION` permits quarantine/remap after a supported active-block fault classification.

The gate is exposed as `aegis_ecrg_evaluate()` so its policy can be unit-tested independently. It is now used in health-cycle relocation, cold-boot resume/relocation, and background backup repair. Corrected active/backup reads are temporally corroborated before their payloads can be treated as stable sources. The gate decision and ten predicate bits are recorded in the bounded RAM fault ledger, so an in-session diagnostic can distinguish a deferred transaction from a rejected evidence set and inspect the authorization basis. This event history is volatile and is not claimed to survive reset or power loss. `aegis_journal_validate_quorum_storage()` is read-only and performs no healing or writes. The commit path remains the final durability barrier; a failed quorum commit prevents subsequent destructive NOR operations. Dedicated integration tests prove that an active-block fault cannot trigger quarantine or NOR erase when only one logical journal replica remains, and that a one-shot corrected read sample cannot increase persistent-fault history.

### Decision semantics

| Condition | Decision | Allowed action |
|---|---|---|
| Read instability, transport error, or no journal quorum | `DEFER` | Preserve mapping; retry on a later health cycle |
| No hard integrity fault and no persistent-suspect threshold | `REJECT` | Fail closed/degrade the affected task; do not quarantine or relocate based on unsupported evidence |
| Backup invalid and no independently verified active source | `REJECT` | Preserve the active block; fail closed/degrade without fabricating recovery data |
| Stable active fault + verified backup/active recovery source + healthy transport + journal quorum | `AUTHORIZE_RELOCATION` | Persist quarantine intent, then perform bounded relocation |
| Stable backup fault + verified active payload + healthy transport + journal quorum | `AUTHORIZE_BACKUP_REPAIR` | Refresh only the backup from the active payload |

A successful ECRG decision does not itself modify storage. The subsequent journal commit is still mandatory and must succeed before destructive NOR work.

## Journal redundancy: actual versus logical

At the Rev B2-J baseline, the journal had three logical replicas, each with two alternating slots, but all six slots were stored on the same MB85RS64TP FRAM device and share its SPI path, MCU, supply and reset environment. The 2-of-3 quorum tolerates selected slot/record failures; it does **not** tolerate a FRAM-die failure, common SPI fault, common supply fault, or MCU failure. The software must not describe this as independent physical redundancy.

A separate failure-domain audit also corrected a previous modelling error: the authoritative Golden Core reference/anchor is resident in MCU internal flash; NOR block 0 is a repairable cache. A NOR-die failure destroys active/backup application data and the cache, but it does not erase the MCU-flash reference. This is not an independent recovery controller: the MCU and its internal flash remain a single common failure domain, and the 80-byte anchor is not a complete executable recovery bootloader.

### Required hardware evolution for independent redundancy

A symmetric 2-of-3 journal requires three physical FRAM devices, one logical replica per device, each with its own alternating slots, generation counter, CRC and commit marker. A 2-of-3 commit can tolerate one device failure and continue with the remaining two. The devices must be distributed across independent communication paths if bus-fault tolerance is required; simply adding three chip-selects to SPI1 only addresses individual FRAM-die failure.

A practical staged hardware plan is:

- **Stage A (implemented in B2-M) ? die-fault tolerance:** three FRAM devices on SPI3, SPI1 and I2C1 with cross-device 2-of-3 journal and wear quorum. This tolerates one FRAM package failure but still shares MCU and 3.3 V; SPI1 remains shared with NOR.
- **Stage B ? bus-fault tolerance:** distribute the three FRAMs across three independently routed controller paths (for example, SPI1, SPI2 and I2C where the exact STM32L432KC package/pin mux and NUCLEO connector map permit). The final allocation must be checked against the released board pin map before firmware is bound to pins.
- **Stage C ? supply-fault tolerance:** separate protected/held-up supply domains for journal devices, with brownout detection and a measured hold-up energy budget. Separate LDOs on the same upstream rail do not protect against loss of that upstream rail.
- **Stage D ? MCU-fault tolerance:** explicitly outside the current single-MCU design. Independent recovery after MCU failure requires a second controller or autonomous hardware state machine; the current firmware cannot claim this capability.

The firmware commit protocol must not publish a new generation until at least two distinct physical domains have written and read back the same record. Boot must select only a generation supported by a valid quorum, detect split-brain generations, and remain read-only/fail-closed when quorum is unavailable. A single surviving FRAM can preserve evidence for diagnosis but cannot authorize a new destructive mapping transaction. The historical Rev B2-J board had one FRAM footprint and one SPI path; no second or third physical FRAM is implemented by this firmware patch.

This hardware change requires PCB/BOM/pinout review, signal-integrity checks, power-domain analysis, firmware driver support, and fault-injection tests. It is **not implemented or physically validated** by the current firmware patch.

## Novelty and research positioning

ECC, CRC, temporal rereads, replicated journals and bad-block remapping are established techniques. ECRG's defensible contribution is the explicit, testable conjunction of temporal evidence, fault classification, verified recovery-source integrity, transport-health gating and metadata-quorum authority at the destructive-action boundary, with defer/reject/authorize semantics. Novelty must be claimed narrowly and compared experimentally against ablations; this implementation alone does not establish priority over prior art.

## Validation limits

Host tests can validate decision logic, modeled transport faults, journal quorum behavior and power-cut sequencing. They cannot prove independent physical failure domains, FRAM retention, SPI signal integrity, real brownout behavior, watchdog timing, or MCU failure recovery. Those remain hardware acceptance gates.
