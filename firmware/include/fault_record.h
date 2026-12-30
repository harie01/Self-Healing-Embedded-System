#ifndef AEGIS_FAULT_RECORD_H
#define AEGIS_FAULT_RECORD_H

#include <stdbool.h>
#include <stdint.h>

#define AEGIS_FAULT_RECORD_MAGIC 0x4641554CUL

typedef struct {
    uint32_t magic;
    uint32_t magic_inverse;
    uint32_t occurrence_count;
    uint32_t exception_number;
    uint32_t cfsr;
    uint32_t hfsr;
    uint32_t dfsr;
    uint32_t afsr;
    uint32_t mmfar;
    uint32_t bfar;
} aegis_fault_record_t;

extern volatile aegis_fault_record_t g_aegis_fault_record;
bool aegis_fault_record_valid(void);
void aegis_fault_record_clear(void);

#endif
