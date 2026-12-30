# STM32L432 target memory footprint

**Status: previous target measurement superseded by journal-v3 change.**

The checked-in ELF/map/stack measurements below were generated before the fault-map expansion from 112 bytes to 176 bytes. They are historical evidence only and must not be quoted as the current firmware footprint.

## Historical pre-journal-v3 measurement (not current)

| Item | Previous size | Status |
|---|---:|---|
| `aegis_engine_t`, `AEGIS_TARGET_NO_SIM` | 240 B | Pre-v3; rebuild required |
| `aegis_fault_map_t` | 112 B | Pre-v2; rebuild required |
| `.text` | 11,472 B | Pre-v2; rebuild required |
| Reserved MSP stack | 8,192 B | Linker configuration; recheck with current image |
| Worst reviewed static call chain plus FPU exception frame | 3,524 B | Pre-v2; rebuild required |

## Current journal-v3 sizes

The current `aegis_fault_map_t` includes 16 saturating 32-bit erase-intent counters. Its expected C ABI size is 176 bytes (verify with the ARM target compiler before release). The target engine contains this map, so the prior 240-byte engine measurement is no longer valid; the expected size rises by at least 64 bytes, to approximately 304 bytes, subject to target ABI alignment and other source changes.

The journal wire record is 192 bytes. Six slots consume 1,152 bytes of the 8,192-byte MB85RS64T (14.06%). Two 80-byte copy-on-write wear records add 160 bytes, bringing the explicitly allocated journal + wear metadata to 1,312 bytes (16.02% of FRAM). The experiment harness now obtains the journal wire footprint from the compiled C library rather than hard-coding the old 6 × 128-byte value.

## Required remeasurement

Run these against the current `challenge` commit using the same ARM GNU toolchain used for the previous measurement:

~~~powershell
python firmware/tools/check_target_size.py --toolchain-bin "D:/path/to/xpack/bin"
~~~

Then rebuild the target ELF, regenerate the map and GCC `.su` files, and rerun:
- static call-chain review, including indirect callback targets;
- stack-budget analysis and interrupt nesting assumptions;
- linker section/heap/syscall checks;
- runtime stack watermark on an actual STM32L432KC.

Do not retain the old 240-byte engine / 112-byte map / 3,524-byte stack figures as current evidence.
