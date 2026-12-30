#!/usr/bin/env python3
"""Run a bounded Cortex-M4 firmware smoke emulation against an explicitly selected ELF.

This is a host-side instruction-flow probe. MMIO/SPI shims are synthetic and do
not qualify peripheral timing, watchdog electrical behavior, or real silicon.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

from elftools.elf.elffile import ELFFile
from unicorn import (
    Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS,
    UC_HOOK_MEM_INVALID, UC_HOOK_CODE,
)
from unicorn.arm_const import (
    UC_ARM_REG_MSP, UC_ARM_REG_PC, UC_ARM_REG_XPSR, UC_ARM_REG_LR,
)
from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB


def load_elf(path: Path):
    with path.open("rb") as stream:
        elf = ELFFile(stream)
        image = [
            (segment["p_paddr"], segment.data())
            for segment in elf.iter_segments()
            if segment["p_type"] == "PT_LOAD" and segment["p_filesz"]
        ]
        vector = next((data for address, data in image if address == 0x08000000), None)
        if vector is None or len(vector) < 8:
            raise RuntimeError("ELF has no complete STM32 flash vector table at 0x08000000")
        initial_msp = int.from_bytes(vector[:4], "little")
        reset_vector = int.from_bytes(vector[4:8], "little")
        symbols = {
            symbol.name: symbol["st_value"]
            for section in elf.iter_sections()
            if section.name == ".symtab"
            for symbol in section.iter_symbols()
            if symbol.name
        }
    return image, initial_msp, reset_vector, symbols


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path, help="STM32L432 ELF to emulate")
    parser.add_argument("--max-instructions", type=int, default=300000)
    parser.add_argument("--watermark-instructions", type=int, default=100000)
    args = parser.parse_args()
    if args.max_instructions <= 0 or args.watermark_instructions <= 0:
        parser.error("instruction limits must be positive")
    if not args.elf.is_file():
        parser.error(f"ELF file does not exist: {args.elf}")

    image, initial_msp, reset_vector, symbols = load_elf(args.elf)
    sample_symbol = symbols.get("aegis_stack_watermark_sample")
    if sample_symbol is None:
        raise RuntimeError("ELF symbol table is missing aegis_stack_watermark_sample")

    disassembler = Cs(CS_ARCH_ARM, CS_MODE_THUMB)
    patched = []
    for address, data in image:
        for insn in disassembler.disasm(data, address):
            if insn.mnemonic == "mrs" and "msp" in insn.op_str.lower():
                # Unicorn's Cortex-M model does not implement MRS MSP consistently.
                # The watermark function only snapshots MSP into r2 in this build.
                if insn.op_str.lower().replace(" ", "") != "r2,msp" or insn.size != 4:
                    raise RuntimeError(
                        f"Unsupported MRS form at 0x{insn.address:08X}: {insn.op_str}"
                    )
                patched.append(insn.address)
    if len(patched) != 1:
        raise RuntimeError(f"Expected one MRS r2, MSP instruction; found {len(patched)}")

    uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    uc.mem_map(0x08000000, 0x00100000)
    uc.mem_map(0x20000000, 0x00010000)
    uc.mem_map(0x40000000, 0x20000000)
    uc.mem_map(0xE0000000, 0x00010000)
    for address, data in image:
        uc.mem_write(address, data)

    # Equivalent MOV R2, SP + NOP replacement at the discovered instruction address.
    uc.mem_write(patched[0], bytes.fromhex("6a4600bf"))
    # Synthetic status shims only; they do not model timing or peripheral side effects.
    uc.mem_write(0x40013008, (3).to_bytes(4, "little"))  # SPI1 TXE + RXNE
    uc.mem_write(0x4001381C, (0xC0).to_bytes(4, "little"))  # USART1 TXE + TC

    instruction_count = 0
    last_pc = reset_vector & ~1
    stop_reason = "instruction cap"

    def on_instruction(machine, address, size, _user):
        nonlocal instruction_count, last_pc
        instruction_count += 1
        last_pc = address
        if instruction_count <= 20:
            insn = next(disassembler.disasm(bytes(machine.mem_read(address, size)), address), None)
            if insn:
                print(f"{instruction_count:04d} {address:08X}: {insn.mnemonic} {insn.op_str}")
        if instruction_count >= args.max_instructions:
            machine.emu_stop()

    def on_invalid_memory(_machine, access, address, _size, _value, _user):
        nonlocal stop_reason
        stop_reason = f"unmapped access {access} at {address:08X}"
        return False

    uc.hook_add(UC_HOOK_CODE, on_instruction)
    uc.hook_add(UC_HOOK_MEM_INVALID, on_invalid_memory)
    uc.reg_write(UC_ARM_REG_MSP, initial_msp)
    uc.reg_write(UC_ARM_REG_PC, reset_vector | 1)
    uc.reg_write(UC_ARM_REG_XPSR, 0x01000000)

    try:
        uc.emu_start(reset_vector | 1, 0, count=args.max_instructions)
        if instruction_count < args.max_instructions:
            stop_reason = "firmware/hook stopped"
    except Exception as exc:
        stop_reason = f"{type(exc).__name__}: {exc}"

    # Call the watermark sampler using its ELF symbol, not a fixed address.
    instruction_count = 0
    return_sentinel = 0x08000000
    uc.reg_write(UC_ARM_REG_LR, return_sentinel | 1)
    uc.reg_write(UC_ARM_REG_PC, sample_symbol | 1)
    try:
        uc.emu_start(
            sample_symbol | 1,
            return_sentinel,
            count=args.watermark_instructions,
        )
    except Exception as exc:
        print("watermark sample error", type(exc).__name__, str(exc))

    print(
        "instructions", instruction_count,
        "last_pc", hex(last_pc),
        "stop", stop_reason,
        "MSP", hex(uc.reg_read(UC_ARM_REG_MSP)),
    )
    for name in (
        "aegis_stack_watermark_initialized",
        "aegis_stack_watermark_peak_used_bytes",
        "aegis_stack_watermark_overflow_detected",
    ):
        if name in symbols:
            address = symbols[name]
            value = int.from_bytes(uc.mem_read(address, 4), "little")
            print(name, hex(address), value)
    print(
        "CAVEAT: synthetic zero-backed MMIO and SPI1/USART status shims; "
        "not STM32L432 silicon or physical stack proof."
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (RuntimeError, OSError, StopIteration) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        raise SystemExit(2)
