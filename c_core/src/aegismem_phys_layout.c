#include "aegismem_phys_layout.h"
#include "aegismem_ecc.h"
#include <string.h>

static bool check_power_cut(aegis_phys_nvm_t *nvm) {
    if (nvm->power_cut_countdown > 0) {
        nvm->power_cut_countdown--;
        if (nvm->power_cut_countdown == 0) {
            nvm->power_cuts_triggered++;
            return true;
        }
    }
    return false;
}

void aegis_phys_nvm_init(aegis_phys_nvm_t *nvm) {
    if (!nvm) {
        return;
    }
    memset(nvm, 0, sizeof(*nvm));
    memset(nvm->nor, 0xFF, sizeof(nvm->nor));
    nvm->golden_locked = true;
}

void aegis_phys_nvm_set_watchdog_cb(aegis_phys_nvm_t *nvm, void (*cb)(void *ctx), void *ctx) {
    if (!nvm) {
        return;
    }
    nvm->watchdog_cb = cb;
    nvm->watchdog_ctx = ctx;
}

void aegis_phys_nvm_arm_power_cut(aegis_phys_nvm_t *nvm, int32_t ops_until_cut) {
    if (!nvm) {
        return;
    }
    nvm->power_cut_countdown = ops_until_cut;
}

aegis_phys_err_t aegis_phys_nor_read(const aegis_phys_nvm_t *nvm, uint32_t addr, uint8_t *out, size_t len) {
    if (!nvm || !out || len == 0U) {
        return PHYS_ERR_RANGE;
    }
    if ((addr >= AEGIS_PHYS_NOR_BYTES) || (len > (size_t)(AEGIS_PHYS_NOR_BYTES - addr))) {
        return PHYS_ERR_RANGE;
    }
    memcpy(out, &nvm->nor[addr], len);
    return PHYS_OK;
}

aegis_phys_err_t aegis_phys_nor_erase_sector(aegis_phys_nvm_t *nvm, uint32_t sector_addr) {
    if (!nvm || sector_addr >= AEGIS_PHYS_NOR_BYTES) {
        return PHYS_ERR_RANGE;
    }
    if ((sector_addr & (AEGIS_PHYS_SECTOR_SIZE - 1U)) != 0U) {
        return PHYS_ERR_SECTOR_ALIGN;
    }
    if (sector_addr == 0U && nvm->golden_locked) {
        return PHYS_ERR_GOLDEN_PROTECTED;
    }
    if (nvm->watchdog_cb) {
        nvm->watchdog_cb(nvm->watchdog_ctx);
        nvm->watchdog_kicks++;
    }
    if (check_power_cut(nvm)) {
        /* Model torn erase: only half the sector returns to 0xFF */
        memset(&nvm->nor[sector_addr], 0xFF, AEGIS_PHYS_SECTOR_SIZE / 2U);
        return PHYS_ERR_POWER_CUT;
    }
    memset(&nvm->nor[sector_addr], 0xFF, AEGIS_PHYS_SECTOR_SIZE);
    nvm->sector_erases++;
    return PHYS_OK;
}

aegis_phys_err_t aegis_phys_nor_program_page(aegis_phys_nvm_t *nvm, uint32_t addr, const uint8_t *data, size_t len) {
    size_t i;
    uint32_t page_off;
    if (!nvm || !data || len == 0U || len > AEGIS_PHYS_PAGE_SIZE) {
        return PHYS_ERR_RANGE;
    }
    if ((addr >= AEGIS_PHYS_NOR_BYTES) || (len > (size_t)(AEGIS_PHYS_NOR_BYTES - addr))) {
        return PHYS_ERR_RANGE;
    }
    page_off = addr & (AEGIS_PHYS_PAGE_SIZE - 1U);
    if ((page_off + (uint32_t)len) > AEGIS_PHYS_PAGE_SIZE) {
        return PHYS_ERR_PAGE_BOUNDARY;
    }
    if ((addr < AEGIS_PHYS_SECTOR_SIZE) && nvm->golden_locked) {
        return PHYS_ERR_GOLDEN_PROTECTED;
    }
    /* Strict NOR physics: reject any 0 -> 1 bit transition */
    for (i = 0U; i < len; i++) {
        if ((data[i] & (uint8_t)(~nvm->nor[addr + i])) != 0U) {
            return PHYS_ERR_ZERO_TO_ONE;
        }
    }
    if (check_power_cut(nvm)) {
        size_t partial = len / 2U;
        for (i = 0U; i < partial; i++) {
            nvm->nor[addr + i] &= data[i];
        }
        return PHYS_ERR_POWER_CUT;
    }
    for (i = 0U; i < len; i++) {
        nvm->nor[addr + i] &= data[i];
    }
    nvm->page_programs++;
    return PHYS_OK;
}

aegis_phys_err_t aegis_phys_write_record(aegis_phys_nvm_t *nvm, uint8_t sector_id,
                                         const uint8_t payload[AEGIS_BLOCK_PAYLOAD_BYTES],
                                         uint32_t *out_crc32c) {
    uint32_t addr;
    uint32_t crc;
    uint8_t tail[4];
    aegis_phys_err_t err;

    if (!nvm || !payload || sector_id >= AEGIS_PHYS_NUM_SECTORS) {
        return PHYS_ERR_RANGE;
    }
    addr = (uint32_t)sector_id * AEGIS_PHYS_SECTOR_SIZE;
    crc = aegis_crc32c(payload, AEGIS_BLOCK_PAYLOAD_BYTES);
    tail[0] = (uint8_t)(crc & 0xFFU);
    tail[1] = (uint8_t)((crc >> 8) & 0xFFU);
    tail[2] = (uint8_t)((crc >> 16) & 0xFFU);
    tail[3] = (uint8_t)((crc >> 24) & 0xFFU);

    err = aegis_phys_nor_erase_sector(nvm, addr);
    if (err != PHYS_OK) {
        return err;
    }
    /* Page 0: 256-byte payload */
    err = aegis_phys_nor_program_page(nvm, addr, payload, AEGIS_PHYS_PAGE_SIZE);
    if (err != PHYS_OK) {
        return err;
    }
    /* Page 1: 4-byte CRC32C */
    err = aegis_phys_nor_program_page(nvm, addr + AEGIS_PHYS_PAGE_SIZE, tail, sizeof(tail));
    if (err != PHYS_OK) {
        return err;
    }
    if (out_crc32c) {
        *out_crc32c = crc;
    }
    return PHYS_OK;
}

aegis_phys_err_t aegis_phys_verify_record(const aegis_phys_nvm_t *nvm, uint8_t sector_id,
                                          uint8_t out_payload[AEGIS_BLOCK_PAYLOAD_BYTES],
                                          uint32_t *out_crc32c) {
    uint8_t buf[AEGIS_BLOCK_PAYLOAD_BYTES];
    uint8_t tail[4];
    uint32_t addr;
    uint32_t stored_crc;
    uint32_t calc_crc;
    aegis_phys_err_t err;

    if (!nvm || sector_id >= AEGIS_PHYS_NUM_SECTORS) {
        return PHYS_ERR_RANGE;
    }
    addr = (uint32_t)sector_id * AEGIS_PHYS_SECTOR_SIZE;
    err = aegis_phys_nor_read(nvm, addr, buf, sizeof(buf));
    if (err != PHYS_OK) {
        return err;
    }
    err = aegis_phys_nor_read(nvm, addr + AEGIS_PHYS_PAGE_SIZE, tail, sizeof(tail));
    if (err != PHYS_OK) {
        return err;
    }
    stored_crc = ((uint32_t)tail[0]) |
                 ((uint32_t)tail[1] << 8) |
                 ((uint32_t)tail[2] << 16) |
                 ((uint32_t)tail[3] << 24);
    calc_crc = aegis_crc32c(buf, sizeof(buf));
    if (stored_crc != calc_crc) {
        return PHYS_ERR_CRC_MISMATCH;
    }
    if (out_payload) {
        memcpy(out_payload, buf, sizeof(buf));
    }
    if (out_crc32c) {
        *out_crc32c = calc_crc;
    }
    return PHYS_OK;
}

aegis_phys_err_t aegis_phys_relocate_record(aegis_phys_nvm_t *nvm, uint8_t src_sector, uint8_t dst_sector) {
    uint8_t payload[AEGIS_BLOCK_PAYLOAD_BYTES];
    uint32_t src_crc = 0U;
    uint32_t dst_crc = 0U;
    aegis_phys_err_t err;

    if (!nvm || src_sector == dst_sector ||
        src_sector >= AEGIS_PHYS_NUM_SECTORS || dst_sector >= AEGIS_PHYS_NUM_SECTORS) {
        return PHYS_ERR_RANGE;
    }
    err = aegis_phys_verify_record(nvm, src_sector, payload, &src_crc);
    if (err != PHYS_OK) {
        return err;
    }
    err = aegis_phys_write_record(nvm, dst_sector, payload, &dst_crc);
    if (err != PHYS_OK) {
        return err;
    }
    err = aegis_phys_verify_record(nvm, dst_sector, NULL, &dst_crc);
    if (err != PHYS_OK) {
        return err;
    }
    return (src_crc == dst_crc) ? PHYS_OK : PHYS_ERR_CRC_MISMATCH;
}

aegis_phys_err_t aegis_phys_fram_read(const aegis_phys_nvm_t *nvm, uint16_t addr, uint8_t *out, size_t len) {
    if (!nvm || !out || len == 0U) {
        return PHYS_ERR_RANGE;
    }
    if ((addr >= AEGIS_PHYS_FRAM_BYTES) || (len > (size_t)(AEGIS_PHYS_FRAM_BYTES - addr))) {
        return PHYS_ERR_RANGE;
    }
    memcpy(out, &nvm->fram[addr], len);
    return PHYS_OK;
}

aegis_phys_err_t aegis_phys_fram_write(aegis_phys_nvm_t *nvm, uint16_t addr, const uint8_t *data, size_t len) {
    if (!nvm || !data || len == 0U) {
        return PHYS_ERR_RANGE;
    }
    if ((addr >= AEGIS_PHYS_FRAM_BYTES) || (len > (size_t)(AEGIS_PHYS_FRAM_BYTES - addr))) {
        return PHYS_ERR_RANGE;
    }
    if (check_power_cut(nvm)) {
        size_t partial = len / 2U;
        memcpy(&nvm->fram[addr], data, partial);
        return PHYS_ERR_POWER_CUT;
    }
    memcpy(&nvm->fram[addr], data, len);
    return PHYS_OK;
}
