#ifndef AEGIS_MB85RC64TA_H
#define AEGIS_MB85RC64TA_H

/* RAMXEED MB85RC64TA: 64-Kbit (8-KiB) I2C FeRAM, 7-bit address 0x50..0x57. */
#include "stm32l432_hal_if.h"

#define MB85RC64TA_TOTAL_BYTES 8192U
#define MB85RC64TA_DEFAULT_ADDRESS 0x50U
#define MB85RC64TA_SCRATCH_ADDRESS 0x1F00U /* reserved 8-byte reversible bus self-test */
#define MB85RC64TA_TIMEOUT_MS 20U
#define MB85RC64TA_WRITE_CHUNK 32U

typedef struct {
    const aegis_hw_ops_t *hw;
    uint8_t address_7bit;
} mb85rc64ta_t;

hw_status_t mb85rc64ta_init(mb85rc64ta_t *dev, const aegis_hw_ops_t *hw,
                            uint8_t address_7bit);
hw_status_t mb85rc64ta_read(mb85rc64ta_t *dev, uint16_t address,
                            uint8_t *out, size_t length);
hw_status_t mb85rc64ta_write(mb85rc64ta_t *dev, uint16_t address,
                             const uint8_t *data, size_t length);
/* ACK/read probe only; this part has no JEDEC-style RDID command. */
hw_status_t mb85rc64ta_probe(mb85rc64ta_t *dev);
/* Reversible read/write/read/restore test at the reserved scratch address. */
hw_status_t mb85rc64ta_self_test(mb85rc64ta_t *dev);

#endif
