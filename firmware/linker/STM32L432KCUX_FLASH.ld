/* STM32L432KCU6: 256 KB Flash, 64 KB SRAM.
 * Application Flash : 0x08000000..0x0803BFFF (240 KiB)
 * Golden Core region: 0x0803C000..0x0803FFFF (16 KiB, linker-reserved; WRP option bytes NOT yet enabled)
 * SRAM              : 0x20000000..0x2000FFFF (64 KiB)
 */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH       (rx)  : ORIGIN = 0x08000000, LENGTH = 240K
    GOLDEN_CORE (r)   : ORIGIN = 0x0803C000, LENGTH = 16K
    RAM         (xrw) : ORIGIN = 0x20000000, LENGTH = 64K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);
_Min_Stack_Size = 0x2000; /* 8,192 bytes reserved minimum stack margin (zero-heap policy) */
_sstack = _estack - _Min_Stack_Size;

SECTIONS
{
    .isr_vector :
    {
        . = ALIGN(4);
        KEEP(*(.isr_vector))
        . = ALIGN(4);
    } > FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text) *(.text*)
        *(.rodata) *(.rodata*)
        *(.init) *(.fini)
        *(.preinit_array*) *(.init_array*) *(.fini_array*)
        *(.ARM.extab*)
        *(.ARM.exidx*)
        . = ALIGN(4);
        _etext = .;
    } > FLASH

    .golden_core (READONLY) :
    {
        . = ALIGN(4);
        _sgolden = .;
        KEEP(*(.golden_core))
        . = ALIGN(4);
        _egolden = .;
    } > GOLDEN_CORE

    _sidata = LOADADDR(.data);
    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data) *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH

    .bss :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss) *(.bss*) *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    /* Retained across watchdog/system resets; Reset_Handler must not clear it. */
    .noinit (NOLOAD) :
    {
        . = ALIGN(4);
        _snoinit = .;
        *(.noinit) *(.noinit*)
        . = ALIGN(4);
        _enoinit = .;
    } > RAM

    /* Strict linker assertions (Gate 3) */
    ASSERT(_etext <= ORIGIN(FLASH) + LENGTH(FLASH), "Application exceeds 240 KiB Flash region")
    ASSERT(_sidata + (_edata - _sdata) <= ORIGIN(FLASH) + LENGTH(FLASH), "Initialized .data load image exceeds 240 KiB Flash region")
    ASSERT(_sgolden >= ORIGIN(GOLDEN_CORE), "Golden Core starts below reserved Flash region")
    ASSERT(_egolden > _sgolden, "Golden Core section is empty")
    ASSERT(_egolden <= ORIGIN(GOLDEN_CORE) + LENGTH(GOLDEN_CORE), "Golden Core exceeds reserved 16 KiB Flash region")
    ASSERT(_sdata >= ORIGIN(RAM) && _edata >= _sdata, "Invalid .data RAM range")
    ASSERT(_sbss >= _edata && _ebss >= _sbss, ".data and .bss overlap in RAM")
    ASSERT(_ebss <= _snoinit, "BSS and retained no-init RAM overlap")
    ASSERT(_enoinit <= _sstack, "Retained no-init RAM overlaps reserved 8 KiB stack region")
    ASSERT(_ebss <= _sstack, "Static RAM overlaps reserved 8 KiB stack region")
    ASSERT(_Min_Stack_Size >= 0x2000, "Minimum stack reservation must be at least 8 KiB")
    ASSERT((_edata - _sdata) + (_ebss - _sbss) + _Min_Stack_Size <= LENGTH(RAM), "RAM + reserved stack exceeds 64 KiB")
}
