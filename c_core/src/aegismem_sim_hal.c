#include "aegismem_hal.h"
#include "aegismem_ecc.h"
#include <string.h>

static void apply_stuck_masks(aegis_sim_block_t *blk, uint8_t w) {
    blk->words[w].data = (blk->words[w].data & ~blk->stuck0_data_mask[w]) | blk->stuck1_data_mask[w];
    blk->words[w].ecc  = (uint8_t)((blk->words[w].ecc & (uint8_t)(~blk->stuck0_ecc_mask[w])) | blk->stuck1_ecc_mask[w]);
}

void aegis_hal_init(aegis_sim_hal_t *hal, uint32_t default_endurance) {
    if (hal == NULL) {
        return;
    }
    memset(hal, 0, sizeof(*hal));
    uint32_t limit = (default_endurance == 0U) ? 100000U : default_endurance;
    for (uint8_t b = 0U; b < AEGIS_NUM_BLOCKS; ++b) {
        /* A new NOR die powers up erased: all payload, ECC and CRC bits are 1. */
        hal->blocks[b].stored_crc32c = UINT32_MAX;
        hal->blocks[b].max_erase_cycles = limit;
        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
            hal->blocks[b].words[w].data = UINT64_MAX;
            hal->blocks[b].words[w].ecc = UINT8_MAX;
        }
    }
    hal->power_cut_countdown = -1;
}

static uint8_t sim_fram_device_for_slot(const aegis_sim_hal_t *hal, uint8_t slot) {
    if (hal->fram_topology == AEGIS_SIM_FRAM_THREE_DOMAINS) {
        return (uint8_t)(slot / 2U);
    }
    return 0U;
}

static aegis_sim_bus_t sim_fram_bus_for_device(uint8_t device) {
    static const aegis_sim_bus_t buses[AEGIS_TMR_COPIES] = {
        AEGIS_SIM_BUS_SPI3, AEGIS_SIM_BUS_SPI1, AEGIS_SIM_BUS_I2C1
    };
    return (device < AEGIS_TMR_COPIES) ? buses[device] : AEGIS_SIM_BUS_COUNT;
}

static bool sim_fram_domain_unavailable(const aegis_sim_hal_t *hal, uint8_t slot) {
    if (hal->common_power_failed) return true;
    uint8_t device = sim_fram_device_for_slot(hal, slot);
    if (hal->fram_device_failed[device]) return true;
    if (hal->fram_topology == AEGIS_SIM_FRAM_SINGLE_DIE) {
        return hal->fram_bus_failed[AEGIS_SIM_BUS_SPI1];
    }
    aegis_sim_bus_t bus = sim_fram_bus_for_device(device);
    return (bus >= AEGIS_SIM_BUS_COUNT) || hal->fram_bus_failed[bus];
}

static bool check_power_cut(aegis_sim_hal_t *hal) {
    if (hal->power_cut_countdown > 0) {
        hal->power_cut_countdown--;
        if (hal->power_cut_countdown == 0) {
            hal->power_cut_countdown = -1;
            hal->power_cuts_triggered++;
            hal->power_cuts_total++;
            return true;
        }
    }
    return false;
}

aegis_err_t aegis_hal_configure_three_fram_domains(aegis_sim_hal_t *hal) {
    if (hal == NULL) return AEGIS_ERR_INVALID_ARG;
    hal->fram_topology = AEGIS_SIM_FRAM_THREE_DOMAINS;
    return AEGIS_OK;
}

aegis_err_t aegis_hal_inject_fram_device_failure(aegis_sim_hal_t *hal, uint8_t device, bool enabled) {
    if (hal == NULL || device >= AEGIS_TMR_COPIES) return AEGIS_ERR_INVALID_ARG;
    hal->fram_device_failed[device] = enabled;
    return AEGIS_OK;
}

aegis_err_t aegis_hal_inject_fram_bus_failure(aegis_sim_hal_t *hal, aegis_sim_bus_t bus, bool enabled) {
    if (hal == NULL || bus >= AEGIS_SIM_BUS_COUNT) return AEGIS_ERR_INVALID_ARG;
    hal->fram_bus_failed[bus] = enabled;
    if (bus == AEGIS_SIM_BUS_SPI1) hal->nor_bus_failed = enabled;
    return AEGIS_OK;
}

aegis_err_t aegis_hal_inject_common_power_failure(aegis_sim_hal_t *hal, bool enabled) {
    if (hal == NULL) return AEGIS_ERR_INVALID_ARG;
    hal->common_power_failed = enabled;
    return AEGIS_OK;
}

aegis_err_t aegis_hal_read_block(aegis_sim_hal_t *hal, uint8_t block_id,
                                 aegis_ecc_word_t *out_words, uint32_t *out_crc) {
    if (hal == NULL || block_id >= AEGIS_NUM_BLOCKS || out_words == NULL || out_crc == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (hal->common_power_failed || hal->nor_bus_failed || hal->fram_bus_failed[AEGIS_SIM_BUS_SPI1]) {
        return AEGIS_ERR_BUS_ERROR;
    }
    aegis_sim_block_t *blk = &hal->blocks[block_id];
    hal->sim_time_us += AEGIS_TIMING_SPI_READ_BLOCK_US;
    if (blk->read_locked_fail) {
        return AEGIS_ERR_STUCK_AT_FAULT;
    }
    if (blk->read_error_attempts_remaining > 0U) {
        aegis_err_t injected = blk->read_error;
        if (blk->read_error_attempts_remaining != UINT8_MAX) {
            blk->read_error_attempts_remaining--;
            if (blk->read_error_attempts_remaining == 0U) {
                blk->read_error = AEGIS_OK;
            }
        }
        return injected;
    }
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        apply_stuck_masks(blk, w);
        out_words[w] = blk->words[w];
    }
    *out_crc = blk->stored_crc32c;
    if (blk->read_corrupt_attempts_remaining > 0U) {
        uint8_t wi = blk->read_corrupt_word_idx;
        out_words[wi].data ^= blk->read_corrupt_data_mask;
        out_words[wi].ecc ^= blk->read_corrupt_ecc_mask;
        blk->read_corrupt_attempts_remaining--;
    }
    return AEGIS_OK;
}

aegis_err_t aegis_hal_erase_block(aegis_sim_hal_t *hal, uint8_t block_id) {
    if (hal == NULL || block_id >= AEGIS_NUM_BLOCKS) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (hal->common_power_failed || hal->nor_bus_failed || hal->fram_bus_failed[AEGIS_SIM_BUS_SPI1]) {
        return AEGIS_ERR_BUS_ERROR;
    }
    aegis_sim_block_t *blk = &hal->blocks[block_id];
    hal->sim_time_us += AEGIS_TIMING_NOR_SECTOR_ERASE_US;

    if (check_power_cut(hal)) {
        /* Torn erase: half the block erased to 0xFF, half left stale */
        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS / 2U; ++w) {
            blk->words[w].data = 0xFFFFFFFFFFFFFFFFULL;
            blk->words[w].ecc = 0xFFU;
            apply_stuck_masks(blk, w);
        }
        return AEGIS_ERR_POWER_CUT;
    }

    blk->erase_count++;
    if (blk->erase_count > blk->max_erase_cycles) {
        /* Simulate NOR oxide wear-out: bits stick permanently at 1 on word 0 & 1 */
        blk->stuck1_data_mask[0] |= 0x00000000000000FFULL;
        blk->stuck1_data_mask[1] |= 0x00000000000000F0ULL;
    }

    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        blk->words[w].data = 0xFFFFFFFFFFFFFFFFULL;
        blk->words[w].ecc = 0xFFU;
        apply_stuck_masks(blk, w);
    }
    blk->stored_crc32c = 0xFFFFFFFFU;
    return (blk->erase_count > blk->max_erase_cycles) ? AEGIS_ERR_WEAR_OUT : AEGIS_OK;
}

aegis_err_t aegis_hal_write_block(aegis_sim_hal_t *hal, uint8_t block_id,
                                  const aegis_ecc_word_t *in_words, uint32_t in_crc) {
    if (hal == NULL || block_id >= AEGIS_NUM_BLOCKS || in_words == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (hal->common_power_failed || hal->nor_bus_failed || hal->fram_bus_failed[AEGIS_SIM_BUS_SPI1]) {
        return AEGIS_ERR_BUS_ERROR;
    }
    aegis_sim_block_t *blk = &hal->blocks[block_id];

    /*
     * Match firmware/src/aegismem_phys_hal.c exactly:
     *   1) page 0: 256 bytes of payload (32 x uint64_t)
     *   2) page 1: 32 bytes of SECDED bytes
     *   3) page 1: final 4-byte CRC commit marker
     *
     * The countdown now targets each page-program command, not the whole
     * logical record. A cut leaves a deterministic partial program and an
     * invalid CRC. This remains a digital fault model, not an analog flash model.
     */
    hal->sim_time_us += AEGIS_TIMING_NOR_PAGE0_PROGRAM_US;
    if (check_power_cut(hal)) {
        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS / 2U; ++w) {
            blk->words[w].data &= in_words[w].data;
            apply_stuck_masks(blk, w);
        }
        return AEGIS_ERR_POWER_CUT;
    }
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        blk->words[w].data &= in_words[w].data;
        apply_stuck_masks(blk, w);
    }

    hal->sim_time_us += AEGIS_TIMING_NOR_ECC_PROGRAM_US;
    if (check_power_cut(hal)) {
        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS / 2U; ++w) {
            blk->words[w].ecc &= in_words[w].ecc;
            apply_stuck_masks(blk, w);
        }
        return AEGIS_ERR_POWER_CUT;
    }
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        blk->words[w].ecc &= in_words[w].ecc;
        apply_stuck_masks(blk, w);
    }

    hal->sim_time_us += AEGIS_TIMING_NOR_CRC_PROGRAM_US;
    if (check_power_cut(hal)) {
        /* First two CRC bytes programmed; remaining bytes retain erased 0xFF. */
        blk->stored_crc32c = (in_crc & 0x0000FFFFU) | 0xFFFF0000U;
        return AEGIS_ERR_POWER_CUT;
    }
    blk->stored_crc32c &= in_crc;
    return (blk->stored_crc32c == in_crc) ? AEGIS_OK : AEGIS_ERR_WRITE_VERIFY_FAIL;
}

aegis_err_t aegis_hal_fram_read(aegis_sim_hal_t *hal, uint8_t slot, aegis_fault_map_t *out_map) {
    if (hal == NULL || slot >= AEGIS_FRAM_SLOTS || out_map == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (sim_fram_domain_unavailable(hal, slot)) return AEGIS_ERR_BUS_ERROR;
    hal->sim_time_us += AEGIS_TIMING_FRAM_READ_US;
    if (!hal->fram_slots[slot].initialized) {
        memset(out_map, 0, sizeof(*out_map));
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }
    memcpy(out_map, hal->fram_slots[slot].raw, sizeof(aegis_fault_map_t));
    return AEGIS_OK;
}

aegis_err_t aegis_hal_fram_write(aegis_sim_hal_t *hal, uint8_t slot, const aegis_fault_map_t *in_map) {
    if (hal == NULL || slot >= AEGIS_FRAM_SLOTS || in_map == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (sim_fram_domain_unavailable(hal, slot)) return AEGIS_ERR_BUS_ERROR;
    if (hal->fram_slot_write_fail[slot]) {
        return AEGIS_ERR_WRITE_VERIFY_FAIL;
    }
    hal->sim_time_us += AEGIS_TIMING_FRAM_WRITE_US;
    const uint8_t *src = (const uint8_t *)in_map;
    size_t sz = sizeof(aegis_fault_map_t);

    if (check_power_cut(hal)) {
        /* Torn FRAM write: write only first half of bytes so CRC32C fails cleanly */
        memcpy(hal->fram_slots[slot].raw, src, sz / 2U);
        hal->fram_slots[slot].initialized = true;
        return AEGIS_ERR_POWER_CUT;
    }

    memcpy(hal->fram_slots[slot].raw, src, sz);
    hal->fram_slots[slot].initialized = true;
    return AEGIS_OK;
}

aegis_err_t aegis_hal_inject_stuck_at(aegis_sim_hal_t *hal, uint8_t block_id, uint8_t word_idx,
                                      uint64_t stuck0_mask, uint64_t stuck1_mask) {
    if (hal == NULL || block_id >= AEGIS_NUM_BLOCKS || word_idx >= AEGIS_BLOCK_WORDS) {
        return AEGIS_ERR_INVALID_ARG;
    }
    /* Ensure stuck0 and stuck1 do not conflict on same bit */
    stuck1_mask &= ~stuck0_mask;
    hal->blocks[block_id].stuck0_data_mask[word_idx] |= stuck0_mask;
    hal->blocks[block_id].stuck1_data_mask[word_idx] |= stuck1_mask;
    apply_stuck_masks(&hal->blocks[block_id], word_idx);
    return AEGIS_OK;
}

aegis_err_t aegis_hal_inject_read_error(aegis_sim_hal_t *hal, uint8_t block_id,
                                        aegis_err_t error, uint8_t attempts) {
    if (hal == NULL || block_id >= AEGIS_NUM_BLOCKS || attempts == 0U ||
        (error != AEGIS_ERR_TIMEOUT && error != AEGIS_ERR_BUS_ERROR)) {
        return AEGIS_ERR_INVALID_ARG;
    }
    hal->blocks[block_id].read_error = error;
    hal->blocks[block_id].read_error_attempts_remaining = attempts;
    return AEGIS_OK;
}

aegis_err_t aegis_hal_inject_read_corruption(aegis_sim_hal_t *hal, uint8_t block_id,
                                               uint8_t word_idx, uint64_t data_mask,
                                               uint8_t ecc_mask, uint8_t attempts) {
    if (hal == NULL || block_id >= AEGIS_NUM_BLOCKS ||
        word_idx >= AEGIS_BLOCK_WORDS || attempts == 0U) {
        return AEGIS_ERR_INVALID_ARG;
    }
    aegis_sim_block_t *blk = &hal->blocks[block_id];
    blk->read_corrupt_word_idx = word_idx;
    blk->read_corrupt_data_mask = data_mask;
    blk->read_corrupt_ecc_mask = ecc_mask;
    blk->read_corrupt_attempts_remaining = attempts;
    return AEGIS_OK;
}

aegis_err_t aegis_hal_inject_transient_flip(aegis_sim_hal_t *hal, uint8_t block_id, uint8_t word_idx,
                                            uint64_t data_flip_mask, uint8_t ecc_flip_mask) {
    if (hal == NULL || block_id >= AEGIS_NUM_BLOCKS || word_idx >= AEGIS_BLOCK_WORDS) {
        return AEGIS_ERR_INVALID_ARG;
    }
    hal->blocks[block_id].words[word_idx].data ^= data_flip_mask;
    hal->blocks[block_id].words[word_idx].ecc  ^= ecc_flip_mask;
    apply_stuck_masks(&hal->blocks[block_id], word_idx);
    return AEGIS_OK;
}

aegis_err_t aegis_hal_inject_fram_corrupt(aegis_sim_hal_t *hal, uint8_t slot, size_t byte_offset, uint8_t xor_mask) {
    if (hal == NULL || slot >= AEGIS_FRAM_SLOTS || byte_offset >= sizeof(aegis_fault_map_t)) {
        return AEGIS_ERR_INVALID_ARG;
    }
    hal->fram_slots[slot].raw[byte_offset] ^= xor_mask;
    return AEGIS_OK;
}

aegis_err_t aegis_hal_inject_fram_write_failure(aegis_sim_hal_t *hal, uint8_t slot, bool enabled) {
    if (hal == NULL || slot >= AEGIS_FRAM_SLOTS) {
        return AEGIS_ERR_INVALID_ARG;
    }
    hal->fram_slot_write_fail[slot] = enabled;
    return AEGIS_OK;
}

void aegis_hal_arm_power_cut(aegis_sim_hal_t *hal, int32_t ops_until_cut) {
    if (hal == NULL) {
        return;
    }
    hal->power_cut_countdown = ops_until_cut;
    hal->power_cut_survive_reset = false;
}

void aegis_hal_arm_power_cut_after_reset(aegis_sim_hal_t *hal, int32_t ops_until_cut) {
    if (hal == NULL) {
        return;
    }
    hal->power_cut_countdown = ops_until_cut;
    hal->power_cut_survive_reset = true;
}

/* ---- Backend-neutral storage adapter (Package A) ---- */

static aegis_err_t sim_read_block(void *ctx, uint8_t block_id,
                                  aegis_ecc_word_t *out_words, uint32_t *out_crc) {
    return aegis_hal_read_block((aegis_sim_hal_t *)ctx, block_id, out_words, out_crc);
}

static aegis_err_t sim_erase_block(void *ctx, uint8_t block_id) {
    return aegis_hal_erase_block((aegis_sim_hal_t *)ctx, block_id);
}

static aegis_err_t sim_write_block(void *ctx, uint8_t block_id,
                                   const aegis_ecc_word_t *in_words, uint32_t in_crc) {
    return aegis_hal_write_block((aegis_sim_hal_t *)ctx, block_id, in_words, in_crc);
}

static aegis_err_t sim_journal_read(void *ctx, uint8_t slot, uint8_t *out_bytes, size_t len) {
    aegis_sim_hal_t *hal = (aegis_sim_hal_t *)ctx;
    if (hal == NULL || slot >= AEGIS_FRAM_SLOTS || out_bytes == NULL || len > AEGIS_JOURNAL_WIRE_BYTES) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (sim_fram_domain_unavailable(hal, slot)) return AEGIS_ERR_BUS_ERROR;
    hal->sim_time_us += AEGIS_TIMING_FRAM_READ_US;
    if (!hal->fram_slots[slot].initialized) {
        memset(out_bytes, 0xFF, len);
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }
    memcpy(out_bytes, hal->fram_slots[slot].raw, len);
    return AEGIS_OK;
}

static aegis_err_t sim_journal_write(void *ctx, uint8_t slot, const uint8_t *in_bytes, size_t len) {
    aegis_sim_hal_t *hal = (aegis_sim_hal_t *)ctx;
    if (hal == NULL || slot >= AEGIS_FRAM_SLOTS || in_bytes == NULL || len > AEGIS_JOURNAL_WIRE_BYTES) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (sim_fram_domain_unavailable(hal, slot)) return AEGIS_ERR_BUS_ERROR;
    if (hal->fram_slot_write_fail[slot]) {
        return AEGIS_ERR_WRITE_VERIFY_FAIL;
    }
    hal->sim_time_us += AEGIS_TIMING_FRAM_WRITE_US;
    if (check_power_cut(hal)) {
        memcpy(hal->fram_slots[slot].raw, in_bytes, len / 2U);
        hal->fram_slots[slot].initialized = true;
        return AEGIS_ERR_POWER_CUT;
    }
    memcpy(hal->fram_slots[slot].raw, in_bytes, len);
    hal->fram_slots[slot].initialized = true;
    return AEGIS_OK;
}

static aegis_err_t sim_journal_slot_is_blank(void *ctx, uint8_t slot, bool *out_is_blank) {
    aegis_sim_hal_t *hal = (aegis_sim_hal_t *)ctx;
    if (hal == NULL || slot >= AEGIS_FRAM_SLOTS || out_is_blank == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (sim_fram_domain_unavailable(hal, slot)) return AEGIS_ERR_BUS_ERROR;
    *out_is_blank = !hal->fram_slots[slot].initialized;
    return AEGIS_OK;
}

static uint32_t sim_get_erase_count(const void *ctx, uint8_t block_id) {
    const aegis_sim_hal_t *hal = (const aegis_sim_hal_t *)ctx;
    if (hal == NULL || block_id >= AEGIS_NUM_BLOCKS) {
        return 0U;
    }
    return hal->blocks[block_id].erase_count;
}

static uint64_t sim_get_time_us(const void *ctx) {
    const aegis_sim_hal_t *hal = (const aegis_sim_hal_t *)ctx;
    return (hal != NULL) ? hal->sim_time_us : 0ULL;
}

static void sim_add_time_us(void *ctx, uint64_t delta_us) {
    aegis_sim_hal_t *hal = (aegis_sim_hal_t *)ctx;
    if (hal != NULL) {
        hal->sim_time_us += delta_us;
    }
}

static void sim_reset_runtime(void *ctx) {
    aegis_sim_hal_t *hal = (aegis_sim_hal_t *)ctx;
    if (hal != NULL) {
        if (!hal->power_cut_survive_reset) {
            hal->power_cut_countdown = -1;
        }
        /* A survive-reset arm applies to exactly this reset, not later boots. */
        hal->power_cut_survive_reset = false;
        hal->power_cuts_triggered = 0U;
        /* power_cuts_total intentionally survives to make reboot-phase cuts observable. */
        hal->sim_time_us = 0U;
    }
}

static aegis_err_t sim_restore_golden_block_op(void *ctx, const uint64_t *plain_words,
                                                 uint32_t expected_crc32c) {
    aegis_sim_hal_t *hal = (aegis_sim_hal_t *)ctx;
    aegis_ecc_word_t encoded[AEGIS_BLOCK_WORDS];
    if (hal == NULL || plain_words == NULL ||
        aegis_crc32c((const uint8_t *)plain_words,
                     AEGIS_BLOCK_WORDS * sizeof(uint64_t)) != expected_crc32c) {
        return AEGIS_ERR_INVALID_ARG;
    }
    for (uint8_t i = 0U; i < AEGIS_BLOCK_WORDS; ++i) {
        encoded[i].data = plain_words[i];
        encoded[i].ecc = aegis_hamming7264_encode(plain_words[i]);
    }
    bool was_unlocked = hal->golden_write_unlocked;
    hal->golden_write_unlocked = true;
    aegis_err_t err = aegis_hal_erase_block(hal, AEGIS_GOLDEN_BLOCK_ID);
    if (err == AEGIS_OK) {
        err = aegis_hal_write_block(hal, AEGIS_GOLDEN_BLOCK_ID, encoded, expected_crc32c);
    }
    hal->golden_write_unlocked = was_unlocked;
    return err;
}

static const aegis_storage_ops_t g_sim_storage_ops = {
    sim_read_block,
    sim_erase_block,
    sim_write_block,
    sim_journal_read,
    sim_journal_write,
    sim_journal_slot_is_blank,
    sim_get_erase_count,
    sim_get_time_us,
    sim_add_time_us,
    sim_reset_runtime,
    NULL, /* progress_checkpoint: simulator has no external watchdog */
    sim_restore_golden_block_op
};

void aegis_sim_hal_bind_storage(aegis_sim_hal_t *hal, aegis_storage_t *out_storage) {
    if (out_storage == NULL) {
        return;
    }
    out_storage->ops = &g_sim_storage_ops;
    out_storage->ctx = hal;
}
