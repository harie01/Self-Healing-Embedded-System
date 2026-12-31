#!/usr/bin/env python3
"""
Gate 2 & Gate 5: Automated ARM ELF, Vector Table, Section Placement,
Golden Core, Heap/Syscall-Absence, RAM-Overlap, and -fstack-usage Checker.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path
from typing import Dict, List, Tuple

FLASH_START = 0x08000000
FLASH_END = 0x0803C000
GOLDEN_START = 0x0803C000
GOLDEN_END = 0x08040000
RAM_START = 0x20000000
RAM_END = 0x20010000

# Conservative Cortex-M4 exception frame upper bounds
EXC_FRAME_BASIC_BYTES = 32
EXC_FRAME_FPU_BYTES = 104  # S0-S15 + FPSCR + alignment + basic frame

REQUIRED_SYMBOLS = [
    "Reset_Handler",
    "SysTick_Handler",
    "NMI_Handler",
    "HardFault_Handler",
    "MemManage_Handler",
    "BusFault_Handler",
    "UsageFault_Handler",
    "Default_Handler",
    "aegis_fault_capture_and_reset",
    "aegis_fault_record_valid",
    "aegis_fault_record_clear",
    "g_aegis_fault_record",
    "hw_iwdg_init",
    "hw_iwdg_refresh",
    "hw_get_time_us",
    "phys_get_time_us",
    "main",
    "aegis_engine_cold_boot_storage",
    "aegis_engine_tick",
    "aegis_journal_load_storage",
    "aegis_journal_commit_storage",
    "g_aegis_golden_core",
    "_sdata",
    "_edata",
    "_sbss",
    "_ebss",
    "_sstack",
    "_estack",
    "_Min_Stack_Size",
    "_sidata",
]

FORBIDDEN_SYMBOLS = [
    # Simulator backend must never be linked into target ELF
    "aegis_hal_init",
    "aegis_hal_read_block",
    "aegis_hal_write_block",
    "aegis_engine_init",
    "aegis_engine_cold_boot",
    # Zero-heap & zero-POSIX-syscall policy
    "_sbrk",
    "malloc",
    "free",
    "calloc",
    "realloc",
    "_write",
    "_read",
    "_close",
    "_fstat",
    "_isatty",
    "_lseek",
    "_exit",
    "_kill",
    "_getpid",
    "_heap_start",
    "_heap_end",
    "__heap_start__",
    "__heap_end__",
    "__malloc_heap_start",
    "__malloc_heap_end",
    "_end",
    "end",
]

# Reachable static call chains from Reset_Handler -> main()
CALL_CHAINS: Dict[str, List[str]] = {
    "tick_relocate_write_hal": [
        "Reset_Handler",
        "main",
        "aegis_engine_tick",
        "relocate_task_aegismem",
        "write_and_verify_block",
        "aegis_phys_hal_write_block",
        "w25q16_page_program",
        "w25q16_wait_ready",
        "w25q16_read_sr1",
        "hw_spi_transfer",
    ],
    "tick_relocate_journal_commit": [
        "Reset_Handler",
        "main",
        "aegis_engine_tick",
        "relocate_task_aegismem",
        "aegis_journal_commit_storage",
        "aegis_journal_load_storage",
        "read_replica",
        "mb85rs64v_read",
        "hw_spi_transfer",
    ],
    "cold_boot_relocate_write_hal": [
        "Reset_Handler",
        "main",
        "aegis_engine_cold_boot_storage",
        "relocate_task_aegismem",
        "write_and_verify_block",
        "aegis_phys_hal_write_block",
        "w25q16_page_program",
        "w25q16_wait_ready",
        "w25q16_read_sr1",
        "hw_spi_transfer",
    ],
    "tick_inspect_block_read": [
        "Reset_Handler",
        "main",
        "aegis_engine_tick",
        "inspect_task_block",
        "aegis_phys_hal_read_block",
        "w25q16_read",
        "hw_spi_transfer",
    ],
    "tick_backup_read_hal": [
        "Reset_Handler",
        "main",
        "aegis_engine_tick",
        "read_verified_task_backup",
        "aegis_phys_hal_read_block",
        "w25q16_read",
        "hw_spi_transfer",
    ],
    "tick_relocate_write_readback_spi": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "write_and_verify_block", "aegis_phys_hal_write_block", "w25q16_read",
        "hw_spi_transfer",
    ],
    "tick_relocate_write_readback_compare": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "write_and_verify_block", "aegis_phys_hal_write_block",
    ],
    "tick_relocate_journal_compare": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_journal_commit_storage", "aegis_journal_load_storage",
        "read_replica", "maps_equal",
    ],
    "tick_relocate_journal_copy": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_journal_commit_storage", "aegis_journal_load_storage",
        "read_replica",
    ],
    "tick_relocate_journal_write_verify_spi": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_journal_commit_storage", "aegis_phys_hal_journal_write",
        "mb85rs64v_read", "hw_spi_transfer",
    ],
    "tick_relocate_journal_write_verify_compare": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_journal_commit_storage", "aegis_phys_hal_journal_write",
    ],
    "cold_boot_verify_golden": [
        "Reset_Handler", "main", "aegis_engine_cold_boot_storage",
        "verify_golden_block_storage", "aegis_phys_hal_read_block",
        "w25q16_read", "hw_spi_transfer",
    ],
    "main_compute_golden_crc": [
        "Reset_Handler", "main", "aegis_engine_default_golden_crc",
    ],
    "factory_provision_write_hal": [
        "Reset_Handler", "main", "aegis_engine_factory_init_storage",
        "engine_provision_on_storage", "write_and_verify_block",
        "aegis_phys_hal_write_block", "w25q16_page_program",
        "w25q16_wait_ready", "w25q16_read_sr1", "hw_spi_transfer",
    ],
    "hardfault_retained_capture": [
        "HardFault_Handler", "aegis_fault_capture_and_reset", "aegis_fault_record_valid",
    ],
    "memmanage_retained_capture": [
        "MemManage_Handler", "aegis_fault_capture_and_reset", "aegis_fault_record_valid",
    ],
    "busfault_retained_capture": [
        "BusFault_Handler", "aegis_fault_capture_and_reset", "aegis_fault_record_valid",
    ],
    "usagefault_retained_capture": [
        "UsageFault_Handler", "aegis_fault_capture_and_reset", "aegis_fault_record_valid",
    ],
    "nmi_retained_capture": [
        "NMI_Handler", "aegis_fault_capture_and_reset", "aegis_fault_record_valid",
    ],
    "iwdg_clock_start": ["hw_iwdg_init", "hw_get_tick_ms"],
    "iwdg_health_refresh": ["hw_iwdg_refresh"],
    "physical_monotonic_time": ["phys_get_time_us", "hw_get_time_us"],
    "adc_vref_sampling": [
        "main", "env_monitor_sample", "hw_adc_read_vrefint",
        "hw_adc_read_channel", "hw_adc_init", "hw_delay_ms", "hw_get_tick_ms",
    ],
    "adc_temperature_sampling": [
        "main", "env_monitor_sample", "hw_adc_read_temp",
        "hw_adc_read_channel", "hw_adc_init", "hw_delay_ms", "hw_get_tick_ms",
    ],
    "stack_watermark_sample": ["main", "aegis_stack_watermark_sample"],
}

# Prebuilt nano-libc helper frames are not represented in GCC .su files.
# objdump of this exact linked image shows memcmp/memcpy push {r4, lr}: 8 bytes.
CALL_CHAIN_EXTERNAL_STACK = {
    "tick_relocate_write_readback_compare": 8,  # memcmp
    "tick_relocate_journal_compare": 8,          # memcmp inside maps_equal
    "tick_relocate_journal_copy": 8,             # memcpy inside read_replica
    "tick_relocate_journal_write_verify_compare": 8,  # memcmp
}

# Additional paths present only in the B2-M three-physical-FRAM image.
B2M_CALL_CHAINS: Dict[str, List[str]] = {
    "main_i2c_fram_self_test_read": [
        "Reset_Handler", "main", "mb85rc64ta_self_test",
        "mb85rc64ta_read", "hw_i2c_transfer",
    ],
    "main_i2c_fram_self_test_write": [
        "Reset_Handler", "main", "mb85rc64ta_self_test",
        "mb85rc64ta_write", "hw_i2c_transfer",
    ],
    "main_i2c_fram_self_test_compare": [
        "Reset_Handler", "main", "mb85rc64ta_self_test",
    ],
    "tick_relocate_journal_read_spi3": [
        "Reset_Handler", "main", "aegis_engine_tick",
        "aegis_journal_load_storage", "read_replica",
        "aegis_phys_hal_journal_read", "mb85rs64v_read", "hw_spi3_transfer",
    ],
    "tick_relocate_journal_read_i2c": [
        "Reset_Handler", "main", "aegis_engine_tick",
        "aegis_journal_load_storage", "read_replica",
        "aegis_phys_hal_journal_read", "mb85rc64ta_read", "hw_i2c_transfer",
    ],
    "tick_relocate_journal_write_spi3": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_journal_commit_storage", "aegis_phys_hal_journal_write",
        "mb85rs64v_write", "hw_spi3_transfer",
    ],
    "tick_relocate_journal_write_i2c": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_journal_commit_storage", "aegis_phys_hal_journal_write",
        "mb85rc64ta_write", "hw_i2c_transfer",
    ],
    "tick_relocate_journal_write_i2c_verify": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_journal_commit_storage", "aegis_phys_hal_journal_write",
        "mb85rc64ta_read", "hw_i2c_transfer",
    ],
    "wear_quorum_load_i2c": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_phys_hal_erase_block", "wear_load_quorum",
        "wear_device_read", "mb85rc64ta_read", "hw_i2c_transfer",
    ],
    "wear_quorum_verify_spi3": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_phys_hal_erase_block", "wear_commit_quorum",
        "wear_device_read", "mb85rs64v_read", "hw_spi3_transfer",
    ],
    "wear_quorum_verify_i2c": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_phys_hal_erase_block", "wear_commit_quorum",
        "wear_device_read", "mb85rc64ta_read", "hw_i2c_transfer",
    ],
    "wear_quorum_load_spi3": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_phys_hal_erase_block", "wear_load_quorum",
        "wear_device_read", "mb85rs64v_read", "hw_spi3_transfer",
    ],
    "wear_quorum_load_spi1": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_phys_hal_erase_block", "wear_load_quorum",
        "wear_device_read", "mb85rs64v_read", "hw_spi_transfer",
    ],
    "wear_quorum_write_spi3": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_phys_hal_erase_block", "wear_commit_quorum",
        "mb85rs64v_write", "hw_spi3_transfer",
    ],
    "wear_quorum_write_spi1": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_phys_hal_erase_block", "wear_commit_quorum",
        "mb85rs64v_write", "hw_spi_transfer",
    ],
    "wear_quorum_write_i2c": [
        "Reset_Handler", "main", "aegis_engine_tick", "relocate_task_aegismem",
        "aegis_phys_hal_erase_block", "wear_commit_quorum",
        "mb85rc64ta_write", "hw_i2c_transfer",
    ],
}
B2M_EXTERNAL_STACK = {
    "main_i2c_fram_self_test_compare": 8,
    "tick_relocate_journal_write_i2c_verify": 8,
    "wear_quorum_verify_i2c": 8,
}



def run(cmd: List[str]) -> str:
    return subprocess.run(cmd, capture_output=True, text=True, check=True).stdout


def parse_sections(readelf_out: str) -> Dict[str, Tuple[int, int]]:
    sections: Dict[str, Tuple[int, int]] = {}
    for line in readelf_out.splitlines():
        m = re.match(r"^\s*\[\s*\d+\]\s+(\S+)\s+\S+\s+([0-9a-fA-F]+)\s+[0-9a-fA-F]+\s+([0-9a-fA-F]+)", line)
        if m:
            sections[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16))
    return sections


def parse_symbols(nm_out: str) -> Dict[str, int]:
    syms: Dict[str, int] = {}
    for line in nm_out.splitlines():
        parts = line.split()
        if len(parts) == 3:
            syms[parts[2]] = int(parts[0], 16)
    return syms


def parse_vector_words(objdump_out: str) -> List[int]:
    words: List[int] = []
    for line in objdump_out.splitlines():
        m = re.match(r"^\s*[0-9a-fA-F]+\s+((?:[0-9a-fA-F]{8}\s*)+)", line)
        if m:
            for tok in m.group(1).split():
                words.append(int.from_bytes(bytes.fromhex(tok), "little"))
    return words


def parse_stack_usage(build_dir: Path) -> Dict[str, Tuple[int, str]]:
    su_map: Dict[str, Tuple[int, str]] = {}
    for su in sorted(build_dir.rglob("*.su")):
        for line in su.read_text(encoding="utf-8", errors="replace").splitlines():
            parts = line.split("\t")
            if len(parts) >= 3:
                func = parts[0].split(":")[-1]
                # GCC may suffix optimized static clones (.constprop.N/.isra.N).
                # Normalize the clone name to the source function and retain the
                # largest frame, which is the conservative bound for that source.
                func = re.sub(r"\.(?:constprop|isra|part)(?:\.\d+)?$", "", func)
                size = int(parts[1])
                kind = parts[2].strip()
                if func not in su_map or size > su_map[func][0]:
                    su_map[func] = (size, kind)
    return su_map


def main() -> int:
    parser = argparse.ArgumentParser(description="Inspect AegisMem ARM ELF and stack safety.")
    parser.add_argument("--elf", type=Path, required=True)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--toolchain-bin", type=Path, required=True)
    args = parser.parse_args()

    suffix = ".exe" if os.name == "nt" else ""
    readelf = str(args.toolchain_bin / ("arm-none-eabi-readelf" + suffix))
    nm = str(args.toolchain_bin / ("arm-none-eabi-nm" + suffix))
    objdump = str(args.toolchain_bin / ("arm-none-eabi-objdump" + suffix))

    errors: List[str] = []
    sections = parse_sections(run([readelf, "-S", str(args.elf)]))
    symbols = parse_symbols(run([nm, str(args.elf)]))
    vectors = parse_vector_words(run([objdump, "-s", "-j", ".isr_vector", str(args.elf)]))
    call_chains = dict(CALL_CHAINS)
    external_stack = dict(CALL_CHAIN_EXTERNAL_STACK)
    is_b2m = "mb85rc64ta_self_test" in symbols and "hw_i2c_transfer" in symbols
    if is_b2m:
        call_chains.update(B2M_CALL_CHAINS)
        external_stack.update(B2M_EXTERNAL_STACK)

    # 1. Required & forbidden symbols. Factory and runtime images have
    # intentionally different entry paths and linked symbol sets.
    required_symbols = list(REQUIRED_SYMBOLS)
    cache_path = args.build_dir / "CMakeCache.txt"
    factory_image = cache_path.is_file() and "AEGIS_FACTORY_PROVISION:BOOL=ON" in cache_path.read_text(encoding="utf-8", errors="replace")
    if factory_image:
        required_symbols = [name for name in required_symbols
                            if name not in ("aegis_engine_cold_boot_storage", "aegis_journal_load_storage")]
        required_symbols.extend(("aegis_engine_factory_init_storage", "engine_provision_on_storage"))
    if is_b2m:
        required_symbols.extend(("mb85rc64ta_self_test", "mb85rc64ta_read",
                                 "mb85rc64ta_write", "hw_i2c_transfer",
                                 "hw_spi3_transfer"))
    for req in required_symbols:
        if req not in symbols:
            errors.append(f"Missing required target symbol: {req}")
    for forb in FORBIDDEN_SYMBOLS:
        if forb in symbols:
            errors.append(f"Forbidden symbol linked into target ELF: {forb}")

    # 2. Vector table checks
    if len(vectors) < 16:
        errors.append(f"Vector table has only {len(vectors)} entries (expected >= 16)")
    else:
        if vectors[0] != RAM_END:
            errors.append(f"MSP entry[0]=0x{vectors[0]:08X} != _estack 0x{RAM_END:08X}")
        for idx, name in ((1, "Reset_Handler"), (15, "SysTick_Handler")):
            addr = vectors[idx]
            if not (FLASH_START <= addr < FLASH_END) or (addr & 1) == 0:
                errors.append(f"Vector[{idx}] ({name})=0x{addr:08X} invalid Thumb Flash address")

    # 3. Flash / Golden Core section placement
    for sec in (".isr_vector", ".text"):
        if sec not in sections:
            errors.append(f"Missing section {sec}")
        else:
            addr, size = sections[sec]
            if addr < FLASH_START or (addr + size) > FLASH_END:
                errors.append(f"Section {sec} [0x{addr:08X}..0x{addr+size:08X}) outside FLASH")

    if ".golden_core" not in sections:
        errors.append("Missing .golden_core section")
    else:
        gaddr, gsize = sections[".golden_core"]
        if gsize == 0:
            errors.append(".golden_core section is empty")
        if gaddr < GOLDEN_START or (gaddr + gsize) > GOLDEN_END:
            errors.append(f".golden_core [0x{gaddr:08X}..0x{gaddr+gsize:08X}) outside GOLDEN_CORE region")

    # 4. RAM layout non-overlap check (zero-heap policy)
    if any(name.startswith(".heap") for name in sections):
        errors.append("Heap output section is present despite zero-heap policy")
    if any(name in symbols for name in ("_heap_start", "_heap_end", "__heap_start__", "__heap_end__", "__malloc_heap_start", "__malloc_heap_end", "_end", "end")):
        errors.append("Heap/end marker symbol is present despite zero-heap policy")
    sdata = symbols.get("_sdata", 0)
    edata = symbols.get("_edata", 0)
    sbss = symbols.get("_sbss", 0)
    ebss = symbols.get("_ebss", 0)
    sstack = symbols.get("_sstack", 0)
    estack = symbols.get("_estack", 0)
    min_stack = symbols.get("_Min_Stack_Size", 0)

    if not (RAM_START <= sdata <= edata <= sbss <= ebss <= sstack < estack <= RAM_END):
        errors.append(
            f"RAM layout invalid/overlapping: .data[0x{sdata:08X}..0x{edata:08X}) "
            f".bss[0x{sbss:08X}..0x{ebss:08X}) stack[0x{sstack:08X}..0x{estack:08X})"
        )
    if (estack - sstack) != min_stack:
        errors.append(f"Stack span ({estack - sstack} B) != _Min_Stack_Size ({min_stack} B)")
    if min_stack < 0x2000:
        errors.append(f"Stack reservation {min_stack} B is below the enforced 8 KiB minimum")
    if ".data" in sections and sections[".data"] != (sdata, edata - sdata):
        errors.append("ELF .data section does not match linker _sdata/_edata symbols")
    if ".bss" in sections and sections[".bss"] != (sbss, ebss - sbss):
        errors.append("ELF .bss section does not match linker _sbss/_ebss symbols")
    sidata = symbols.get("_sidata", 0)
    if not (FLASH_START <= sidata <= FLASH_END and sidata + (edata - sdata) <= FLASH_END):
        errors.append(f".data load image [0x{sidata:08X}..0x{sidata + (edata - sdata):08X}) outside application FLASH")

    # 5. Static stack-usage analysis (HARD FAIL if exceeded)
    su_map = parse_stack_usage(args.build_dir)
    systick_bytes = su_map.get("SysTick_Handler", (0, "missing"))[0]
    worst_chain_name = ""
    worst_total = 0

    print("=== AegisMem ARM ELF & Stack-Safety Verification Report ===")
    print(f"  ELF          : {args.elf}")
    print(f"  Board profile: {'B2-M three-domain' if is_b2m else 'B2-J baseline'}")
    for sec in (".isr_vector", ".text", ".golden_core", ".data", ".bss"):
        if sec in sections:
            a, s = sections[sec]
            print(f"  {sec:12s}: addr=0x{a:08X} size={s:5d} B (0x{s:X})")
    print(f"  RAM .data    : 0x{sdata:08X}..0x{edata:08X} ({edata - sdata} B)")
    print(f"  RAM .bss     : 0x{sbss:08X}..0x{ebss:08X} ({ebss - sbss} B)")
    print(f"  RAM stack    : 0x{sstack:08X}..0x{estack:08X} ({min_stack} B reserved; zero-heap)")
    print(f"  Heap policy  : no heap sections/markers or allocation/syscall symbols (checked)")
    print(f"  MSP[0]       : 0x{vectors[0]:08X}  Reset[1]: 0x{vectors[1]:08X}  SysTick[15]: 0x{vectors[15]:08X}")
    print(f"  .su functions: {len(su_map)} (SysTick_Handler = {systick_bytes} B measured)")
    print("  Call-chain static analysis (measured .su sums; explicit reviewed call paths):")

    for cname, funcs in call_chains.items():
        measured = sum(su_map.get(f, (0, "missing"))[0] for f in funcs)
        external = external_stack.get(cname, 0)
        total_fpu = measured + external + systick_bytes + EXC_FRAME_FPU_BYTES
        total_basic = measured + external + systick_bytes + EXC_FRAME_BASIC_BYTES
        print(
            f"    {cname:42s}: .su={measured:4d} B | libc={external:2d} B | "
            f"+ISR+basic={total_basic:4d} B | +ISR+FPU={total_fpu:4d} B"
        )
        if total_fpu > worst_total:
            worst_total = total_fpu
            worst_chain_name = cname

    if not su_map:
        errors.append("No .su stack-usage files found in build directory")
    else:
        # A missing frame must never silently contribute zero bytes to a bound.
        required_frames = {"SysTick_Handler"}
        for chain in call_chains.values():
            required_frames.update(chain)
        missing_frames = sorted(required_frames.difference(su_map))
        if missing_frames:
            errors.append("Missing required .su stack frames: " + ", ".join(missing_frames))
        dynamic_frames = sorted(name for name, (_, kind) in su_map.items() if "dynamic" in kind.lower())
        if dynamic_frames:
            errors.append("Dynamic/unbounded stack frame(s) require manual bound: " + ", ".join(dynamic_frames))
    if su_map and worst_total > min_stack:
        errors.append(
            f"INSUFFICIENT STACK: worst chain '{worst_chain_name}' = {worst_total} B "
            f"> _Min_Stack_Size = {min_stack} B"
        )
    else:
        headroom = min_stack - worst_total
        print(
            f"  Worst-case conservative total : {worst_total} B ({worst_chain_name} + SysTick + {EXC_FRAME_FPU_BYTES} B FPU frame)"
        )
        print(f"  Margin inside _Min_Stack_Size : {headroom} B spare ({min_stack} B reserved)")

    for e in errors:
        print(f"  ERR : {e}")

    if errors:
        print("RESULT: FAIL")
        return 1
    print("RESULT: PASS (static analysis only; runtime stack-watermark test still required on hardware)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
