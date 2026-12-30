#ifndef AEGIS_W25Q16RV_H
#define AEGIS_W25Q16RV_H

/*
 * 16-Mbit / 2-MiB Winbond SPI NOR command driver (W25Q16RV DTR standard-SPI command subset).
 *
 * NOTE: Watchdog servicing is deliberately NOT performed inside driver polling loops.
 * Only the top-level health supervisor may toggle WDI after a complete healthy cycle.
 *
 * DEVICE COMPATIBILITY: Rev B2-J selects Winbond W25Q16RVCNJM (RV family). The implemented standard-SPI command subset and JEDEC identity are documented for W25Q16RV. Verify
 * purchased top-marking, exact datasheet revision and electrical limits before use:
 *   expected JEDEC ID: 0xEF 0x70 0x15 (EF 70 15)
 *
 */

#include "stm32l432_hal_if.h"

#define W25Q16_TOTAL_BYTES        (2U * 1024U * 1024U)
#define W25Q16_PAGE_SIZE          256U
#define W25Q16_SECTOR_SIZE        4096U
#define W25Q16_NUM_SECTORS        (W25Q16_TOTAL_BYTES / W25Q16_SECTOR_SIZE)

#define W25Q16_CMD_WRITE_ENABLE   0x06U
#define W25Q16_CMD_WRITE_DISABLE  0x04U
#define W25Q16_CMD_READ_SR1       0x05U
#define W25Q16_CMD_READ_DATA      0x03U
#define W25Q16_CMD_PAGE_PROGRAM   0x02U
#define W25Q16_CMD_SECTOR_ERASE   0x20U
#define W25Q16_CMD_JEDEC_ID       0x9FU
#define W25Q16_CMD_ENABLE_RESET   0x66U
#define W25Q16_CMD_RESET_DEVICE   0x99U

#define W25Q16_SR1_BUSY_MASK      0x01U
#define W25Q16_SR1_WEL_MASK       0x02U
#define W25Q16_SR1_BP_MASK        0x1CU /* BP2:BP0; any set bit protects part of array */

#define W25Q16_JEDEC_MFG          0xEFU
#define W25Q16_JEDEC_MEMTYPE      0x70U /* W25Q16RV_DTR M-option: W25Q16RVCNJM */
#define W25Q16_JEDEC_CAP          0x15U

/* Selected MPN: W25Q16RVCNJM (RV DTR variant). This driver deliberately
 * uses standard 1-1-1 SPI instructions only; DTR/dual/quad modes are disabled. */
#define W25Q16_TPUW_MIN_MS          5U
#define W25Q16_BOOT_BUSY_TIMEOUT_MS 240U

typedef struct {
    const aegis_hw_ops_t *hw;
    uint8_t cs_port;
    uint8_t cs_bit;
    uint32_t page_prog_timeout_ms;
    uint32_t sector_erase_timeout_ms;
} w25q16_t;

hw_status_t w25q16_init(w25q16_t *dev, const aegis_hw_ops_t *hw, uint8_t cs_port, uint8_t cs_bit);
bool        w25q16_is_approved_jedec_id(const uint8_t id[3]);
hw_status_t w25q16_read_jedec_id(w25q16_t *dev, uint8_t out_id[3]);
hw_status_t w25q16_read_sr1(w25q16_t *dev, uint8_t *out_sr1);
hw_status_t w25q16_wait_ready(w25q16_t *dev, uint32_t timeout_ms);
hw_status_t w25q16_write_enable(w25q16_t *dev);
hw_status_t w25q16_read(w25q16_t *dev, uint32_t addr, uint8_t *out_buf, size_t len);
hw_status_t w25q16_page_program(w25q16_t *dev, uint32_t addr, const uint8_t *data, size_t len);
hw_status_t w25q16_sector_erase(w25q16_t *dev, uint32_t sector_addr);

#endif /* AEGIS_W25Q16RV_H */
