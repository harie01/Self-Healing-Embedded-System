#include "mb85rc64ta.h"
#include <string.h>

static hw_status_t transfer(mb85rc64ta_t *dev, const uint8_t *tx, size_t tx_len,
                            uint8_t *rx, size_t rx_len) {
    if (dev == NULL || dev->hw == NULL || dev->hw->i2c_transfer == NULL) {
        return HW_ERR_UNSUPPORTED;
    }
    return dev->hw->i2c_transfer(dev->hw->ctx, dev->address_7bit,
                                 tx, tx_len, rx, rx_len, MB85RC64TA_TIMEOUT_MS);
}

hw_status_t mb85rc64ta_init(mb85rc64ta_t *dev, const aegis_hw_ops_t *hw,
                            uint8_t address_7bit) {
    if (dev == NULL || hw == NULL || hw->i2c_transfer == NULL ||
        address_7bit < 0x50U || address_7bit > 0x57U) {
        return HW_ERR_INVALID;
    }
    dev->hw = hw;
    dev->address_7bit = address_7bit;
    return HW_OK;
}

hw_status_t mb85rc64ta_read(mb85rc64ta_t *dev, uint16_t address,
                            uint8_t *out, size_t length) {
    uint8_t address_bytes[2];
    if (dev == NULL || out == NULL || length == 0U ||
        address >= MB85RC64TA_TOTAL_BYTES ||
        length > (size_t)(MB85RC64TA_TOTAL_BYTES - address)) {
        return HW_ERR_INVALID;
    }
    /* MB85RC64TA requires the upper three address bits to be zero. */
    address_bytes[0] = (uint8_t)((address >> 8U) & 0x1FU);
    address_bytes[1] = (uint8_t)(address & 0xFFU);
    return transfer(dev, address_bytes, sizeof(address_bytes), out, length);
}

hw_status_t mb85rc64ta_write(mb85rc64ta_t *dev, uint16_t address,
                             const uint8_t *data, size_t length) {
    uint8_t packet[2U + MB85RC64TA_WRITE_CHUNK];
    size_t offset = 0U;
    if (dev == NULL || data == NULL || length == 0U ||
        address >= MB85RC64TA_TOTAL_BYTES ||
        length > (size_t)(MB85RC64TA_TOTAL_BYTES - address)) {
        return HW_ERR_INVALID;
    }
    while (offset < length) {
        size_t chunk = length - offset;
        if (chunk > MB85RC64TA_WRITE_CHUNK) chunk = MB85RC64TA_WRITE_CHUNK;
        uint16_t current = (uint16_t)(address + (uint16_t)offset);
        packet[0] = (uint8_t)((current >> 8U) & 0x1FU);
        packet[1] = (uint8_t)(current & 0xFFU);
        memcpy(&packet[2], &data[offset], chunk);
        hw_status_t st = transfer(dev, packet, chunk + 2U, NULL, 0U);
        if (st != HW_OK) return st;
        offset += chunk;
    }
    return HW_OK;
}

hw_status_t mb85rc64ta_probe(mb85rc64ta_t *dev) {
    uint8_t scratch = 0U;
    return mb85rc64ta_read(dev, MB85RC64TA_SCRATCH_ADDRESS, &scratch, 1U);
}

/*
 * The MB85RC64TA has no JEDEC-style identity register. This bounded test
 * verifies the I2C write/read path without consuming or changing application
 * data: preserve the reserved scratch bytes, write a pattern, verify it,
 * restore the original bytes, and verify restoration.
 */
hw_status_t mb85rc64ta_self_test(mb85rc64ta_t *dev) {
    static const uint8_t pattern[8] = {
        0xA5U, 0x3CU, 0x96U, 0x69U, 0x5AU, 0xC3U, 0xF0U, 0x0FU
    };
    uint8_t original[sizeof(pattern)];
    uint8_t verify[sizeof(pattern)];

    hw_status_t st = mb85rc64ta_read(dev, MB85RC64TA_SCRATCH_ADDRESS,
                                     original, sizeof(original));
    if (st != HW_OK) return st;

    st = mb85rc64ta_write(dev, MB85RC64TA_SCRATCH_ADDRESS,
                          pattern, sizeof(pattern));
    if (st != HW_OK) {
        /* A failed transfer may have partially written; best-effort restore,
         * and preserve HW_ERR_BUS if the restore itself also fails. */
        hw_status_t restore_st = mb85rc64ta_write(dev, MB85RC64TA_SCRATCH_ADDRESS,
                                                  original, sizeof(original));
        return (restore_st != HW_OK) ? restore_st : st;
    }

    st = mb85rc64ta_read(dev, MB85RC64TA_SCRATCH_ADDRESS,
                         verify, sizeof(verify));
    if (st != HW_OK || memcmp(pattern, verify, sizeof(pattern)) != 0) {
        hw_status_t restore_st = mb85rc64ta_write(dev, MB85RC64TA_SCRATCH_ADDRESS,
                                                  original, sizeof(original));
        if (restore_st != HW_OK) return restore_st;
        return (st == HW_OK) ? HW_ERR_BUS : st;
    }

    st = mb85rc64ta_write(dev, MB85RC64TA_SCRATCH_ADDRESS,
                          original, sizeof(original));
    if (st != HW_OK) return st;

    st = mb85rc64ta_read(dev, MB85RC64TA_SCRATCH_ADDRESS,
                         verify, sizeof(verify));
    if (st != HW_OK) return st;
    return (memcmp(original, verify, sizeof(original)) == 0) ? HW_OK : HW_ERR_BUS;
}
