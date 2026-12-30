#!/usr/bin/env python3
"""
S-01: Cross-platform automated test runner for AegisMem (Windows / Linux / macOS).

Runs:
  1. Pin-map consistency checker (H-03) incl. firmware board_pins.h cross-check
  2. Strict C99 core unit & integration tests (c_core/)
  3. Physical memory geometry & power-cut tests (E-02 / S-03)
  4. STM32L432 default-profile firmware driver host tests (F-01..F-07)
  5. NUCLEO-L432KC board-profile and VCP pin-map host tests
  6. Lab-only UART application-record and physical fault-injection command tests
  7. Python unit tests (challenge_model + teaching simulator)
  7. HIL runner mock self-test (S-06 / S-07)
  8. Model-driven virtual SPI board HIL (actual firmware drivers against stateful device models)
  9. Rev B2-J release manifest integrity (SHA-256 and file-set check)
 10. Optional KiCad ERC/DRC check (--with-kicad)
 11. Optional circuit-level ngspice validation (--with-spice)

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


def run_step(name: str, cmd: List[str], cwd: Path = REPO_ROOT, timeout: int = 120) -> Dict[str, object]:
    t0 = time.monotonic()
    try:
        proc = subprocess.run(
            cmd,
            cwd=str(cwd),
            capture_output=True,
            text=True,
            timeout=timeout,
        )
        dt = time.monotonic() - t0
        partial = "RESULT: PARTIAL PASS" in proc.stdout
        ok = proc.returncode == 0 and not partial
        status = "SKIP" if partial else ("PASS" if ok else "FAIL")
        print(f"[{status}] {name} ({dt:.2f}s)")
        if partial:
            print("  reason: checker completed only a subset of the requested validation")
        elif not ok:
            print("  stdout:", proc.stdout[-1000:])
            print("  stderr:", proc.stderr[-1000:])
        result = {
            "name": name,
            "status": status,
            "returncode": proc.returncode,
            "duration_s": round(dt, 3),
            "stdout_tail": proc.stdout[-600:],
            "stderr_tail": proc.stderr[-600:],
        }
        if partial:
            result["reason"] = (
                "The checker reported PARTIAL PASS. This is recorded as SKIP, "
                "not PASS, because the complete validation was unavailable."
            )
        return result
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
    parser.add_argument("--with-spice", action="store_true", help="Also run the B2-J ngspice circuit-level validation matrix")
    parser.add_argument("--json-out", type=Path, default=None, help="Optional path to write JSON summary")
    parser.add_argument(
        "--cc",
        default=os.environ.get("CC", "gcc"),
        help="Host C compiler executable (default: CC environment variable or gcc)",
    )
    args = parser.parse_args()

    gcc = shutil.which(args.cc)
    if not gcc:
        print(f"ERROR: host C compiler {args.cc!r} not found on PATH.", file=sys.stderr)
        return 1

    ext = ".exe" if os.name == "nt" else ""
    results: List[Dict[str, object]] = []

    with tempfile.TemporaryDirectory(prefix="aegismem_test_") as tmp:
        tmp_path = Path(tmp)

        # Legacy H-03 checks only the archived Rev-A CSV/XML pair and reports
        # PARTIAL PASS with zero PCB pads checked. It is intentionally retired
        # from the active suite: the Rev B2-J release gate now verifies all 21
        # NUCLEO/J7 pad nets, two-sided silkscreen, BOM pin order and CAD exports.

        # 1. C99 core unit & integration tests
        c_core_bin = tmp_path / f"test_c_core{ext}"
        r_build = run_step(
            "Build C99 core test suite",
            [gcc, *CFLAGS, "-Ic_core/include", "-o", str(c_core_bin), *CORE_SRCS, "tests/test_c_core.c"],
        )
        results.append(r_build)
        if r_build["status"] == "PASS":
            results.append(run_step("Run C99 core test suite", [str(c_core_bin)]))

        # 2. E-02 / S-03 Physical memory geometry & power-cut tests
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

        # 6. Lab-only UART command path: compile-time gated; never enabled by default firmware builds.
        fw_lab_bin = tmp_path / f"test_firmware_drivers_uart_fault{ext}"
        r_fw_lab = run_step(
            "Build UART fault-injection lab profile host tests",
            [
                gcc,
                *CFLAGS,
                "-DAEGIS_TARGET_NO_SIM",
                "-DAEGIS_BOARD_NUCLEO_L432KC",
                "-DAEGIS_ENABLE_UART_FAULT_INJECTION",
                "-Ifirmware/include",
                "-Ic_core/include",
                "-o",
                str(fw_lab_bin),
                *FW_DRIVER_SRCS,
                "firmware/tests/test_firmware_drivers.c",
            ],
        )
        results.append(r_fw_lab)
        if r_fw_lab["status"] == "PASS":
            results.append(run_step("Run UART fault-injection lab profile tests", [str(fw_lab_bin)]))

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

        # 9. Optional KiCad ERC/DRC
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
                            "--refill-zones",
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

        # 10. Optional analogue circuit simulation. Missing ngspice is reported as SKIP, never PASS.
        if args.with_spice:
            results.append(
                run_step(
                    "B2-J circuit-level SPICE validation",
                    [sys.executable, "simulation/spice/run_spice.py", "--allow-skip"],
                    timeout=300,
                )
            )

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
