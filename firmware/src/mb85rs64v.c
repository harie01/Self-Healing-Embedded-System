#include "mb85rs64v.h"

static void cs_low(const mb85rs64v_t *dev) {
    dev->hw->gpio_write(dev->hw->ctx, dev->cs_port, dev->cs_bit, false);
}

static void cs_high(const mb85rs64v_t *dev) {
    dev->hw->gpio_write(dev->hw->ctx, dev->cs_port, dev->cs_bit, true);
}

hw_status_t mb85rs64v_init(mb85rs64v_t *dev, const aegis_hw_ops_t *hw, uint8_t cs_port, uint8_t cs_bit) {
    if (!dev || !hw || !hw->spi_transfer || !hw->gpio_write) {
        return HW_ERR_INVALID;
    }
    dev->hw = hw;
    dev->cs_port = cs_port;
    dev->cs_bit = cs_bit;
    cs_high(dev);
    uint8_t status = 0U;
    hw_status_t st = mb85rs64v_read_status(dev, &status);
    if (st != HW_OK) return st;
    if ((status & MB85RS64V_SR_BP_MASK) != 0U) {
        return HW_ERR_UNSUPPORTED; /* fail closed if any FRAM array region is protected */
    }
    return HW_OK;
}

hw_status_t mb85rs64v_read_id(mb85rs64v_t *dev, uint8_t out_id[4]) {
    uint8_t tx[5] = { MB85RS64V_CMD_RDID, 0U, 0U, 0U, 0U };
    uint8_t rx[5] = { 0U, 0U, 0U, 0U, 0U };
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
    out_id[3] = rx[4];
    return HW_OK;
}

hw_status_t mb85rs64v_read_status(mb85rs64v_t *dev, uint8_t *out_status) {
    uint8_t tx[2] = { MB85RS64V_CMD_RDSR, 0U };
    uint8_t rx[2] = { 0U, 0U };
    if (dev == NULL || out_status == NULL) return HW_ERR_INVALID;
    cs_low(dev);
    hw_status_t st = dev->hw->spi_transfer(dev->hw->ctx, tx, rx, sizeof(tx));
    cs_high(dev);
    if (st == HW_OK) *out_status = rx[1];
    return st;
}

bool mb85rs64v_is_supported_id(const uint8_t id[4]) {
    if (!id || id[0] != MB85RS64V_ID_BYTE0 || id[1] != MB85RS64V_ID_BYTE1) {
        return false;
    }
    return ((id[2] == MB85RS64V_ID_BYTE2 && id[3] == MB85RS64V_ID_BYTE3) ||
            (id[2] == MB85RS64T_ID_BYTE2 && id[3] == MB85RS64T_ID_BYTE3));
}

hw_status_t mb85rs64v_write_enable(mb85rs64v_t *dev) {
    uint8_t cmd = MB85RS64V_CMD_WREN;
    hw_status_t st;
    if (!dev) {
        return HW_ERR_INVALID;
    }
    cs_low(dev);
    st = dev->hw->spi_transfer(dev->hw->ctx, &cmd, NULL, 1U);
    cs_high(dev);
    if (st != HW_OK) return st;
    uint8_t status = 0U;
    st = mb85rs64v_read_status(dev, &status);
    if (st != HW_OK) return st;
    return ((status & MB85RS64V_SR_WEL_MASK) != 0U) ? HW_OK : HW_ERR_BUS;
}

hw_status_t mb85rs64v_read(mb85rs64v_t *dev, uint16_t addr, uint8_t *out_buf, size_t len) {
    uint8_t hdr[3];
    hw_status_t st;
    if (!dev || !out_buf || len == 0U) {
        return HW_ERR_INVALID;
    }
    if ((addr >= MB85RS64V_TOTAL_BYTES) || (len > (size_t)(MB85RS64V_TOTAL_BYTES - addr))) {
        return HW_ERR_INVALID;
    }
    hdr[0] = MB85RS64V_CMD_READ;
    hdr[1] = (uint8_t)((addr >> 8) & 0x1FU);
    hdr[2] = (uint8_t)(addr & 0xFFU);

    cs_low(dev);
    st = dev->hw->spi_transfer(dev->hw->ctx, hdr, NULL, sizeof(hdr));
    if (st == HW_OK) {
        st = dev->hw->spi_transfer(dev->hw->ctx, NULL, out_buf, len);
    }
    cs_high(dev);
    return st;
}

hw_status_t mb85rs64v_write(mb85rs64v_t *dev, uint16_t addr, const uint8_t *data, size_t len) {
    uint8_t hdr[3];
    hw_status_t st;
    if (!dev || !data || len == 0U) {
        return HW_ERR_INVALID;
    }
    if ((addr >= MB85RS64V_TOTAL_BYTES) || (len > (size_t)(MB85RS64V_TOTAL_BYTES - addr))) {
        return HW_ERR_INVALID;
    }
    st = mb85rs64v_write_enable(dev);
    if (st != HW_OK) {
        return st;
    }
    hdr[0] = MB85RS64V_CMD_WRITE;
    hdr[1] = (uint8_t)((addr >> 8) & 0x1FU);
    hdr[2] = (uint8_t)(addr & 0xFFU);

    cs_low(dev);
    st = dev->hw->spi_transfer(dev->hw->ctx, hdr, NULL, sizeof(hdr));
    if (st == HW_OK) {
        st = dev->hw->spi_transfer(dev->hw->ctx, data, NULL, len);
    }
    cs_high(dev);
    uint8_t disable_cmd = MB85RS64V_CMD_WRDI;
    cs_low(dev);
    hw_status_t disable_st = dev->hw->spi_transfer(dev->hw->ctx, &disable_cmd, NULL, 1U);
    cs_high(dev);
    return (st != HW_OK) ? st : disable_st;
}
