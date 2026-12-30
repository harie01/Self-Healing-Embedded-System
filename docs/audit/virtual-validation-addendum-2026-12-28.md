# AegisMem Virtual Validation Addendum — 2026-12-28

## Summary

The existing `challenge` worktree was continued in place. A stateful virtual SPI board was added and integrated into the standard automated test runner. The firmware was rebuilt for STM32L432KC with GCC stack-usage and call-graph output enabled. Rev B2-I ERC/DRC were independently rerun.

## Model-driven virtual hardware validation

New source and runner:

- `tools/hil/virtual_board_hil.c`
- `tools/hil/run_virtual_board_hil.py`

The runner compiles and executes the actual project W25Q16-compatible NOR driver, MB85RS64 FRAM driver and `aegismem_phys_hal.c` against a stateful host-side SPI device model. It is integrated into `scripts/run_all_tests.py`.

**Virtual board result: 24 passed, 0 failed.** Checks cover driver initialization; NOR JEDEC EF 40 15; FRAM active MB85RS64T RDID; NOR page program/readback/page-boundary/erase rules; FRAM read/write and capacity checks; physical-HAL block serialization/readback; Golden Core erase/write protection; FRAM journal write/read verification; injected mid-page NOR power interruption and retained partial-write boundary; and stuck-BUSY timeout handling.

This is model-driven virtual HIL, not physical HIL. The model does not reproduce analog voltage/current, SPI signal integrity, silicon timing corners, supervisor electrical thresholds, real brownout behaviour, package parasitics, solder defects or actual chip-specific undocumented behaviour. It validates software command sequencing and storage-adapter behaviour against the implemented model.

## Full automated test campaign

`results/data/virtual-validation-suite-2026-12-28.json` records **14/14 test steps passed, 0 failed**. It includes the existing C99 core, physical-layout/power-cut, Rev A driver mock, NUCLEO profile, Python tests, telemetry mock, new virtual-board HIL, and optional Rev A KiCad ERC/DRC checks.

The new virtual-board test's detailed console result is 24/24. The test runner's HIL mock remains separate and is not counted as physical hardware validation.

## ARM target build

The isolated target build at `D:\Temp\AegisMem-local-validation\firmware-build-verified` completed successfully for STM32L432KC / Cortex-M4 using xPack ARM GCC 15.2.1. The final ELF and linker map are preserved in `results/firmware/`.

The firmware CMake target now emits both `-fstack-usage` and `-fcallgraph-info=su` data. The compiler generated 95 per-function stack records and per-translation-unit call graphs. The largest individual static frame is 1,064 bytes (`write_and_verify_block`). The call graphs contain indirect-call placeholders for storage/HAL function pointers; those targets are not all statically resolved. Therefore this report does not claim a proven maximum nested call-chain bound. Interrupt nesting and exception stacking are also outside this compiler report.

The linker reserves an 8,192-byte MSP stack. Startup watermark instrumentation is compiled into the image, but no real MCU has executed it; runtime high-water measurement remains unmeasured. Unicorn, Capstone and pyelftools are installed, but a complete faithful STM32L432 system emulation requires peripheral models and was not represented as a successful target execution here.

Stack artifacts are preserved in `results/stack-analysis/callgraph/` and `results/stack-analysis/stack-usage/`.

## Rev B2-I CAD verification

Fresh KiCad 10.0.6 CLI checks on the Rev B2-I design:

- ERC: 0 errors, 0 warnings, 0 messages; ignored checks: none.
- DRC: 0 violations, 0 unconnected pads, 0 footprint errors; ignored checks: none.

Reports: `hardware/kicad/aegismem-nucleo-carrier-rev-b2i/carrier-erc-rev-b2i-2026-12-28.rpt` and `carrier-drc-rev-b2i-2026-12-28.rpt`.

These are CAD rule checks, not proof of physical mating, assembly quality or electrical performance.

## BOM / driver naming reconciliation

The Rev B2-I procurement BOM remains authoritative at `hardware/kicad/aegismem-nucleo-carrier-rev-b2i/bom.csv` and selects Winbond `W25Q16RVCNJM`. The generic `hardware/bom.csv` is explicitly marked as a legacy Rev A estimate and points to the Rev B2-I BOM. The legacy driver filename and API remain `w25q16jv.*` for source compatibility, but the header now describes a W25Q16JV-compatible command driver and records the Rev B2-I RV-M-family selection / expected EF 70 15 JEDEC identity. Actual received part markings and supplier traceability are not verified.

## Remaining non-software gates

| Item | Status | Why it cannot be honestly closed from this PC |
|---|---|---|
| Physical assembly and inspection | Pending | No fabricated board, components or physical inspection equipment |
| Physical hardware-in-the-loop | Pending | No actual NUCLEO-L432KC and carrier attached |
| Runtime stack high-water measurement | Pending | Requires running instrumented firmware on the real MCU under worst-case workload |
| Mechanical mating / SB15 LED-load inspection | Pending | Requires the exact NUCLEO revision in hand; PB3/PB4/PB5 SPI routing is now DRC-verified |
| Electrical validation | Pending | Requires real board, controlled supply and measurement equipment |

## Repository preservation

All work remains on `challenge` at HEAD `bd2b4393c2cb5402609cff39f4bcc4c858cde7e722fd85ff5bf9aa8ebc00e403`. No commit, push, reset, clean, deletion, deployment or Actions trigger was performed.
## Additional PC-only mechanical, HIL and ARM emulation work

### Virtual mechanical export

KiCad 10 exported the Rev B2-I carrier to STEP with component geometry. The full assembly STEP is approximately 1.82 MB; a board-only STEP export is approximately 75 KB. The full export contains component/board solid and face entities. The board remains 62 x 48 mm, two copper layers, 31 footprints. The independently rerun Rev B2-I ERC/DRC evidence remains 0 errors, 0 warnings, 0 DRC violations, 0 unconnected pads and 0 footprint errors.

The STEP exports are CAD deliverables, not a completed mating proof. No exact NUCLEO-L432KC carrier-board STEP model was found in the repository, and no FreeCAD/OpenCascade/CadQuery geometry kernel was installed for scripted interference analysis. The NUCLEO connector engagement, standoff height, underside clearance and physical component fit therefore remain unverified. KiCad DRC does not prove 3D mating clearance.

### Expanded stateful virtual HIL

The host-executed virtual board test now passes 28/28 checks. Two additional injected transport-fault tests cover NOR and FRAM SPI transfer failures, propagation to the driver API, and recovery on the next transaction. Existing checks continue to cover device identification, page program/read/erase, FRAM read/write, physical-HAL record and journal roundtrips, Golden Core protection, partial NOR programming after injected power loss, and stuck-BUSY timeout.

This remains virtual HIL: actual project C drivers and physical-HAL code execute against a stateful host-side device model. It does not establish real electrical timing, signal integrity, brownout behaviour, watchdog reset timing, or board-level HIL.

### ARM instruction emulation and stack watermark attempt

The built STM32L432KC ELF was loaded into Unicorn in Cortex-M4 Thumb/M-class mode. The reset path executed 300,000 ARM instructions with synthetic zero-backed MMIO and minimal SPI1/USART1 status shims. Unicorn did not support the firmware's MRS MSP instruction in this path, so that single instruction was replaced in the emulation image with equivalent MOV R2,SP plus NOP; the repository ELF itself was not modified by this shim.

The actual compiled `aegis_stack_watermark_sample` routine was then invoked against the stack state accumulated by the emulated firmware path. It reported a 576-byte emulated watermark peak and no overflow flag. This is an emulated observation under the stated shims, not a physical MCU high-water measurement and not a complete workload maximum: the emulation did not establish a faithful STM32 peripheral model or complete every runtime workload. The 8,192-byte MSP reservation and 6,553-byte acceptance budget remain unchanged.

Compiler static analysis remains 15 translation units of `.su` records and 15 compiler call-graph files, with a largest individual frame of 1,064 bytes. The compiler graphs contain 93 indirect-call placeholders; callback targets, interrupt nesting and all execution paths are not yet fully bounded. Therefore no complete worst-case stack proof is claimed.

### Tool and evidence boundary

No Renode, QEMU, STM32CubeIDE, STM32CubeProgrammer, OpenOCD, FreeCAD, OpenCascade or CadQuery installation was found in the checked PC locations. KiCad and the installed Python/Unicorn/Capstone/pyelftools stack were used without installing additional packages. Physical assembly and real-board HIL remain pending until the exact NUCLEO board and carrier hardware are available.
