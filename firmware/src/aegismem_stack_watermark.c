#include "aegismem_stack_watermark.h"

#define AEGIS_STACK_WATERMARK_PATTERN 0xA5C39E71UL
#define AEGIS_STACK_WATERMARK_GUARD_BYTES 32U

volatile uint32_t aegis_stack_watermark_peak_used_bytes = 0U;
volatile uint32_t aegis_stack_watermark_initialized = 0U;
volatile uint32_t aegis_stack_watermark_overflow_detected = 0U;

#if defined(__arm__) || defined(__thumb__)

extern uint32_t _sstack;
extern uint32_t _estack;

static volatile uint32_t *g_stack_low;
static volatile uint32_t *g_stack_high;

void aegis_stack_watermark_init(void)
{
    uint32_t msp;
    uintptr_t low;
    uintptr_t high;
    uintptr_t paint_end;
    uintptr_t address;

    __asm volatile ("mrs %0, msp" : "=r" (msp));

    low = (uintptr_t)&_sstack;
    high = (uintptr_t)&_estack;
    paint_end = (uintptr_t)msp;
    paint_end &= ~(uintptr_t)3U;

    if ((high <= low) ||
        (paint_end <= (low + AEGIS_STACK_WATERMARK_GUARD_BYTES)) ||
        (paint_end > high)) {
        aegis_stack_watermark_initialized = 0U;
        return;
    }

    /*
     * Leave a guard below the live MSP. The active Reset_Handler frame and
     * this function's own frame are above MSP and are deliberately not
     * overwritten. Their bytes count as baseline stack usage.
     */
    paint_end -= AEGIS_STACK_WATERMARK_GUARD_BYTES;
    for (address = low; address < paint_end; address += sizeof(uint32_t)) {
        *((volatile uint32_t *)address) = AEGIS_STACK_WATERMARK_PATTERN;
    }

    g_stack_low = (volatile uint32_t *)low;
    g_stack_high = (volatile uint32_t *)high;
    aegis_stack_watermark_peak_used_bytes = (uint32_t)(high - paint_end);
    aegis_stack_watermark_overflow_detected = 0U;
    aegis_stack_watermark_initialized = 1U;
}

uint32_t aegis_stack_watermark_sample(void)
{
    volatile uint32_t *cursor;
    uintptr_t used;

    if (aegis_stack_watermark_initialized == 0U) {
        return 0U;
    }

    cursor = g_stack_low;
    while ((cursor < g_stack_high) &&
           (*cursor == AEGIS_STACK_WATERMARK_PATTERN)) {
        ++cursor;
    }

    if (cursor == g_stack_low) {
        aegis_stack_watermark_overflow_detected = 1U;
        aegis_stack_watermark_peak_used_bytes =
            AEGIS_STACK_WATERMARK_RESERVED_BYTES;
        return AEGIS_STACK_WATERMARK_RESERVED_BYTES;
    }

    used = (uintptr_t)g_stack_high - (uintptr_t)cursor;
    if (used > AEGIS_STACK_WATERMARK_RESERVED_BYTES) {
        used = AEGIS_STACK_WATERMARK_RESERVED_BYTES;
        aegis_stack_watermark_overflow_detected = 1U;
    }

    if ((uint32_t)used > aegis_stack_watermark_peak_used_bytes) {
        aegis_stack_watermark_peak_used_bytes = (uint32_t)used;
    }

    return (uint32_t)used;
}

bool aegis_stack_watermark_within_budget(void)
{
    if ((aegis_stack_watermark_initialized == 0U) ||
        (aegis_stack_watermark_overflow_detected != 0U)) {
        return false;
    }

    return aegis_stack_watermark_peak_used_bytes <=
           AEGIS_STACK_WATERMARK_MAX_BUDGET_BYTES;
}

#else

void aegis_stack_watermark_init(void)
{
    aegis_stack_watermark_peak_used_bytes = 0U;
    aegis_stack_watermark_initialized = 0U;
    aegis_stack_watermark_overflow_detected = 0U;
}

uint32_t aegis_stack_watermark_sample(void)
{
    return 0U;
}

bool aegis_stack_watermark_within_budget(void)
{
    return false;
}

#endif
