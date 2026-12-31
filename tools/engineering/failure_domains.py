#!/usr/bin/env python3
"""Deterministic B2-M common-cause analysis; no invented FIT probabilities."""
import argparse
import json
from itertools import combinations
from pathlib import Path

ARCHITECTURE = {
    "physical_domains": {
        "MCU": "One STM32L432KC contains the engine, policy, map, diagnostics and MCU-flash Golden Core reference; no independent recovery controller exists.",
        "POWER_3V3": "One shared 3.3 V rail feeds the MCU, NOR, all three FRAM devices and supervisor; no per-FRAM power isolation is fitted.",
        "SPI1": "SPI1 carries the NOR payload device and FRAM R1 on separate chip selects; a bus fault removes both.",
        "SPI3": "SPI3 carries only FRAM R0.",
        "I2C1": "I2C1 carries only FRAM R2.",
        "NOR_DIE": "One W25Q16RV die contains active images, backups, spares and the repairable Golden Core cache; it does not contain the authoritative MCU-flash reference.",
        "FRAM_R0_SPI3": "Physical MB85RS64T R0 on SPI3; two alternating journal slots and replicated wear metadata.",
        "FRAM_R1_SPI1": "Physical MB85RS64T R1 on SPI1; two alternating journal slots and replicated wear metadata.",
        "FRAM_R2_I2C1": "Physical MB85RC64TA R2 on I2C1; two alternating journal slots and replicated wear metadata.",
        "SUPERVISOR": "One TPS3828-33DBVR provides external reset/watchdog supervision.",
        "UART_PATH": "One MCU UART/pin path provides serial service diagnostics."
    },
    "services": {
        "application_read_and_execute": ["MCU", "POWER_3V3", "SPI1", "NOR_DIE"],
        "task_backup_recovery": ["MCU", "POWER_3V3", "SPI1", "NOR_DIE"],
        "journal_quorum_and_mapping_commit": ["MCU", "POWER_3V3"],
        "golden_reference_integrity": ["MCU", "POWER_3V3"],
        "golden_cache_maintenance": ["MCU", "POWER_3V3", "SPI1", "NOR_DIE"],
        "watchdog_supervision": ["MCU", "POWER_3V3", "SUPERVISOR"],
        "uart_service_diagnostics": ["MCU", "POWER_3V3", "UART_PATH"]
    },
    "logical_replica_placement": {
        "journal_replica_0": "FRAM_R0_SPI3",
        "journal_replica_1": "FRAM_R1_SPI1",
        "journal_replica_2": "FRAM_R2_I2C1",
        "task_active_and_backup": "NOR_DIE",
        "golden_core_reference": "MCU_INTERNAL_FLASH",
        "golden_core_cache": "NOR_DIE"
    },
    "limitations": [
        "The three journal replicas now occupy three separate FRAM dies and separate SPI3, SPI1 and I2C1 interfaces; a single FRAM die or isolated bus failure leaves a two-device quorum.",
        "All FRAM devices still share the MCU and 3.3 V rail. A rail collapse or MCU failure remains a total system cut set; there is no per-device power isolation.",
        "SPI1 failure removes both NOR and R1. R0 and R2 retain journal quorum, but payload access is lost and ECRG must defer relocation.",
        "Active and backup images remain on one NOR die; NOR package loss prevents payload recovery.",
        "The authoritative Golden Core reference is in MCU internal flash; the NOR block-0 image is a repairable cache, not an independent bootloader or recovery controller.",
        "No FIT rates, diagnostic coverage or independence probabilities are supplied; probability is omitted."
    ]
}

B2M_THREE_DOMAIN = {
    "status": "B2-M three-device topology implemented in firmware and CAD; physical qualification pending",
    "quorum_required": 2,
    "replicas": [
        {"replica": 0, "device": "FRAM_R0_SPI3", "bus": "SPI3", "nor_shared": False},
        {"replica": 1, "device": "FRAM_R1_SPI1", "bus": "SPI1", "nor_shared": True},
        {"replica": 2, "device": "FRAM_R2_I2C1", "bus": "I2C1", "nor_shared": False}
    ],
    "common_cut_sets": ["MCU", "POWER_3V3"],
    "commit_protocol": "Write and read-back verify a new generation on each available device; acknowledge only after two complete device replicas commit.",
    "split_brain_policy": "A matching two-of-three map/generation is authoritative. A divergent minority is repaired before the next new commit. No two-device majority is JOURNAL_CORRUPT and fails closed."
}


def analyze_candidate():
    replicas = B2M_THREE_DOMAIN["replicas"]
    cases = []
    failures = [
        ("FRAM_R0_SPI3", "device"), ("FRAM_R1_SPI1", "device"), ("FRAM_R2_I2C1", "device"),
        ("SPI3", "bus"), ("SPI1", "bus"), ("I2C1", "bus"),
        ("NOR_DIE", "nor"), ("POWER_3V3", "common"), ("MCU", "common")
    ]
    for failed, failure_type in failures:
        if failure_type == "device":
            remaining = [r for r in replicas if r["device"] != failed]
        elif failure_type == "bus":
            remaining = [r for r in replicas if r["bus"] != failed]
        elif failure_type == "nor":
            remaining = list(replicas)
        else:
            remaining = []
        quorum = len(remaining) >= B2M_THREE_DOMAIN["quorum_required"]
        nor_available = failed not in ("SPI1", "NOR_DIE", "POWER_3V3", "MCU")
        engine_available = failed not in ("MCU", "POWER_3V3")
        cases.append({
            "failed_domain": failed,
            "failure_type": failure_type,
            "remaining_replicas": [r["replica"] for r in remaining],
            "journal_quorum": quorum,
            "nor_available": nor_available,
            "recovery_transaction_possible": bool(quorum and nor_available and engine_available)
        })

    double_fram_failures = []
    for failed_pair in combinations(replicas, 2):
        remaining = [r for r in replicas if r not in failed_pair]
        double_fram_failures.append({
            "failed_domains": [r["device"] for r in failed_pair],
            "remaining_replicas": [r["replica"] for r in remaining],
            "journal_quorum": len(remaining) >= B2M_THREE_DOMAIN["quorum_required"],
            "commit_allowed": len(remaining) >= B2M_THREE_DOMAIN["quorum_required"]
        })

    return {
        "status": B2M_THREE_DOMAIN["status"],
        "quorum_required": B2M_THREE_DOMAIN["quorum_required"],
        "replica_placement": replicas,
        "common_cut_sets": B2M_THREE_DOMAIN["common_cut_sets"],
        "commit_protocol": B2M_THREE_DOMAIN["commit_protocol"],
        "split_brain_policy": B2M_THREE_DOMAIN["split_brain_policy"],
        "single_failure_cases": cases,
        "double_fram_failure_cases": double_fram_failures,
        "limitations": [
            "A single FRAM die or its isolated bus can fail while two other journal replicas retain quorum.",
            "SPI1 failure removes NOR and R1; R0 and R2 retain metadata quorum, but payload recovery is impossible until NOR access is restored.",
            "The shared 3.3 V rail and MCU remain common-mode cut sets; the mezzanine has no per-device power switches.",
            "The topology is host/CAD validated only; physical power, bus, fit and brownout tests remain outstanding."
        ]
    }


def analyze(model=ARCHITECTURE):
    services = model["services"]
    impacts = []
    for domain, desc in model["physical_domains"].items():
        lost = sorted(service for service, requirements in services.items() if domain in requirements)
        impacts.append({
            "failed_domain": domain,
            "description": desc,
            "lost_services": lost,
            "lost_service_count": len(lost),
            "remaining_service_count": len(services) - len(lost)
        })
    impacts.sort(key=lambda item: (-item["lost_service_count"], item["failed_domain"]))
    return {
        "evidence_class": "architecture dependency model; not FMEDA or field reliability data",
        "service_count": len(services),
        "physical_domain_count": len(model["physical_domains"]),
        "single_domain_impacts": impacts,
        "logical_replica_placement": model["logical_replica_placement"],
        "candidate_three_domain_journal": analyze_candidate(),
        "limitations": model["limitations"]
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    report = analyze()
    serialized = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(serialized, encoding="utf-8")
    print(serialized, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
