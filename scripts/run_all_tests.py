#!/usr/bin/env python3
"""
S-01: Cross-platform automated test runner for AegisMem (Windows / Linux / macOS).

Runs:
  1. Pin-map consistency checker (H-03) incl. firmware board_pins.h cross-check
  2. Strict C99 core unit & integration tests (c_core/)
  3. Physical memory geometry & power-cut tests (E-02 / S-03)
  4. STM32L432 default-profile firmware driver host tests (F-01..F-07)
  5. NUCLEO-L432KC board-profile and VCP pin-map host tests
  6. Python unit tests (challenge_model + teaching simulator)
  7. HIL runner mock self-test (S-06 / S-07)
  8. Model-driven virtual SPI board HIL (actual firmware drivers against stateful device models)
  9. Rev B2-J release manifest integrity (SHA-256 and file-set check)
 10. Optional KiCad ERC/DRC check (--with-kicad)

Never modifies source files; writes temporary executables to a build temp directory.
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Dict, List, Optional

REPO_ROOT = Path(__file__).resolve().parents[1]
CFLAGS = ["-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-pedantic", "-Wshadow", "-Wconversion"]
CORE_SRCS = [
    "c_core/src/aegismem_ecc.c",
    "c_core/src/aegismem_sim_hal.c",
    "c_core/src/aegismem_journal.c",
    "c_core/src/aegismem_engine.c",
]
FW_DRIVER_SRCS = [
    "firmware/src/w25q16rv.c",
    "firmware/src/mb85rs64v.c",
    "firmware/src/watchdog.c",
    "firmware/src/health_policy.c",
    "firmware/src/uart_diag.c",
    "firmware/src/env_monitor.c",
    "firmware/src/aegismem_phys_hal.c",
    "firmware/src/system_stm32l432.c",
    "firmware/src/golden_core_image.c",
    "c_core/src/aegismem_ecc.c",
    "c_core/src/aegismem_journal.c",
    "c_core/src/aegismem_engine.c",
]


def run_step(name: str, cmd: List[str], cwd: Path = REPO_ROOT) -> Dict[str, object]:
    t0 = time.monotonic()
    try:
        proc = subprocess.run(
            cmd,
            cwd=str(cwd),
            capture_output=True,
            text=True,
            timeout=120,
        )
        dt = time.monotonic() - t0
        ok = proc.returncode == 0
        print(f"[{'PASS' if ok else 'FAIL'}] {name} ({dt:.2f}s)")
        if not ok:
            print("  stdout:", proc.stdout[-1000:])
            print("  stderr:", proc.stderr[-1000:])
        return {
            "name": name,
            "status": "PASS" if ok else "FAIL",
            "returncode": proc.returncode,
            "duration_s": round(dt, 3),
            "stdout_tail": proc.stdout[-600:],
            "stderr_tail": proc.stderr[-600:],
        }
    except Exception as exc:  # pragma: no cover
        dt = time.monotonic() - t0
        print(f"[FAIL] {name} ({dt:.2f}s) -- {exc}")
        return {
            "name": name,
            "status": "FAIL",
            "returncode": -1,
            "duration_s": round(dt, 3),
            "error": str(exc),
        }


def find_kicad_cli() -> Optional[Path]:
    env_bin = os.environ.get("KICAD_BIN")
    if env_bin:
        p = Path(env_bin) / ("kicad-cli.exe" if os.name == "nt" else "kicad-cli")
        if p.is_file():
            return p
    which = shutil.which("kicad-cli")
    if which:
        return Path(which)
    win_default = Path(r"C:\Program Files\KiCad\10.0\bin\kicad-cli.exe")
    return win_default if win_default.is_file() else None


def main() -> int:
    parser = argparse.ArgumentParser(description="Run all AegisMem automated checks.")
    parser.add_argument("--with-kicad", action="store_true", help="Also run KiCad ERC and DRC on the current Rev B2-J carrier")
    parser.add_argument("--json-out", type=Path, default=None, help="Optional path to write JSON summary")
    args = parser.parse_args()

    gcc = shutil.which("gcc")
    if not gcc:
        print("ERROR: gcc not found on PATH.", file=sys.stderr)
        return 1

    ext = ".exe" if os.name == "nt" else ""
    results: List[Dict[str, object]] = []

    with tempfile.TemporaryDirectory(prefix="aegismem_test_") as tmp:
        tmp_path = Path(tmp)

        # 1. Pin-map checker (H-03). The legacy Rev A checker can return
        # exit code 0 after checking only firmware package-pin constants when
        # the KiCad XML netlist is absent. Do not report that partial result as
        # a full CSV-to-netlist pin-map PASS.
        r_pin = run_step(
            "H-03 Pin-map consistency (CSV vs XML vs board_pins.h)",
            [sys.executable, "hardware/tools/check_pin_map.py"],
        )
        if "RESULT: PARTIAL PASS" in str(r_pin.get("stdout_tail", "")):
            r_pin["status"] = "SKIP"
            r_pin["reason"] = (
                "Firmware package-pin constants were checked, but the KiCad "
                "net-to-pad comparison was unavailable because the legacy "
                "Rev A XML netlist is not committed. This is not a full H-03 pass."
            )
            print(
                "[SKIP] H-03 full net-to-pad validation unavailable; "
                "partial firmware-pin evidence retained in JSON."
            )
        results.append(r_pin)

        # 2. C99 core unit & integration tests
        c_core_bin = tmp_path / f"test_c_core{ext}"
        r_build = run_step(
            "Build C99 core test suite",
            [gcc, *CFLAGS, "-Ic_core/include", "-o", str(c_core_bin), *CORE_SRCS, "tests/test_c_core.c"],
        )
        results.append(r_build)
        if r_build["status"] == "PASS":
            results.append(run_step("Run C99 core test suite", [str(c_core_bin)]))

        # 3. E-02 / S-03 Physical memory geometry & power-cut tests
        phys_bin = tmp_path / f"test_phys_layout{ext}"
        r_phys = run_step(
            "Build E-02 physical layout test suite",
            [
                gcc,
                *CFLAGS,
                "-Ic_core/include",
                "-o",
                str(phys_bin),
                "c_core/src/aegismem_ecc.c",
                "c_core/src/aegismem_phys_layout.c",
                "tests/test_phys_layout.c",
            ],
        )
        results.append(r_phys)
        if r_phys["status"] == "PASS":
            results.append(run_step("Run E-02 physical layout tests", [str(phys_bin)]))

        # 4. STM32L432 firmware driver host tests (F-01..F-07)
        fw_bin = tmp_path / f"test_firmware_drivers{ext}"
        r_fw = run_step(
            "Build STM32L432 target-integration host tests (AEGIS_TARGET_NO_SIM)",
            [
                gcc,
                *CFLAGS,
                "-DAEGIS_TARGET_NO_SIM",
                "-Ifirmware/include",
                "-Ic_core/include",
                "-o",
                str(fw_bin),
                *FW_DRIVER_SRCS,
                "firmware/tests/test_firmware_drivers.c",
            ],
        )
        results.append(r_fw)
        if r_fw["status"] == "PASS":
            results.append(run_step("Run STM32L432 default-profile firmware driver host tests", [str(fw_bin)]))

        # 5. NUCLEO-L432KC board-profile and VCP routing tests
        fw_nucleo_bin = tmp_path / f"test_firmware_drivers_nucleo{ext}"
        r_fw_nucleo = run_step(
            "Build NUCLEO-L432KC firmware profile host tests",
            [
                gcc,
                *CFLAGS,
                "-DAEGIS_TARGET_NO_SIM",
                "-DAEGIS_BOARD_NUCLEO_L432KC",
                "-Ifirmware/include",
                "-Ic_core/include",
                "-o",
                str(fw_nucleo_bin),
                *FW_DRIVER_SRCS,
                "firmware/tests/test_firmware_drivers.c",
            ],
        )
        results.append(r_fw_nucleo)
        if r_fw_nucleo["status"] == "PASS":
            results.append(run_step("Run NUCLEO-L432KC profile host tests", [str(fw_nucleo_bin)]))

        # 6. Python unit tests
        results.append(
            run_step(
                "Python unit tests (challenge_model + simulator)",
                [sys.executable, "-m", "unittest", "discover", "-s", "tests", "-v"],
            )
        )

        # 7. HIL runner mock self-test
        results.append(
            run_step(
                "HIL runner mock self-test (S-06/S-07)",
                [sys.executable, "tools/hil/hil_runner.py", "--mock"],
            )
        )

        # 8. Model-driven virtual board: actual NOR/FRAM drivers + physical HAL over stateful SPI models
        results.append(
            run_step(
                "Model-driven virtual SPI board HIL (NOR/FRAM/physical HAL/fault injection)",
                [sys.executable, "tools/hil/run_virtual_board_hil.py"],
            )
        )

        # 9. Rev B2-J manufacturing-release integrity (file set, byte sizes and SHA-256)
        results.append(
            run_step(
                "Rev B2-J release manifest integrity",
                [sys.executable, "hardware/kicad/aegismem-nucleo-carrier-rev-b2j/verify_release_manifest.py"],
            )
        )

        # 10. Optional KiCad ERC/DRC
        if args.with_kicad:
            cli = find_kicad_cli()
            if cli:
                hw_dir = REPO_ROOT / "hardware" / "kicad" / "aegismem-nucleo-carrier-rev-b2j"
                erc_out = tmp_path / "erc-rev-b2j.rpt"
                drc_out = tmp_path / "drc-rev-b2j.rpt"
                results.append(
                    run_step(
                        "KiCad ERC (Rev B2-J)",
                        [str(cli), "sch", "erc", "--output", str(erc_out), "--severity-all", "--exit-code-violations", str(hw_dir / "aegismem-nucleo-carrier.kicad_sch")],
                    )
                )
                results.append(
                    run_step(
                        "KiCad DRC + schematic parity (Rev B2-J)",
                        [
                            str(cli),
                            "pcb",
                            "drc",
                            "--output",
                            str(drc_out),
                            "--severity-all",
                            "--units",
                            "mm",
                            "--all-track-errors",
                            "--schematic-parity",
                            "--exit-code-violations",
                            str(hw_dir / "aegismem-nucleo-carrier.kicad_pcb"),
                        ],
                    )
                )
                # Use KiCad's bundled Python on Windows so pcbnew matches the installed KiCad ABI.
                kicad_python = cli.parent / ("python.exe" if os.name == "nt" else "python3")
                if not kicad_python.is_file():
                    kicad_python = Path(sys.executable)
                probe = subprocess.run(
                    [str(kicad_python), "-c", "import pcbnew"],
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                if probe.returncode == 0:
                    results.append(
                        run_step(
                            "Rev B2-J NUCLEO connector pin-map verification",
                            [str(kicad_python), "hardware/kicad/aegismem-nucleo-carrier-rev-b2j/verify_carrier_pin_map.py"],
                        )
                    )
                else:
                    results.append({
                        "name": "Rev B2-J NUCLEO connector pin-map verification",
                        "status": "SKIP",
                        "reason": "KiCad pcbnew Python module is unavailable for the selected interpreter.",
                    })
                    print("[SKIP] Rev B2-J pin-map script: pcbnew Python module unavailable.")
            else:
                results.append({"name": "KiCad ERC/DRC (Rev B2-J)", "status": "SKIP", "reason": "KiCad CLI not found; CAD checks were not run."})
                print("[SKIP] KiCad CLI not found; Rev B2-J ERC/DRC were not run.")

    passed = sum(1 for r in results if r["status"] == "PASS")
    failed = sum(1 for r in results if r["status"] == "FAIL")
    skipped = sum(1 for r in results if r["status"] == "SKIP")
    summary = {
        "evidence_class": "host-compiled and simulated (NOT physical hardware)",
        "total_steps": len(results),
        "passed": passed,
        "failed": failed,
        "skipped": skipped,
        "results": results,
    }
    print(f"\n=== Summary: {passed} passed, {failed} failed, {skipped} skipped ({len(results)} steps) ===")
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(summary, indent=2), encoding="utf-8")
        print(f"JSON summary written to {args.json_out}")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
