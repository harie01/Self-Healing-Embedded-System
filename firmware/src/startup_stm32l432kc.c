#include <stdint.h>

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
void SysTick_Handler(void) __attribute__((weak, alias("Default_Handler")));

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
    { .handler = Default_Handler }, /* NMI */
    { .handler = Default_Handler }, /* HardFault */
    { .handler = Default_Handler }, /* MemManage */
    { .handler = Default_Handler }, /* BusFault */
    { .handler = Default_Handler }, /* UsageFault */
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
    for (;;) {
    }
}
