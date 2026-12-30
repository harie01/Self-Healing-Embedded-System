#include "w25q16rv.h"

static void cs_low(const w25q16_t *dev) {
    dev->hw->gpio_write(dev->hw->ctx, dev->cs_port, dev->cs_bit, false);
}

static void cs_high(const w25q16_t *dev) {
    dev->hw->gpio_write(dev->hw->ctx, dev->cs_port, dev->cs_bit, true);
}

hw_status_t w25q16_init(w25q16_t *dev, const aegis_hw_ops_t *hw, uint8_t cs_port, uint8_t cs_bit) {
    if (!dev || !hw || !hw->spi_transfer || !hw->gpio_write ||
        !hw->get_tick_ms || !hw->delay_ms) {
        return HW_ERR_INVALID;
    }
    dev->hw = hw;
    dev->cs_port = cs_port;
    dev->cs_bit = cs_bit;
    dev->page_prog_timeout_ms = 20U;      /* W25Q16RV tPP max = 2 ms; conservative timeout */
    dev->sector_erase_timeout_ms = 300U;  /* 240 ms datasheet max + 60 ms margin; below watchdog minimum */
    cs_high(dev);

    /* W25Q16RV specifies a 5 ms post-power-up write inhibit. The MCU may also
     * reset while a NOR erase/program operation continues independently.
     * Wait for BUSY to clear before cold-boot reads; the prototype only issues
     * 4 KiB erase/page-program operations, so 240 ms is the relevant maximum.
     * A device still busy after that limit is rejected, not read speculatively. */
    hw->delay_ms(hw->ctx, W25Q16_TPUW_MIN_MS);
    hw_status_t st = w25q16_wait_ready(dev, W25Q16_BOOT_BUSY_TIMEOUT_MS);
    if (st != HW_OK) return st;

    /* Reset only after BUSY/SUS-safe readiness; Winbond requires two separate
     * CS-framed instructions, 66h then 99h. Allow tRST >= 30 us. */
    uint8_t reset_cmd = W25Q16_CMD_ENABLE_RESET;
    cs_low(dev);
    st = hw->spi_transfer(hw->ctx, &reset_cmd, NULL, 1U);
    cs_high(dev);
    if (st != HW_OK) return st;
    reset_cmd = W25Q16_CMD_RESET_DEVICE;
    cs_low(dev);
    st = hw->spi_transfer(hw->ctx, &reset_cmd, NULL, 1U);
    cs_high(dev);
    if (st != HW_OK) return st;
    hw->delay_ms(hw->ctx, 1U); /* 1 ms > datasheet tRST(max) 30 us */
    st = w25q16_wait_ready(dev, W25Q16_BOOT_BUSY_TIMEOUT_MS);
    if (st != HW_OK) return st;

    uint8_t sr1 = 0U;
    st = w25q16_read_sr1(dev, &sr1);
    if (st != HW_OK) return st;
    if ((sr1 & W25Q16_SR1_BP_MASK) != 0U) {
        return HW_ERR_UNSUPPORTED; /* do not silently run with protected sectors */
    }
    return HW_OK;
}

bool w25q16_is_approved_jedec_id(const uint8_t id[3]) {
    if (!id) {
        return false;
    }
    return (id[0] == W25Q16_JEDEC_MFG &&
            id[1] == W25Q16_JEDEC_MEMTYPE &&
            id[2] == W25Q16_JEDEC_CAP);
}

hw_status_t w25q16_read_jedec_id(w25q16_t *dev, uint8_t out_id[3]) {
    uint8_t tx[4] = { W25Q16_CMD_JEDEC_ID, 0x00U, 0x00U, 0x00U };
    uint8_t rx[4] = { 0U, 0U, 0U, 0U };
    hw_status_t st;
    if (!dev || !out_id) {
        return HW_ERR_INVALID;
    }
    cs_low(dev);
    st = dev->hw->spi_transfer(dev->hw->ctx, tx, rx, sizeof(tx));
    cs_high(dev);
    if (st != HW_OK) {
        return st;
    }
    out_id[0] = rx[1];
    out_id[1] = rx[2];
    out_id[2] = rx[3];
    return HW_OK;
}

hw_status_t w25q16_read_sr1(w25q16_t *dev, uint8_t *out_sr1) {
    uint8_t tx[2] = { W25Q16_CMD_READ_SR1, 0x00U };
    uint8_t rx[2] = { 0U, 0U };
    hw_status_t st;
    if (!dev || !out_sr1) {
        return HW_ERR_INVALID;
    }
    cs_low(dev);
    st = dev->hw->spi_transfer(dev->hw->ctx, tx, rx, sizeof(tx));
    cs_high(dev);
    if (st != HW_OK) {
        return st;
    }
    *out_sr1 = rx[1];
    return HW_OK;
}

hw_status_t w25q16_wait_ready(w25q16_t *dev, uint32_t timeout_ms) {
    uint32_t start;
    uint8_t sr1 = 0U;
    hw_status_t st;
    if (!dev) {
        return HW_ERR_INVALID;
    }
    start = dev->hw->get_tick_ms(dev->hw->ctx);
    for (;;) {
        st = w25q16_read_sr1(dev, &sr1);
        if (st != HW_OK) {
            return st;
        }
        if ((sr1 & W25Q16_SR1_BUSY_MASK) == 0U) {
            return HW_OK;
        }
        /* Intentionally NO watchdog kick here: bounded deadline must expire cleanly. */
        if ((dev->hw->get_tick_ms(dev->hw->ctx) - start) >= timeout_ms) {
            return HW_ERR_TIMEOUT;
        }
    }
}

hw_status_t w25q16_write_enable(w25q16_t *dev) {
    uint8_t cmd = W25Q16_CMD_WRITE_ENABLE;
    uint8_t sr1 = 0U;
    hw_status_t st;
    if (!dev) {
        return HW_ERR_INVALID;
    }
    st = w25q16_wait_ready(dev, dev->sector_erase_timeout_ms);
    if (st != HW_OK) {
        return st;
    }
    cs_low(dev);
    st = dev->hw->spi_transfer(dev->hw->ctx, &cmd, NULL, 1U);
    cs_high(dev);
    if (st != HW_OK) {
        return st;
    }
    /* Verify WEL latch actually asserted */
    st = w25q16_read_sr1(dev, &sr1);
    if (st != HW_OK) {
        return st;
    }
    return ((sr1 & W25Q16_SR1_WEL_MASK) != 0U) ? HW_OK : HW_ERR_BUS;
}

hw_status_t w25q16_read(w25q16_t *dev, uint32_t addr, uint8_t *out_buf, size_t len) {
    uint8_t hdr[4];
    hw_status_t st;
    if (!dev || !out_buf || len == 0U) {
        return HW_ERR_INVALID;
    }
    if ((addr >= W25Q16_TOTAL_BYTES) || (len > (size_t)(W25Q16_TOTAL_BYTES - addr))) {
        return HW_ERR_INVALID;
    }
    st = w25q16_wait_ready(dev, dev->sector_erase_timeout_ms);
    if (st != HW_OK) {
        return st;
    }
    hdr[0] = W25Q16_CMD_READ_DATA;
    hdr[1] = (uint8_t)((addr >> 16) & 0xFFU);
    hdr[2] = (uint8_t)((addr >> 8) & 0xFFU);
    hdr[3] = (uint8_t)(addr & 0xFFU);

    cs_low(dev);
    st = dev->hw->spi_transfer(dev->hw->ctx, hdr, NULL, sizeof(hdr));
    if (st == HW_OK) {
        st = dev->hw->spi_transfer(dev->hw->ctx, NULL, out_buf, len);
    }
    cs_high(dev);
    return st;
}

hw_status_t w25q16_page_program(w25q16_t *dev, uint32_t addr, const uint8_t *data, size_t len) {
    uint8_t hdr[4];
    uint32_t page_offset;
    hw_status_t st;
    if (!dev || !data || len == 0U || len > W25Q16_PAGE_SIZE) {
        return HW_ERR_INVALID;
    }
    if ((addr >= W25Q16_TOTAL_BYTES) || (len > (size_t)(W25Q16_TOTAL_BYTES - addr))) {
        return HW_ERR_INVALID;
    }
    page_offset = addr & (W25Q16_PAGE_SIZE - 1U);
    if ((page_offset + (uint32_t)len) > W25Q16_PAGE_SIZE) {
        return HW_ERR_INVALID;
    }

    st = w25q16_write_enable(dev);
    if (st != HW_OK) {
        return st;
    }

    hdr[0] = W25Q16_CMD_PAGE_PROGRAM;
    hdr[1] = (uint8_t)((addr >> 16) & 0xFFU);
    hdr[2] = (uint8_t)((addr >> 8) & 0xFFU);
    hdr[3] = (uint8_t)(addr & 0xFFU);

    cs_low(dev);
    st = dev->hw->spi_transfer(dev->hw->ctx, hdr, NULL, sizeof(hdr));
    if (st == HW_OK) {
        st = dev->hw->spi_transfer(dev->hw->ctx, data, NULL, len);
    }
    cs_high(dev);
    if (st != HW_OK) {
        return st;
    }
    return w25q16_wait_ready(dev, dev->page_prog_timeout_ms);
}

hw_status_t w25q16_sector_erase(w25q16_t *dev, uint32_t sector_addr) {
    uint8_t hdr[4];
    hw_status_t st;
    if (!dev) {
        return HW_ERR_INVALID;
    }
    if ((sector_addr >= W25Q16_TOTAL_BYTES) || ((sector_addr & (W25Q16_SECTOR_SIZE - 1U)) != 0U)) {
        return HW_ERR_INVALID;
    }
    st = w25q16_write_enable(dev);
    if (st != HW_OK) {
        return st;
    }
    hdr[0] = W25Q16_CMD_SECTOR_ERASE;
    hdr[1] = (uint8_t)((sector_addr >> 16) & 0xFFU);
    hdr[2] = (uint8_t)((sector_addr >> 8) & 0xFFU);
    hdr[3] = (uint8_t)(sector_addr & 0xFFU);

    cs_low(dev);
    st = dev->hw->spi_transfer(dev->hw->ctx, hdr, NULL, sizeof(hdr));
    cs_high(dev);
    if (st != HW_OK) {
        return st;
    }
    return w25q16_wait_ready(dev, dev->sector_erase_timeout_ms);
}
