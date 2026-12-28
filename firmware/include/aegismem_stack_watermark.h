#ifndef AEGISMEM_STACK_WATERMARK_H
#define AEGISMEM_STACK_WATERMARK_H

#include <stdbool.h>
#include <stdint.h>

#define AEGIS_STACK_WATERMARK_RESERVED_BYTES 8192U
#define AEGIS_STACK_WATERMARK_MAX_BUDGET_BYTES \
    ((AEGIS_STACK_WATERMARK_RESERVED_BYTES * 80U) / 100U)

/*
 * Paints the unused part of the linker-reserved MSP stack after .data/.bss
 * initialization and before main(). Call sample() periodically from a safe
 * point in the main loop. The peak value is debugger-readable.
 *
 * This measures stack high-water usage on the target; host builds provide
 * inert stubs and must not be interpreted as a hardware measurement.
 */
extern volatile uint32_t aegis_stack_watermark_peak_used_bytes;
extern volatile uint32_t aegis_stack_watermark_initialized;
extern volatile uint32_t aegis_stack_watermark_overflow_detected;

void aegis_stack_watermark_init(void);
uint32_t aegis_stack_watermark_sample(void);
bool aegis_stack_watermark_within_budget(void);

#endif
