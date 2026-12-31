#ifndef AEGIS_MB85RS64V_H
#define AEGIS_MB85RS64V_H

/*
 * F-03: RAMXEED MB85RS64V / MB85RS64T (64-Kbit / 8-KiB) SPI FRAM driver.
 * Both supported variants share the same capacity, commands and address layout.
 *   - Total capacity : 8,192 bytes (8 KiB), 13-bit addressing (0x0000..0x1FFF)
 *   - Write latency  : zero wait-state (no erase required)
 *   - MB85RS64V RDID : 0x04 0x7F 0x03 0x02 (legacy / NRND)
 *   - MB85RS64T RDID : 0x04 0x7F 0x23 0x03 (preferred active part)
 */

#include "stm32l432_hal_if.h"

#define MB85RS64V_TOTAL_BYTES      8192U
#define MB85RS64V_CMD_WREN         0x06U
#define MB85RS64V_CMD_WRDI         0x04U
#define MB85RS64V_CMD_RDSR         0x05U
#define MB85RS64V_CMD_WRSR         0x01U
#define MB85RS64V_CMD_READ         0x03U
#define MB85RS64V_CMD_WRITE        0x02U
#define MB85RS64V_CMD_RDID         0x9FU

#define MB85RS64V_ID_BYTE0         0x04U
#define MB85RS64V_ID_BYTE1         0x7FU
#define MB85RS64V_ID_BYTE2         0x03U
#define MB85RS64V_ID_BYTE3         0x02U
#define MB85RS64T_ID_BYTE2         0x23U
#define MB85RS64T_ID_BYTE3         0x03U

#define MB85RS64V_SR_WEL_MASK      0x02U
#define MB85RS64V_SR_BP_MASK       0x0CU /* BP1:BP0; any set bit protects array region */

typedef struct {
    const aegis_hw_ops_t *hw;
    uint8_t cs_port;
    uint8_t cs_bit;
    bool use_spi3;
} mb85rs64v_t;

hw_status_t mb85rs64v_init(mb85rs64v_t *dev, const aegis_hw_ops_t *hw, uint8_t cs_port, uint8_t cs_bit);
hw_status_t mb85rs64v_init_bus(mb85rs64v_t *dev, const aegis_hw_ops_t *hw,
                               uint8_t cs_port, uint8_t cs_bit, bool use_spi3);
hw_status_t mb85rs64v_read_id(mb85rs64v_t *dev, uint8_t out_id[4]);
hw_status_t mb85rs64v_read_status(mb85rs64v_t *dev, uint8_t *out_status);
bool mb85rs64v_is_supported_id(const uint8_t id[4]);
hw_status_t mb85rs64v_write_enable(mb85rs64v_t *dev);
hw_status_t mb85rs64v_read(mb85rs64v_t *dev, uint16_t addr, uint8_t *out_buf, size_t len);
hw_status_t mb85rs64v_write(mb85rs64v_t *dev, uint16_t addr, const uint8_t *data, size_t len);

#endif /* AEGIS_MB85RS64V_H */
