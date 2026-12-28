#include "aegismem_phys_hal.h"
#include <string.h>

static aegis_err_t map_hw_err(hw_status_t st) {
    switch (st) {
        case HW_OK:          return AEGIS_OK;
        case HW_ERR_TIMEOUT: return AEGIS_ERR_TIMEOUT;
        case HW_ERR_INVALID: return AEGIS_ERR_INVALID_ARG;
        case HW_ERR_BUS:     return AEGIS_ERR_BUS_ERROR;
        default:             return AEGIS_ERR_WRITE_VERIFY_FAIL;
    }
}

static void serialize_record(const aegis_ecc_word_t *words, uint32_t crc,
                             uint8_t out_buf[AEGIS_BLOCK_RECORD_BYTES]) {
    size_t i;
    size_t off = 0U;
    for (i = 0U; i < AEGIS_BLOCK_WORDS; i++) {
        uint64_t w = words[i].data;
        size_t b;
        for (b = 0U; b < 8U; b++) {
            out_buf[off++] = (uint8_t)((w >> (b * 8U)) & 0xFFU);
        }
    }
    for (i = 0U; i < AEGIS_BLOCK_WORDS; i++) {
        out_buf[off++] = words[i].ecc;
    }
    out_buf[off++] = (uint8_t)(crc & 0xFFU);
    out_buf[off++] = (uint8_t)((crc >> 8) & 0xFFU);
    out_buf[off++] = (uint8_t)((crc >> 16) & 0xFFU);
    out_buf[off++] = (uint8_t)((crc >> 24) & 0xFFU);
}

static void deserialize_record(const uint8_t in_buf[AEGIS_BLOCK_RECORD_BYTES],
                               aegis_ecc_word_t *out_words, uint32_t *out_crc) {
    size_t i;
    size_t off = 0U;
    for (i = 0U; i < AEGIS_BLOCK_WORDS; i++) {
        uint64_t w = 0ULL;
        size_t b;
        for (b = 0U; b < 8U; b++) {
            w |= ((uint64_t)in_buf[off++]) << (b * 8U);
        }
        out_words[i].data = w;
    }
    for (i = 0U; i < AEGIS_BLOCK_WORDS; i++) {
        out_words[i].ecc = in_buf[off++];
    }
    *out_crc = ((uint32_t)in_buf[off]) |
               ((uint32_t)in_buf[off + 1U] << 8) |
               ((uint32_t)in_buf[off + 2U] << 16) |
               ((uint32_t)in_buf[off + 3U] << 24);
}

static uint32_t block_to_sector_addr(uint8_t block_id) {
    return ((uint32_t)PHYS_NOR_BASE_SECTOR + ((uint32_t)block_id * PHYS_NOR_SECTOR_STRIDE)) * W25Q16_SECTOR_SIZE;
}

void aegis_phys_hal_init(aegis_phys_hal_t *phal, w25q16_t *nor, mb85rs64v_t *fram) {
    if (!phal) {
        return;
    }
    phal->nor = nor;
    phal->fram = fram;
    phal->golden_write_unlocked = false;
}

aegis_err_t aegis_phys_hal_read_block(aegis_phys_hal_t *phal, uint8_t block_id,
                                      aegis_ecc_word_t *out_words, uint32_t *out_crc) {
    uint8_t raw[AEGIS_BLOCK_RECORD_BYTES];
    uint32_t addr;
    hw_status_t st;
    if (!phal || !phal->nor || !out_words || !out_crc || block_id >= AEGIS_NUM_BLOCKS) {
        return AEGIS_ERR_INVALID_ARG;
    }
    addr = block_to_sector_addr(block_id);
    st = w25q16_read(phal->nor, addr, raw, sizeof(raw));
    if (st != HW_OK) {
        return map_hw_err(st);
    }
    deserialize_record(raw, out_words, out_crc);
    return AEGIS_OK;
}

aegis_err_t aegis_phys_hal_erase_block(aegis_phys_hal_t *phal, uint8_t block_id) {
    uint32_t addr;
    hw_status_t st;
    if (!phal || !phal->nor || block_id >= AEGIS_NUM_BLOCKS) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (block_id == AEGIS_GOLDEN_BLOCK_ID && !phal->golden_write_unlocked) {
        return AEGIS_ERR_INVALID_ARG;
    }
    addr = block_to_sector_addr(block_id);
    st = w25q16_sector_erase(phal->nor, addr);
    return map_hw_err(st);
}

aegis_err_t aegis_phys_hal_write_block(aegis_phys_hal_t *phal, uint8_t block_id,
                                       const aegis_ecc_word_t *in_words, uint32_t in_crc) {
    uint8_t raw[AEGIS_BLOCK_RECORD_BYTES];
    uint8_t verify[AEGIS_BLOCK_RECORD_BYTES];
    uint32_t addr;
    hw_status_t st;
    size_t first_len = W25Q16_PAGE_SIZE;
    size_t second_data_len = (AEGIS_BLOCK_RECORD_BYTES - W25Q16_PAGE_SIZE) - 4U; /* 32 B ECC */
    size_t crc_off = W25Q16_PAGE_SIZE + second_data_len;

    if (!phal || !phal->nor || !in_words || block_id >= AEGIS_NUM_BLOCKS) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (block_id == AEGIS_GOLDEN_BLOCK_ID && !phal->golden_write_unlocked) {
        return AEGIS_ERR_INVALID_ARG;
    }
    serialize_record(in_words, in_crc, raw);
    addr = block_to_sector_addr(block_id);

    /* Commit-last ordering (Package E): payload page 0 -> ECC bytes -> final 4-byte CRC32C last */
    st = w25q16_page_program(phal->nor, addr, raw, first_len);
    if (st != HW_OK) {
        return map_hw_err(st);
    }
    st = w25q16_page_program(phal->nor, addr + W25Q16_PAGE_SIZE, raw + first_len, second_data_len);
    if (st != HW_OK) {
        return map_hw_err(st);
    }
    st = w25q16_page_program(phal->nor, addr + (uint32_t)crc_off, raw + crc_off, 4U);
    if (st != HW_OK) {
        return map_hw_err(st);
    }

    /* Mandatory readback verification */
    st = w25q16_read(phal->nor, addr, verify, sizeof(verify));
    if (st != HW_OK) {
        return map_hw_err(st);
    }
    if (memcmp(raw, verify, sizeof(raw)) != 0) {
        return AEGIS_ERR_WRITE_VERIFY_FAIL;
    }
    return AEGIS_OK;
}

aegis_err_t aegis_phys_hal_journal_read(aegis_phys_hal_t *phal, uint8_t slot,
                                        uint8_t *out_bytes, size_t len) {
    uint16_t addr;
    hw_status_t st;
    if (!phal || !phal->fram || !out_bytes || slot >= AEGIS_FRAM_SLOTS || len > PHYS_FRAM_SLOT_STRIDE) {
        return AEGIS_ERR_INVALID_ARG;
    }
    addr = (uint16_t)(PHYS_FRAM_JOURNAL_BASE_ADDR + ((uint16_t)slot * PHYS_FRAM_SLOT_STRIDE));
    st = mb85rs64v_read(phal->fram, addr, out_bytes, len);
    return map_hw_err(st);
}

aegis_err_t aegis_phys_hal_journal_write(aegis_phys_hal_t *phal, uint8_t slot,
                                         const uint8_t *in_bytes, size_t len) {
    uint16_t addr;
    uint8_t verify[AEGIS_JOURNAL_WIRE_BYTES];
    hw_status_t st;
    if (!phal || !phal->fram || !in_bytes || slot >= AEGIS_FRAM_SLOTS || len > PHYS_FRAM_SLOT_STRIDE) {
        return AEGIS_ERR_INVALID_ARG;
    }
    addr = (uint16_t)(PHYS_FRAM_JOURNAL_BASE_ADDR + ((uint16_t)slot * PHYS_FRAM_SLOT_STRIDE));
    st = mb85rs64v_write(phal->fram, addr, in_bytes, len);
    if (st != HW_OK) {
        return map_hw_err(st);
    }
    st = mb85rs64v_read(phal->fram, addr, verify, len);
    if (st != HW_OK) {
        return map_hw_err(st);
    }
    return (memcmp(in_bytes, verify, len) == 0) ? AEGIS_OK : AEGIS_ERR_WRITE_VERIFY_FAIL;
}

/* ---- Backend-neutral storage adapter (Package A) ---- */

static aegis_err_t phys_read_block_op(void *ctx, uint8_t block_id,
                                      aegis_ecc_word_t *out_words, uint32_t *out_crc) {
    return aegis_phys_hal_read_block((aegis_phys_hal_t *)ctx, block_id, out_words, out_crc);
}

static aegis_err_t phys_erase_block_op(void *ctx, uint8_t block_id) {
    return aegis_phys_hal_erase_block((aegis_phys_hal_t *)ctx, block_id);
}

static aegis_err_t phys_write_block_op(void *ctx, uint8_t block_id,
                                       const aegis_ecc_word_t *in_words, uint32_t in_crc) {
    return aegis_phys_hal_write_block((aegis_phys_hal_t *)ctx, block_id, in_words, in_crc);
}

static aegis_err_t phys_journal_read_op(void *ctx, uint8_t slot, uint8_t *out_bytes, size_t len) {
    return aegis_phys_hal_journal_read((aegis_phys_hal_t *)ctx, slot, out_bytes, len);
}

static aegis_err_t phys_journal_write_op(void *ctx, uint8_t slot, const uint8_t *in_bytes, size_t len) {
    return aegis_phys_hal_journal_write((aegis_phys_hal_t *)ctx, slot, in_bytes, len);
}

static const aegis_storage_ops_t g_phys_storage_ops = {
    phys_read_block_op,
    phys_erase_block_op,
    phys_write_block_op,
    phys_journal_read_op,
    phys_journal_write_op,
    NULL, /* journal_slot_is_blank: falls back to reading 0xFF pattern from FRAM */
    NULL, /* get_erase_count */
    NULL, /* get_time_us */
    NULL, /* add_time_us */
    NULL  /* reset_runtime */
};

void aegis_phys_hal_bind_storage(aegis_phys_hal_t *phal, aegis_storage_t *out_storage) {
    if (!out_storage) {
        return;
    }
    out_storage->ops = &g_phys_storage_ops;
    out_storage->ctx = phal;
}
