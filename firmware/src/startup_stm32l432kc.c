#include <stdint.h>
#include "fault_record.h"

#define SCB_CFSR  (*(volatile uint32_t *)0xE000ED28UL)
#define SCB_HFSR  (*(volatile uint32_t *)0xE000ED2CUL)
#define SCB_DFSR  (*(volatile uint32_t *)0xE000ED30UL)
#define SCB_MMFAR (*(volatile uint32_t *)0xE000ED34UL)
#define SCB_BFAR  (*(volatile uint32_t *)0xE000ED38UL)
#define SCB_AFSR  (*(volatile uint32_t *)0xE000ED3CUL)
#define SCB_AIRCR (*(volatile uint32_t *)0xE000ED0CUL)

extern uint32_t _estack;
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

extern int main(void);
extern void aegis_stack_watermark_init(void);

void Reset_Handler(void);
void Default_Handler(void);
void NMI_Handler(void);
void HardFault_Handler(void);
void MemManage_Handler(void);
void BusFault_Handler(void);
void UsageFault_Handler(void);
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));

__attribute__((section(".noinit"), used))
volatile aegis_fault_record_t g_aegis_fault_record;

bool aegis_fault_record_valid(void) {
    return g_aegis_fault_record.magic == AEGIS_FAULT_RECORD_MAGIC &&
           g_aegis_fault_record.magic_inverse == ~AEGIS_FAULT_RECORD_MAGIC;
}

void aegis_fault_record_clear(void) {
    g_aegis_fault_record.magic = 0U;
    g_aegis_fault_record.magic_inverse = 0U;
}

static void aegis_fault_capture_and_reset(uint32_t exception_number) {
    uint32_t count = 1U;
    if (aegis_fault_record_valid() && g_aegis_fault_record.occurrence_count < UINT32_MAX) {
        count = g_aegis_fault_record.occurrence_count + 1U;
    }
    g_aegis_fault_record.magic = 0U;
    g_aegis_fault_record.magic_inverse = 0U;
    g_aegis_fault_record.occurrence_count = count;
    g_aegis_fault_record.exception_number = exception_number;
    g_aegis_fault_record.cfsr = SCB_CFSR;
    g_aegis_fault_record.hfsr = SCB_HFSR;
    g_aegis_fault_record.dfsr = SCB_DFSR;
    g_aegis_fault_record.afsr = SCB_AFSR;
    g_aegis_fault_record.mmfar = SCB_MMFAR;
    g_aegis_fault_record.bfar = SCB_BFAR;
    __asm volatile("dsb" ::: "memory");
    g_aegis_fault_record.magic_inverse = ~AEGIS_FAULT_RECORD_MAGIC;
    g_aegis_fault_record.magic = AEGIS_FAULT_RECORD_MAGIC;
    __asm volatile("dsb" ::: "memory");
    SCB_AIRCR = (0x5FAUL << 16) | (1UL << 2); /* SYSRESETREQ */
    __asm volatile("dsb" ::: "memory");
    for (;;) { __asm volatile("wfi"); }
}

void NMI_Handler(void)        { aegis_fault_capture_and_reset(2U); }
void HardFault_Handler(void)  { aegis_fault_capture_and_reset(3U); }
void MemManage_Handler(void)  { aegis_fault_capture_and_reset(4U); }
void BusFault_Handler(void)   { aegis_fault_capture_and_reset(5U); }
void UsageFault_Handler(void) { aegis_fault_capture_and_reset(6U); }

/*
 * Proper ARM Cortex-M4 vector table entry:
 * Entry 0 is an initial MSP stack address (uint32_t*), NOT a function pointer.
 */
typedef union {
    uint32_t *stack_ptr;
    void (*handler)(void);
} aegis_vector_entry_t;

__attribute__((section(".isr_vector")))
const aegis_vector_entry_t g_pfnVectors[] = {
    { .stack_ptr = &_estack },
    { .handler = Reset_Handler },
    { .handler = NMI_Handler },        /* NMI */
    { .handler = HardFault_Handler },  /* HardFault */
    { .handler = MemManage_Handler },  /* MemManage */
    { .handler = BusFault_Handler },   /* BusFault */
    { .handler = UsageFault_Handler }, /* UsageFault */
    { .stack_ptr = 0 },
    { .stack_ptr = 0 },
    { .stack_ptr = 0 },
    { .stack_ptr = 0 },
    { .handler = Default_Handler }, /* SVCall */
    { .handler = Default_Handler }, /* DebugMon */
    { .stack_ptr = 0 },
    { .handler = Default_Handler }, /* PendSV */
    { .handler = SysTick_Handler }
};

void Reset_Handler(void) {
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;
    while (dst < &_edata) {
        *dst++ = *src++;
    }
    dst = &_sbss;
    while (dst < &_ebss) {
        *dst++ = 0U;
    }
    aegis_stack_watermark_init();
    (void)main();
    for (;;) {
    }
}

void Default_Handler(void) {
    aegis_fault_capture_and_reset(0xFFFFFFFFUL);
}
