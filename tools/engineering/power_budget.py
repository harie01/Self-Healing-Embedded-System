#!/usr/bin/env python3
"""Evidence-gated AegisMem power budget. Unknowns never become a PASS."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
from typing import Any


def default_manifest() -> dict[str, Any]:
    """Return the Rev B2-J carrier model; this is not a measured result."""
    return {
        "schema_version": 2,
        "profile": "AegisMem NUCLEO-L432KC carrier Rev B2-J",
        "system_boundary": "carrier_3v3_rail",
        "requirement_boundary": "complete_node_input",
        "supply_voltage_v_max": 3.6,
        "limit_w": 2.0,
        "required_measurement_modes": [
            "idle", "nominal", "recovery", "worst_case"
        ],
        "input_power_envelope": {
            "profile": "NUCLEO-L432KC CN1 USB bus-powered, SB1 OFF, target and carrier enabled",
            "max_input_voltage_v": 5.5,
            "max_input_current_mA": 300.0,
            "source": "ST UM1956 Rev 6 sections 7.4.1/Table 4; USB-IF USB 2.0 VBUS maximum-voltage ECN",
            "conditions": "USB host successfully enumerates the NUCLEO-L432KC; SB1 remains OFF (300 mA profile); NUCLEO-L432KC plus attached AegisMem shield only; no other external loads; input measured at CN1 VBUS/GND. This bound is not applicable to VIN, external +5V, +3V3, USB charger without enumeration, or a modified board.",
            "evidence_class": "manufacturer_interface_limit_not_measurement"
        },
        "assumptions": [
            "The carrier is powered from the NUCLEO-L432KC 3V3 rail. This model excludes the NUCLEO board, ST-LINK, its regulator losses and the upstream USB/input source.",
            "The official 2 W requirement is treated as a complete-node limit. A carrier-only 3V3 estimate cannot establish complete-node compliance.",
            "STM32L432KC firmware starts at MSI 4 MHz. ST DS11451 Rev 4 Table 26 gives 0.8 mA MAX at 85 C, Range 2, Flash/ART, with all peripherals disabled. This is a baseline only; enabled peripheral and switching overhead is unknown.",
            "MB85RS64T is budgeted at 0.8 mA MAX at 10 MHz from RAMXEED DS501-00051-3v1-E; this is a conservative upper envelope at the firmware's 2 MHz SPI clock. Standby is 12 uA MAX.",
            "W25Q16RV page-program/sector-erase current is budgeted at 15 mA MAX. The exact 2 MHz read-current maximum used by this firmware is not established from the cited table, so it remains unknown.",
            "TPS3828 I_DD = 25 uA MAX is specified with WDI, MR and outputs unconnected; it is not applied as the board operating current. The WDI pin current maximum is separately bounded at 190 uA.",
            "R2 is 1 kohm, 1 percent WDI pull-down. Worst instantaneous resistor current uses VDD_MAX=3.6 V and R_MIN=990 ohm: 3.636 mA. The 50 percent healthy-loop duty is code-derived only; a fault can leave WDI high until reset.",
            "R9/R10 are two 1 kohm, 1 percent LED resistors. 3.636 mA each is a conservative upper bound ignoring LED forward voltage; both are included simultaneously.",
            "R1 plus R3-R8 are seven 10 kohm, 1 percent pull-ups. The conservative simultaneous-low upper bound is 7 x 3.6 V / 9.9 kohm = 2.545 mA.",
            "No external load is assumed on J7. Add any attached sensor, transceiver or cable-interface load before claiming system compliance.",
            "Known-load subtotal is not total board power and is not a compliance pass. Unknown loads remain explicit."
        ],
        "components": [
            {
                "name": "STM32L432KC core baseline",
                "peak_current_mA": 0.8,
                "average_current_mA": None,
                "source": "ST DS11451 Rev 4 Table 26; Range 2; 4 MHz; 85 C MAX; Flash/ART; all peripherals disabled",
                "notes": "The current firmware enables SPI1, USART, SysTick and GPIO. Their incremental current is not isolated by this point."
            },
            {
                "name": "STM32L432KC enabled peripherals and switching overhead",
                "peak_current_mA": None,
                "average_current_mA": None,
                "source": "No directly matching guaranteed board-configuration maximum established",
                "notes": "Must be measured on the complete operating firmware or bounded from a matching datasheet configuration."
            },
            {
                "name": "MB85RS64T FeRAM",
                "peak_current_mA": 0.8,
                "average_current_mA": None,
                "source": "RAMXEED DS501-00051-3v1-E; 0.8 mA MAX at 10 MHz",
                "notes": "Used as a conservative upper envelope at the firmware 2 MHz SPI clock; standby is 12 uA MAX and transaction duty is not measured."
            },
            {
                "name": "W25Q16RV NOR program/erase",
                "peak_current_mA": 15.0,
                "average_current_mA": None,
                "source": "Winbond W25Q16RV Rev J DC characteristics; page program/sector erase MAX",
                "notes": "This is the specified program/erase mode, not the firmware 1 MHz read mode."
            },
            {
                "name": "W25Q16RV NOR read at firmware 2 MHz",
                "peak_current_mA": None,
                "average_current_mA": None,
                "source": "No matching guaranteed maximum at 2 MHz established",
                "notes": "Do not substitute the 50 MHz read-current figure as a 2 MHz specification."
            },
            {
                "name": "TPS3828 supply current under driven-WDI board condition",
                "peak_current_mA": None,
                "average_current_mA": None,
                "source": "TI SLVS165O Rev O I_DD condition requires WDI, MR and outputs unconnected",
                "notes": "The 25 uA MAX reference condition does not match this circuit; measure or obtain a matching guaranteed bound."
            },
            {
                "name": "TPS3828 WDI input current",
                "peak_current_mA": 0.19,
                "average_current_mA": None,
                "source": "TI SLVS165O Rev O; WDI high/low input-current maximum 190 uA",
                "notes": "Datasheet condition is conservative relative to the board 3.3 V rail."
            },
            {
                "name": "R2 WDI 1 kohm pull-down",
                "peak_current_mA": 3.636364,
                "average_current_mA": None,
                "source": "Circuit calculation: 3.6 V / (1 kohm x 0.99)",
                "notes": "Instantaneous upper bound when PB1 is high. Healthy-loop 50 percent duty is not a worst-case or measured average."
            },
            {
                "name": "R9/R10 status LED paths",
                "peak_current_mA": 7.272728,
                "average_current_mA": None,
                "source": "Circuit bound: 2 x 3.6 V / (1 kohm x 0.99)",
                "notes": "Conservative bound ignores LED forward voltage and assumes both indicators can be on together."
            },
            {
                "name": "R1 and R3-R8 pull-up network",
                "peak_current_mA": 2.545455,
                "average_current_mA": None,
                "source": "Circuit bound: 7 x 3.6 V / (10 kohm x 0.99)",
                "notes": "Conservative simultaneous-low bound; actual net states reduce this load."
            },
            {
                "name": "Carrier leakage and unmodelled passive loads",
                "peak_current_mA": None,
                "average_current_mA": None,
                "source": "No measured board leakage or complete passive-current inventory",
                "notes": "Includes leakage, protection paths and any fitted options not represented above."
            }
        ],
        "measurements": []
    }


def _valid_nonnegative(value: Any) -> bool:
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value) and value >= 0


def estimate(manifest: dict[str, Any]) -> dict[str, Any]:
    """Calculate known load subtotals and evidence-gated complete-node status."""
    missing: list[str] = []
    voltage = manifest.get("supply_voltage_v_max")
    limit = manifest.get("limit_w")
    if not _valid_nonnegative(voltage) or voltage == 0:
        missing.append("supply_voltage_v_max")
    if not _valid_nonnegative(limit) or limit == 0:
        missing.append("limit_w")

    components = manifest.get("components")
    if not isinstance(components, list) or not components:
        missing.append("components[]")
        components = []

    known_peak = 0.0
    known_average = 0.0
    peak_complete = True
    average_complete = True
    component_rows = []

    for component in components:
        name = str(component.get("name", "unnamed"))
        peak = component.get("peak_current_mA")
        average = component.get("average_current_mA")
        if _valid_nonnegative(peak):
            known_peak += float(peak)
        else:
            peak_complete = False
            missing.append(f"{name}: peak_current_mA")
        if _valid_nonnegative(average):
            known_average += float(average)
        else:
            average_complete = False
            missing.append(f"{name}: average_current_mA")
        component_rows.append({
            "name": name,
            "peak_current_mA": peak if _valid_nonnegative(peak) else None,
            "average_current_mA": average if _valid_nonnegative(average) else None,
            "source": component.get("source", "not supplied"),
            "notes": component.get("notes", "")
        })

    valid_voltage = _valid_nonnegative(voltage) and voltage > 0
    known_peak_w = voltage * known_peak / 1000.0 if valid_voltage else None
    known_average_w = voltage * known_average / 1000.0 if valid_voltage else None
    model_inputs_valid = valid_voltage and _valid_nonnegative(limit) and limit > 0

    envelope = manifest.get("input_power_envelope", {})
    envelope_voltage = envelope.get("max_input_voltage_v") if isinstance(envelope, dict) else None
    envelope_current = envelope.get("max_input_current_mA") if isinstance(envelope, dict) else None
    envelope_metadata_valid = (
        isinstance(envelope, dict)
        and all(str(envelope.get(field, "")).strip()
                for field in ("profile", "source", "conditions", "evidence_class"))
    )
    envelope_valid = (
        envelope_metadata_valid
        and _valid_nonnegative(envelope_voltage) and envelope_voltage > 0
        and _valid_nonnegative(envelope_current) and envelope_current > 0
        and _valid_nonnegative(limit) and limit > 0
    )
    envelope_power_w = (
        float(envelope_voltage) * float(envelope_current) / 1000.0
        if envelope_valid else None
    )
    envelope_margin_w = (
        float(limit) - envelope_power_w if envelope_valid else None
    )
    design_envelope_status = (
        "NOT_ESTABLISHED" if not envelope_valid else
        ("PASS_CONDITIONAL" if envelope_power_w <= float(limit) else "FAIL")
    )
    peak_model_status = "INCOMPLETE" if not peak_complete or not model_inputs_valid else (
        "PASS" if known_peak_w <= limit else "FAIL"
    )
    average_model_status = "INCOMPLETE" if not average_complete or not model_inputs_valid else (
        "PASS" if known_average_w <= limit else "FAIL"
    )

    required_modes = manifest.get("required_measurement_modes", [])
    measurements = manifest.get("measurements", [])
    if not isinstance(required_modes, list) or not required_modes:
        required_modes = ["idle", "nominal", "recovery", "worst_case"]
        missing.append("required_measurement_modes")
    if not isinstance(measurements, list):
        measurements = []
        missing.append("measurements[]")

    boundary = manifest.get("requirement_boundary")
    measured_modes = set()
    measured_rows = []
    measurement_errors = []
    for index, record in enumerate(measurements):
        if not isinstance(record, dict):
            measurement_errors.append(f"measurement_{index}: record must be an object")
            continue
        mode = str(record.get("mode", f"measurement_{index}"))
        measured_modes.add(mode)
        required_fields = (
            "input_voltage_v", "average_current_mA", "peak_current_mA",
            "uncertainty_percent", "instrument", "calibration_status",
            "temperature_c", "configuration", "date_utc", "boundary"
        )
        absent = [field for field in required_fields if field not in record]
        if absent:
            measurement_errors.append(f"{mode}: missing {', '.join(absent)}")
            continue
        numeric_fields = ("input_voltage_v", "average_current_mA",
                          "peak_current_mA", "uncertainty_percent")
        if not all(_valid_nonnegative(record[field]) for field in numeric_fields):
            measurement_errors.append(f"{mode}: invalid numeric measurement")
            continue
        if record["input_voltage_v"] == 0 or record["peak_current_mA"] < record["average_current_mA"]:
            measurement_errors.append(f"{mode}: invalid voltage or peak/average relationship")
            continue
        if record["uncertainty_percent"] > 100:
            measurement_errors.append(f"{mode}: uncertainty_percent exceeds 100")
            continue
        if record["calibration_status"] != "in-date":
            measurement_errors.append(f"{mode}: instrument calibration is not in-date")
            continue
        if not _valid_nonnegative(record["temperature_c"]):
            measurement_errors.append(f"{mode}: temperature_c must be a finite numeric value")
            continue
        if not str(record["date_utc"]).strip():
            measurement_errors.append(f"{mode}: date_utc is blank")
            continue
        if not str(record["instrument"]).strip() or not str(record["configuration"]).strip():
            measurement_errors.append(f"{mode}: instrument/configuration is blank")
            continue
        if record["boundary"] != boundary:
            measurement_errors.append(f"{mode}: measurement boundary does not match requirement_boundary")
            continue
        factor = 1.0 + float(record["uncertainty_percent"]) / 100.0
        avg_w = float(record["input_voltage_v"]) * float(record["average_current_mA"]) * factor / 1000.0
        peak_w = float(record["input_voltage_v"]) * float(record["peak_current_mA"]) * factor / 1000.0
        measured_rows.append({
            "mode": mode,
            "average_power_upper_w": round(avg_w, 9),
            "peak_power_upper_w": round(peak_w, 9),
            "temperature_c": record["temperature_c"],
            "configuration": record["configuration"],
            "instrument": record["instrument"],
            "date_utc": record["date_utc"]
        })

    missing_modes = sorted(set(required_modes) - measured_modes)
    if missing_modes:
        measurement_errors.append("missing required measurement modes: " + ", ".join(missing_modes))
    if boundary != "complete_node_input" or manifest.get("system_boundary") != "complete_node_input":
        measurement_errors.append(
            "both system_boundary and requirement_boundary must be complete_node_input; carrier-only measurements exclude the NUCLEO host, ST-LINK and upstream conversion"
        )
    measurement_status = "INCOMPLETE" if measurement_errors else (
        "PASS" if all(
            row["average_power_upper_w"] <= limit and row["peak_power_upper_w"] <= limit
            for row in measured_rows
        ) else "FAIL"
    )

    if peak_model_status == "FAIL" or average_model_status == "FAIL" or measurement_status == "FAIL":
        compliance_status = "FAIL"
    elif measurement_status != "PASS":
        compliance_status = "INCOMPLETE"
    else:
        compliance_status = "PASS"

    return {
        "schema_version": 2,
        "profile": manifest.get("profile", "unnamed"),
        "system_boundary": manifest.get("system_boundary"),
        "requirement_boundary": boundary,
        "limit_w": limit,
        "supply_voltage_v_max": voltage,
        "input_power_envelope": {
            "profile": envelope.get("profile") if isinstance(envelope, dict) else None,
            "max_input_voltage_v": envelope_voltage if envelope_valid else None,
            "max_input_current_mA": envelope_current if envelope_valid else None,
            "maximum_input_power_w": round(envelope_power_w, 6) if envelope_valid else None,
            "compliance_margin_w": round(envelope_margin_w, 6) if envelope_valid else None,
            "source": envelope.get("source") if isinstance(envelope, dict) else None,
            "conditions": envelope.get("conditions") if isinstance(envelope, dict) else None,
            "evidence_class": envelope.get("evidence_class") if isinstance(envelope, dict) else None,
            "design_envelope_status": design_envelope_status
        },
        "design_envelope_status": design_envelope_status,
        "known_load_peak_subtotal_current_mA": round(known_peak, 6),
        "known_load_peak_subtotal_power_w": round(known_peak_w, 9) if known_peak_w is not None else None,
        "known_load_average_subtotal_current_mA": round(known_average, 6),
        "known_load_average_subtotal_power_w": round(known_average_w, 9) if known_average_w is not None else None,
        "datasheet_peak_model_status": peak_model_status,
        "calculated_average_model_status": average_model_status,
        "physical_measurement_status": measurement_status,
        "complete_node_compliance_status": compliance_status,
        "physical_measurements": measured_rows,
        "missing_model_inputs": sorted(set(missing)),
        "measurement_errors": sorted(set(measurement_errors)),
        "components": component_rows,
        "pass_claim_permitted": compliance_status == "PASS",
        "interpretation": (
            "Known-load subtotal is a partial sum, not total board power. "
            "Only complete-node measurements at the official input boundary can establish the 2 W requirement."
        )
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, help="JSON power model/measurement manifest")
    parser.add_argument("--out", type=Path, help="write machine-readable JSON report")
    parser.add_argument("--require-compliance", action="store_true",
                        help="return non-zero unless complete-node compliance is PASS")
    args = parser.parse_args()

    manifest = json.loads(args.manifest.read_text(encoding="utf-8")) if args.manifest else default_manifest()
    report = estimate(manifest)
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    if args.require_compliance and not report["pass_claim_permitted"]:
        return 2
    return 0 if report["complete_node_compliance_status"] != "FAIL" else 2


if __name__ == "__main__":
    raise SystemExit(main())
