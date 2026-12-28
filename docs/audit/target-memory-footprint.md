# STM32L432 target memory footprint

**Compiler:** xPack GNU Arm Embedded GCC 15.2.1 (20251203)
**Build:** runtime image in firmware/build-stack-audit
**Evidence:** target-ABI compile-only size probe plus ELF/map and GCC .su output.

## Measured target footprint

| Item | Size | Measurement |
|---|---:|---|
| aegis_engine_t, AEGIS_TARGET_NO_SIM | 240 B | ARM object symbol size |
| aegis_fault_map_t | 112 B | ARM object symbol size |
| .isr_vector | 64 B | Linked ELF section |
| .text | 11,472 B | Linked runtime ELF after explicit boot-result UART status |
| .golden_core | 80 B | Linked ELF section; integrity anchor only |
| .data | 0 B | Linked ELF section |
| .bss | 8 B | Linked ELF section |
| Reserved MSP stack | 8,192 B | Linker region |
| Worst reviewed static call chain plus FPU exception frame | 3,524 B | GCC .su analysis |
| Remaining static stack reservation | 4,668 B | 8,192 - 3,524 |

The 240-byte target engine context is not the same as the 20,136-byte host simulator structure. The host build embeds simulator state and reference images for fault experiments; AEGIS_TARGET_NO_SIM removes those members from the MCU ABI.

## Reproduce the target structure sizes

The checked-in probe and script compile against the ARM target ABI without linking the probe into the firmware:

~~~powershell
python firmware/tools/check_target_size.py --toolchain-bin "D:/path/to/xpack/bin"
~~~

Default budgets are 256 bytes for the engine context and 128 bytes for the fault map. The current result is 240 bytes and 112 bytes, respectively. The probe object is created in a temporary directory and is not linked into the firmware.

## Storage efficiency

The Rev A demonstrator maps 16 NOR sectors of 4 KiB each (64 KiB total) to 16 logical blocks. Each logical record contains 256 bytes of payload, 32 bytes of SECDED and 4 bytes of CRC32C. The design therefore reserves 64 KiB of the 2-MiB NOR while exposing 4 KiB of logical payload capacity. This low density is an explicit simplicity/isolation trade-off: one logical block owns one erase sector. It is not an efficient general-purpose flash allocator.

The target FRAM journal uses six 128-byte serialized records: 768 bytes of 8,192 bytes (9.375%). The host simulator stores six 112-byte C structures (672 bytes); do not confuse the host representation with the target wire format.
