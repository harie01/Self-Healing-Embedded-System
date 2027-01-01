#!/usr/bin/env python3
"""Exhaustively check an independent ECRG reference model over 2,048 inputs.

This is not a proof of the compiled C implementation. The C implementation is
independently exercised by test_ecrg_exhaustive_predicate_space in test_c_core.c.
"""
from __future__ import annotations

import itertools
import json
import sys
from pathlib import Path

PREDICATES = (
    "transport_healthy",
    "journal_quorum",
    "stable_fault",
    "backup_repair_requested",
    "secded_uncorrectable",
    "task_crc_mismatch",
    "persistent_suspect",
    "persisted_quarantine",
    "backup_verified",
    "active_payload_verified",
)

# Backup integrity fault is checked independently in the C struct (11th flag),
# so we exhaustively cover all 2^11 = 2,048 combinations.
ALL_PREDICATES = PREDICATES + ("backup_integrity_fault",)


def ecrg_evaluate(ev: dict[str, bool]) -> str:
    if not ev["transport_healthy"] or not ev["journal_quorum"] or not ev["stable_fault"]:
        return "DEFER"
    if ev["backup_repair_requested"]:
        if ev["backup_integrity_fault"] and ev["active_payload_verified"]:
            return "AUTHORIZE_BACKUP_REPAIR"
        return "REJECT"
    has_classifier = (
        ev["secded_uncorrectable"]
        or ev["task_crc_mismatch"]
        or ev["persistent_suspect"]
        or ev["persisted_quarantine"]
        or (ev["backup_integrity_fault"] and ev["active_payload_verified"])
    )
    if not has_classifier:
        return "REJECT"
    # Recovery source safety: must have either verified backup or verified active payload.
    if ev["backup_verified"] or ev["active_payload_verified"]:
        return "AUTHORIZE_RELOCATION"
    return "REJECT"


def main() -> int:
    counts = {
        "DEFER": 0,
        "REJECT": 0,
        "AUTHORIZE_BACKUP_REPAIR": 0,
        "AUTHORIZE_RELOCATION": 0,
    }
    violations: list[str] = []
    permanent_defer_states = 0

    for bits in itertools.product((False, True), repeat=len(ALL_PREDICATES)):
        ev = dict(zip(ALL_PREDICATES, bits))
        decision = ecrg_evaluate(ev)
        counts[decision] += 1

        # Invariant 1: No destructive authorization without transport + quorum + stable fault.
        if decision in ("AUTHORIZE_RELOCATION", "AUTHORIZE_BACKUP_REPAIR"):
            if not (ev["transport_healthy"] and ev["journal_quorum"] and ev["stable_fault"]):
                violations.append(f"Unsafe auth without quorum/transport/stability: {ev}")

        # Invariant 2: Backup repair must never source from an unverified active payload.
        if decision == "AUTHORIZE_BACKUP_REPAIR":
            if not (ev["backup_integrity_fault"] and ev["active_payload_verified"]):
                violations.append(f"Unsafe backup repair source: {ev}")

        # Invariant 3: Relocation must always have at least one verified recovery payload.
        if decision == "AUTHORIZE_RELOCATION":
            if not (ev["backup_verified"] or ev["active_payload_verified"]):
                violations.append(f"Unsafe relocation with no verified source: {ev}")

        # Liveness diagnostic: healthy transport + lost quorum stays in DEFER (non-terminating
        # unless bounded escalation/safe-mode policy intervenes at the caller level).
        if decision == "DEFER" and ev["transport_healthy"] and not ev["journal_quorum"]:
            permanent_defer_states += 1

    total = sum(counts.values())
    report = {
        "states_checked": total,
        "model_kind": "independent_python_reference_model",
        "compiled_c_implementation_checked_by": "tests/test_c_core.c:test_ecrg_exhaustive_predicate_space",
        "predicates": list(ALL_PREDICATES),
        "decision_counts": counts,
        "safety_violations": violations,
        "permanent_no_quorum_defer_states": permanent_defer_states,
        "invariants_passed": len(violations) == 0,
    }

    out_path = Path("results/validation/ecrg-reference-model-check.json")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    print(f"ECRG reference-model check: {total} states checked (compiled C checked by C99 suite)")
    print(f"  Decisions: {counts}")
    print(f"  Safety violations: {len(violations)}")
    print(f"  Permanent no-quorum DEFER states flagged: {permanent_defer_states}")
    print(f"  Report written to: {out_path}")
    return 0 if not violations else 1


if __name__ == "__main__":
    sys.exit(main())
