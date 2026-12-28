# AegisMem STM32L432 Stack-Safety Analysis

**Status:** Static analysis passes; physical runtime stack watermark remains outstanding.
**Target:** STM32L432, Cortex-M4F, Thumb, hard-float ABI.
**Compiler:** xPack GNU Arm Embedded GCC 15.2.1 (20251203).
**Build:** firmware/build-stack-audit/ (fresh additive audit build).

## Result

The linker reserves **8,192 bytes (0x2000)** for the MSP stack at 0x2000E000..0x20010000. The highest explicitly reviewed execution path is tick_relocate_write_hal:

| Frame / contribution | Bytes |
|---|---:|
| Reset_Handler | 8 |
| main | 464 |
| aegis_engine_tick | 840 |
| relocate_task_aegismem | 304 |
| write_and_verify_block | 1,064 |
| aegis_phys_hal_write_block | 632 |
| w25q16_page_program | 32 |
| w25q16_wait_ready | 24 |
| w25q16_read_sr1 | 32 |
| hw_spi_transfer | 20 |
| **Thread call-chain subtotal** | **3,420** |
| SysTick_Handler compiler frame | 0 |
| Conservative Cortex-M4F extended exception frame | 104 |
| **Conservative total** | **3,524** |
| **Reserved MSP stack** | **8,192** |
| **Remaining static margin** | **4,668** |

The 104-byte extended exception frame includes the basic 8-word core frame plus the 18-word floating-point extension. It is used as the conservative interrupt-entry allowance; it is not added on top of another 32-byte basic frame. GCC reports SysTick_Handler as a zero-byte static frame because it only increments a global tick counter.

## Other reviewed paths

| Path | Thread frames | With SysTick + 104-byte frame |
|---|---:|---:|
| tick ? relocation ? journal commit | 2,900 B | 3,004 B |
| cold boot ? relocation ? NOR write | 2,644 B | 2,748 B |
| tick ? inspect block ? NOR read | 2,500 B | 2,604 B |
| tick ? backup read ? NOR read | 2,252 B | 2,356 B |
| cold boot ? Golden block verification ? NOR read | 1,716 B | 1,820 B |
| main ? deterministic Golden CRC calculation | 744 B | 848 B |
| factory provision ? Golden/task block write | 2,604 B | 2,708 B |

All 84 compiler .su records are classified static. The checker now fails if any function named in a reviewed chain or SysTick_Handler has no .su record, if a dynamic/unbounded frame is reported, or if the reservation is below 8 KiB.

## Linker and RAM policy

- _Min_Stack_Size = 0x2000; _sstack = 0x2000E000; _estack = 0x20010000.
- .data: 0 bytes at 0x20000000.
- .bss: 8 bytes at 0x20000000..0x20000008.
- Static RAM ends below the reserved stack region.
- Heap is disabled by policy: checker rejects heap output sections, heap/end marker symbols, allocation functions and POSIX syscall symbols.
- Linker assertions enforce .data/.bss ordering, static-RAM/stack separation, 8 KiB minimum stack reservation, total SRAM bounds and application/Golden Core Flash bounds.

## Reproducibility

Use the xPack compiler and Ninja directories already installed on the workstation, then run:

    cmake -B firmware/build-stack-audit -S firmware -G Ninja -DCMAKE_TOOLCHAIN_FILE=<repo>/firmware/cmake/arm-none-eabi.cmake -DCMAKE_MAKE_PROGRAM=<ninja>/ninja.exe
    cmake --build firmware/build-stack-audit
    python firmware/tools/check_elf.py --elf firmware/build-stack-audit/aegismem_stm32l432.elf --build-dir firmware/build-stack-audit --toolchain-bin <xpack-bin>
    python scripts/run_all_tests.py --json-out results/data/run_all_stack_audit.json

The explicit call chains are reviewed paths, not an automatically reconstructed whole-program call graph. The .su figures are compiler-reported per-function static frame sizes; the analysis assumes the listed functions are nested as shown, no recursion occurs, the application runs on MSP, and no unlisted interrupt/nested interrupt consumes additional stack. Confirm these assumptions against final disassembly and on-target behavior before release.

**Not proven:** runtime high-water mark, interrupt timing under load, stack behavior during actual SPI faults, and physical board behavior. Perform an SRAM stack-watermark test and fault-injection HIL after hardware bring-up.

## Additional nested calls and linked C-library frames

The final ELF disassembly was inspected for prebuilt nano-libc helpers, which do not have project .su files. In this linked image, memcmp pushes r4/lr (8 bytes), and memcpy pushes r4/lr (8 bytes) on its copy path. memset and strlen do not adjust the stack. The checker explicitly adds the 8-byte memcmp/memcpy frame to the corresponding paths rather than silently omitting library stack.

Additional verified paths include the NOR write readback SPI path (3,468 bytes including the 104-byte exception frame), NOR readback comparison path (3,424 bytes), journal replica comparison (2,984 bytes), journal replica copy (2,960 bytes), and journal write/readback paths (2,348 / 2,304 bytes). The original page-program/busy-poll path remains the maximum at 3,524 bytes.
