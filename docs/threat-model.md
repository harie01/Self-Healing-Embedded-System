# AegisMem Threat Model

**Status:** working security/reliability model for the challenge branch. It defines what the prototype is expected to tolerate; it is not a certification claim.

## 1. Assets

- Integrity and availability of task data.
- The last independently verified recovery copy.
- Persistent active/backup/spare mapping.
- Journal generation and commit state.
- Boot/recovery supervisor and Golden Core image.
- Diagnostic evidence needed to explain a recovery decision.

## 2. Fault and adversary model

The primary model is accidental hardware failure and interrupted operation:

| Event | Included? | Required response |
|---|---:|---|
| Single-bit data/ECC upset | Yes | SECDED corrects when within code capability; verify block CRC |
| Multi-bit corruption | Yes | Detect; do not trust corrected output without end-to-end integrity check |
| Stuck-at-0 / stuck-at-1 | Yes | Detect using non-destructive read diagnostics or safe isolated test |
| NOR page-program interruption | Yes | Destination remains uncommitted until readback verifies |
| NOR sector-erase interruption | Yes | Sector treated as unusable until erased and verified again |
| FRAM journal byte interruption | Yes | Commit marker and quorum preserve one unambiguous prior/new mapping |
| One corrupted journal replica | Yes | Recover from two agreeing replicas |
| Two disagreeing/corrupted replicas | Yes | Fail closed unless a unique quorum exists |
| Controller SRAM loss | Yes | Reconstruct state from NVM; volatile references cannot be authoritative |
| Multiple correlated failures | Bounded | Explicitly define which independent copies are assumed to survive |

Out of scope until separately designed: malicious physical access, invasive fault injection, bus snooping, compromised firmware, malicious rollback, cryptographic key extraction, and denial of service by an attacker.

## 3. Trust boundaries

1. **Controller SRAM is volatile.** It may cache data but cannot be the only recovery authority.
2. **External NOR is persistent but fallible.** Reads, program and erase can fail; writes must obey device geometry.
3. **FRAM is persistent but not infallible.** Journal records require integrity checks, commit protocol and redundancy.
4. **The HAL is part of the trusted computing base.** A production HAL must report command, timeout, status-register and readback failures accurately.
5. **Reference images are only trusted if their storage is protected and independently verified.** A RAM copy populated at initialization is not a cold-boot recovery strategy.
6. **Telemetry is diagnostic, not authoritative state.** A valid telemetry packet does not prove storage consistency.

## 4. Safety invariants

- **I1 — Preserve source:** do not erase or overwrite the only verified source image.
- **I2 — Verify destination:** do not publish a new mapping until the destination's full content and metadata have been read back and verified.
- **I3 — Durable intent:** recovery must be restartable from persistent state after every operation boundary.
- **I4 — Unique boot decision:** boot selects one unique committed journal state or enters safe-degraded/fail-closed mode.
- **I5 — No destructive live probe:** diagnostic patterns must never overwrite active data unless a verified backup and durable recovery intent exist.
- **I6 — Bounds safety:** every address, sector, slot, length and index is range-checked before memory or device access.
- **I7 — Authenticity boundary:** CRC and SHA-256 detect corruption/identify content; they do not authenticate an untrusted writer. Use a keyed MAC or signature if an attacker can rewrite storage.

## 5. Diagnostic policy

A read-only diagnostic is preferred. If a destructive test is unavoidable, it must operate on a quarantined spare or a region whose contents are already preserved and whose transaction intent is durable. A probe result must be classified separately from a CRC/ECC observation; transient corruption is not automatically proof of a permanent stuck-at defect.

## 6. Residual risks

- A common-mode event can corrupt active, backup and journal replicas together.
- A power-fail model that cuts at byte boundaries does not reproduce analog brownout behavior or the silicon's internal erase/program algorithm.
- CRC32C has a finite collision probability and is not a cryptographic authenticator.
- SHA-256 content identity does not stop rollback or substitution without a trusted expected digest and protected update authority.
- Wear models need device-specific endurance distributions, temperature and retention assumptions.
- A host test cannot establish timing, power, EMC, radiation tolerance or physical recovery behavior.
