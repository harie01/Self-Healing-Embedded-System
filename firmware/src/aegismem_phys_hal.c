#include "aegismem_phys_hal.h"
#include "aegismem_ecc.h"
#include "aegismem_journal.h"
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


#define PHYS_WEAR_MAGIC       0x57454152UL /* "WEAR" */
#define PHYS_WEAR_VERSION     1UL
#define PHYS_WEAR_SLOT0       0x0500U
#define PHYS_WEAR_SLOT1       0x0550U
#define PHYS_WEAR_WIRE_BYTES  (12U + (AEGIS_NUM_BLOCKS * 4U) + 4U)

typedef struct {
    uint32_t generation;
    uint32_t erase_count[AEGIS_NUM_BLOCKS];
    uint8_t active_slot;
} phys_wear_state_t;
static aegis_err_t wear_ensure_initialized_3domain(aegis_phys_hal_t *phal,
                                                     const uint32_t *seed_counts);

static uint32_t wear_get_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8U) |
           ((uint32_t)p[2] << 16U) | ((uint32_t)p[3] << 24U);
}

static void wear_put_le32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8U);
    p[2] = (uint8_t)(value >> 16U);
    p[3] = (uint8_t)(value >> 24U);
}

static void wear_encode(const phys_wear_state_t *state,
                        uint8_t wire[PHYS_WEAR_WIRE_BYTES]) {
    wear_put_le32(&wire[0], PHYS_WEAR_MAGIC);
    wear_put_le32(&wire[4], PHYS_WEAR_VERSION);
    wear_put_le32(&wire[8], state->generation);
    for (uint8_t i = 0U; i < AEGIS_NUM_BLOCKS; ++i) {
        wear_put_le32(&wire[12U + ((size_t)i * 4U)], state->erase_count[i]);
    }
    wear_put_le32(&wire[PHYS_WEAR_WIRE_BYTES - 4U],
                  aegis_crc32c(wire, PHYS_WEAR_WIRE_BYTES - 4U));
}

static bool wear_decode(const uint8_t wire[PHYS_WEAR_WIRE_BYTES],
                        phys_wear_state_t *state) {
    if (wear_get_le32(&wire[0]) != PHYS_WEAR_MAGIC ||
        wear_get_le32(&wire[4]) != PHYS_WEAR_VERSION ||
        wear_get_le32(&wire[PHYS_WEAR_WIRE_BYTES - 4U]) !=
            aegis_crc32c(wire, PHYS_WEAR_WIRE_BYTES - 4U)) {
        return false;
    }
    state->generation = wear_get_le32(&wire[8]);
    for (uint8_t i = 0U; i < AEGIS_NUM_BLOCKS; ++i) {
        state->erase_count[i] = wear_get_le32(&wire[12U + ((size_t)i * 4U)]);
    }
    return true;
}

static aegis_err_t wear_read_slot(aegis_phys_hal_t *phal, uint8_t slot,
                                  uint8_t wire[PHYS_WEAR_WIRE_BYTES],
                                  phys_wear_state_t *state, bool *valid) {
    uint16_t address = (slot == 0U) ? PHYS_WEAR_SLOT0 : PHYS_WEAR_SLOT1;
    hw_status_t st = mb85rs64v_read(phal->fram, address, wire, PHYS_WEAR_WIRE_BYTES);
    if (st != HW_OK) return map_hw_err(st);
    *valid = wear_decode(wire, state);
    if (*valid) state->active_slot = slot;
    return AEGIS_OK;
}

static aegis_err_t wear_write_slot(aegis_phys_hal_t *phal, uint8_t slot,
                                   const phys_wear_state_t *state) {
    uint8_t wire[PHYS_WEAR_WIRE_BYTES];
    uint8_t verify[PHYS_WEAR_WIRE_BYTES];
    uint16_t address = (slot == 0U) ? PHYS_WEAR_SLOT0 : PHYS_WEAR_SLOT1;
    wear_encode(state, wire);
    hw_status_t st = mb85rs64v_write(phal->fram, address, wire, sizeof(wire));
    if (st != HW_OK) return map_hw_err(st);
    st = mb85rs64v_read(phal->fram, address, verify, sizeof(verify));
    if (st != HW_OK) return map_hw_err(st);
    if (memcmp(wire, verify, sizeof(wire)) != 0) return AEGIS_ERR_WRITE_VERIFY_FAIL;
    phys_wear_state_t decoded;
    if (!wear_decode(verify, &decoded) || decoded.generation != state->generation) {
        return AEGIS_ERR_WRITE_VERIFY_FAIL;
    }
    return AEGIS_OK;
}

static aegis_err_t wear_load(aegis_phys_hal_t *phal, phys_wear_state_t *state) {
    uint8_t wire0[PHYS_WEAR_WIRE_BYTES];
    uint8_t wire1[PHYS_WEAR_WIRE_BYTES];
    phys_wear_state_t state0 = {0};
    phys_wear_state_t state1 = {0};
    bool valid0 = false;
    bool valid1 = false;
    aegis_err_t err = wear_read_slot(phal, 0U, wire0, &state0, &valid0);
    if (err != AEGIS_OK) return err;
    err = wear_read_slot(phal, 1U, wire1, &state1, &valid1);
    if (err != AEGIS_OK) return err;
    if (!valid0 && !valid1) return AEGIS_ERR_JOURNAL_CORRUPT;
    if (valid0 && valid1) {
        if (state0.generation >= state1.generation) *state = state0;
        else *state = state1;
    } else {
        *state = valid0 ? state0 : state1;
    }
    return AEGIS_OK;
}


/* Called only by the destructive factory image. Existing valid wear counters
 * are preserved; blank/all-zero first-use FRAM is initialized; arbitrary
 * corrupt metadata fails closed instead of silently resetting endurance. */
static aegis_err_t wear_ensure_initialized(aegis_phys_hal_t *phal, const uint32_t *seed_counts) {
    if (phal != NULL && phal->three_domain) {
        return wear_ensure_initialized_3domain(phal, seed_counts);
    }
    uint8_t wire0[PHYS_WEAR_WIRE_BYTES];
    uint8_t wire1[PHYS_WEAR_WIRE_BYTES];
    phys_wear_state_t state0 = {0};
    phys_wear_state_t state1 = {0};
    bool valid0 = false;
    bool valid1 = false;
    aegis_err_t err = wear_read_slot(phal, 0U, wire0, &state0, &valid0);
    if (err != AEGIS_OK) return err;
    err = wear_read_slot(phal, 1U, wire1, &state1, &valid1);
    if (err != AEGIS_OK) return err;

    if (valid0 && valid1) {
        phys_wear_state_t latest = (state0.generation >= state1.generation) ? state0 : state1;
        bool changed = false;
        if (seed_counts != NULL) {
            for (uint8_t i = 0U; i < AEGIS_NUM_BLOCKS; ++i) {
                if (seed_counts[i] > latest.erase_count[i]) {
                    latest.erase_count[i] = seed_counts[i];
                    changed = true;
                }
            }
        }
        if (!changed) return AEGIS_OK;
        if (latest.generation == UINT32_MAX) return AEGIS_ERR_NO_SPARE;
        latest.generation++;
        return wear_write_slot(phal, (uint8_t)(1U - latest.active_slot), &latest);
    }
    if (valid0 || valid1) {
        phys_wear_state_t latest = valid0 ? state0 : state1;
        uint8_t missing_slot = valid0 ? 1U : 0U;
        if (seed_counts != NULL) {
            for (uint8_t i = 0U; i < AEGIS_NUM_BLOCKS; ++i) {
                if (seed_counts[i] > latest.erase_count[i]) latest.erase_count[i] = seed_counts[i];
            }
            if (latest.generation == UINT32_MAX) return AEGIS_ERR_NO_SPARE;
            latest.generation++;
        }
        return wear_write_slot(phal, missing_slot, &latest);
    }

    bool slot0_blank_or_zero = true;
    bool slot1_blank_or_zero = true;
    bool slot0_all_ff = true, slot0_all_00 = true;
    bool slot1_all_ff = true, slot1_all_00 = true;
    for (size_t i = 0U; i < PHYS_WEAR_WIRE_BYTES; ++i) {
        if (wire0[i] != 0xFFU) slot0_all_ff = false;
        if (wire0[i] != 0x00U) slot0_all_00 = false;
        if (wire1[i] != 0xFFU) slot1_all_ff = false;
        if (wire1[i] != 0x00U) slot1_all_00 = false;
    }
    slot0_blank_or_zero = (slot0_all_ff || slot0_all_00);
    slot1_blank_or_zero = (slot1_all_ff || slot1_all_00);
    if (!slot0_blank_or_zero || !slot1_blank_or_zero) {
        /* Fail closed on arbitrary corrupt metadata instead of resetting endurance. */
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }

    phys_wear_state_t initial = {0};
    initial.generation = 0U;
    if (seed_counts != NULL) {
        for (uint8_t i = 0U; i < AEGIS_NUM_BLOCKS; ++i) {
            initial.erase_count[i] = seed_counts[i];
        }
    }
    err = wear_write_slot(phal, 0U, &initial);
    if (err != AEGIS_OK) return err;
    return wear_write_slot(phal, 1U, &initial);
}


typedef struct {
    phys_wear_state_t state;
    uint8_t active_slot[3];
    bool device_valid[3];
} phys_wear_quorum_t;

static bool wear_state_equal(const phys_wear_state_t *a, const phys_wear_state_t *b) {
    return a->generation == b->generation &&
           memcmp(a->erase_count, b->erase_count, sizeof(a->erase_count)) == 0;
}

static hw_status_t wear_device_read(aegis_phys_hal_t *phal, uint8_t device,
                                    uint16_t address, uint8_t *out, size_t length) {
    if (device == 0U) return mb85rs64v_read(phal->fram, address, out, length);
    if (device == 1U) return mb85rs64v_read(phal->fram_spi1, address, out, length);
    if (device == 2U) return mb85rc64ta_read(phal->fram_i2c, address, out, length);
    return HW_ERR_INVALID;
}

static hw_status_t wear_device_write(aegis_phys_hal_t *phal, uint8_t device,
                                     uint16_t address, const uint8_t *data, size_t length) {
    if (device == 0U) return mb85rs64v_write(phal->fram, address, data, length);
    if (device == 1U) return mb85rs64v_write(phal->fram_spi1, address, data, length);
    if (device == 2U) return mb85rc64ta_write(phal->fram_i2c, address, data, length);
    return HW_ERR_INVALID;
}

static aegis_err_t wear_read_device_slot(aegis_phys_hal_t *phal, uint8_t device,
                                         uint8_t slot, phys_wear_state_t *state,
                                         bool *valid) {
    uint8_t wire[PHYS_WEAR_WIRE_BYTES];
    uint16_t address = (slot == 0U) ? PHYS_WEAR_SLOT0 : PHYS_WEAR_SLOT1;
    hw_status_t st = wear_device_read(phal, device, address, wire, sizeof(wire));
    if (st != HW_OK) return map_hw_err(st);
    *valid = wear_decode(wire, state);
    if (*valid) state->active_slot = slot;
    return AEGIS_OK;
}

static aegis_err_t wear_write_device_slot(aegis_phys_hal_t *phal, uint8_t device,
                                          uint8_t slot, const phys_wear_state_t *state) {
    uint8_t wire[PHYS_WEAR_WIRE_BYTES];
    uint8_t verify[PHYS_WEAR_WIRE_BYTES];
    uint16_t address = (slot == 0U) ? PHYS_WEAR_SLOT0 : PHYS_WEAR_SLOT1;
    wear_encode(state, wire);
    hw_status_t st = wear_device_write(phal, device, address, wire, sizeof(wire));
    if (st != HW_OK) return map_hw_err(st);
    st = wear_device_read(phal, device, address, verify, sizeof(verify));
    if (st != HW_OK) return map_hw_err(st);
    if (memcmp(wire, verify, sizeof(wire)) != 0) return AEGIS_ERR_WRITE_VERIFY_FAIL;
    phys_wear_state_t decoded;
    if (!wear_decode(verify, &decoded) || decoded.generation != state->generation ||
        memcmp(decoded.erase_count, state->erase_count, sizeof(state->erase_count)) != 0) {
        return AEGIS_ERR_WRITE_VERIFY_FAIL;
    }
    return AEGIS_OK;
}

/* A wear generation is accepted only when two physically separate devices
 * contain the exact same generation and counter vector. A single high
 * generation can never override a two-device majority. */
static aegis_err_t wear_load_quorum(aegis_phys_hal_t *phal, phys_wear_quorum_t *quorum) {
    phys_wear_state_t per_device[3];
    bool valid[3] = { false, false, false };
    bool any_read_error = false;
    memset(quorum, 0, sizeof(*quorum));
    memset(per_device, 0, sizeof(per_device));
    for (uint8_t device = 0U; device < 3U; ++device) {
        phys_wear_state_t a = {0};
        phys_wear_state_t b = {0};
        bool va = false;
        bool vb = false;
        aegis_err_t ea = wear_read_device_slot(phal, device, 0U, &a, &va);
        aegis_err_t eb = wear_read_device_slot(phal, device, 1U, &b, &vb);
        if (ea != AEGIS_OK || eb != AEGIS_OK) {
            any_read_error = true;
            continue;
        }
        if (va && vb) per_device[device] = (a.generation >= b.generation) ? a : b;
        else if (va) per_device[device] = a;
        else if (vb) per_device[device] = b;
        else continue;
        valid[device] = true;
        quorum->device_valid[device] = true;
        quorum->active_slot[device] = per_device[device].active_slot;
    }
    for (uint8_t a = 0U; a < 3U; ++a) {
        if (!valid[a]) continue;
        for (uint8_t b = (uint8_t)(a + 1U); b < 3U; ++b) {
            if (valid[b] && wear_state_equal(&per_device[a], &per_device[b])) {
                quorum->state = per_device[a];
                quorum->state.active_slot = per_device[a].active_slot;
                return AEGIS_OK;
            }
        }
    }
    (void)any_read_error;
    return AEGIS_ERR_JOURNAL_CORRUPT;
}

static aegis_err_t wear_commit_quorum(aegis_phys_hal_t *phal,
                                      const phys_wear_state_t *state,
                                      phys_wear_quorum_t *previous,
                                      bool initial) {
    uint8_t successes = 0U;
    for (uint8_t device = 0U; device < 3U; ++device) {
        uint8_t target = initial ? 0U :
            (previous->device_valid[device] ? (uint8_t)(1U - previous->active_slot[device]) : 0U);
        if (wear_write_device_slot(phal, device, target, state) == AEGIS_OK) {
            successes++;
            previous->device_valid[device] = true;
            previous->active_slot[device] = target;
        }
    }
    return (successes >= 2U) ? AEGIS_OK : AEGIS_ERR_WRITE_VERIFY_FAIL;
}

static aegis_err_t wear_ensure_initialized_3domain(aegis_phys_hal_t *phal,
                                                     const uint32_t *seed_counts) {
    phys_wear_quorum_t quorum;
    aegis_err_t err = wear_load_quorum(phal, &quorum);
    if (err == AEGIS_OK) {
        bool changed = false;
        if (seed_counts != NULL) {
            for (uint8_t i = 0U; i < AEGIS_NUM_BLOCKS; ++i) {
                if (seed_counts[i] > quorum.state.erase_count[i]) {
                    quorum.state.erase_count[i] = seed_counts[i];
                    changed = true;
                }
            }
        }
        if (!changed) return AEGIS_OK;
        if (quorum.state.generation == UINT32_MAX) return AEGIS_ERR_NO_SPARE;
        quorum.state.generation++;
        return wear_commit_quorum(phal, &quorum.state, &quorum, false);
    }

    /* Factory provisioning is the explicit destructive boundary. Require all
     * three devices to answer before creating a fresh 2-of-3 wear baseline. */
    for (uint8_t device = 0U; device < 3U; ++device) {
        uint8_t slot_wire[PHYS_WEAR_WIRE_BYTES];
        const uint16_t slot_addresses[2] = { PHYS_WEAR_SLOT0, PHYS_WEAR_SLOT1 };
        for (uint8_t slot = 0U; slot < 2U; ++slot) {
            if (wear_device_read(phal, device, slot_addresses[slot],
                                 slot_wire, sizeof(slot_wire)) != HW_OK) {
                return AEGIS_ERR_BUS_ERROR;
            }
            bool all_ff = true;
            bool all_zero = true;
            for (size_t i = 0U; i < sizeof(slot_wire); ++i) {
                if (slot_wire[i] != 0xFFU) all_ff = false;
                if (slot_wire[i] != 0x00U) all_zero = false;
            }
            if (!all_ff && !all_zero) {
                /* No quorum is not permission to erase unrecognised wear history. */
                return AEGIS_ERR_JOURNAL_CORRUPT;
            }
        }
    }
    phys_wear_state_t initial = {0};
    initial.generation = 0U;
    if (seed_counts != NULL) {
        for (uint8_t i = 0U; i < AEGIS_NUM_BLOCKS; ++i) initial.erase_count[i] = seed_counts[i];
    }
    memset(&quorum, 0, sizeof(quorum));
    return wear_commit_quorum(phal, &initial, &quorum, true);
}

static aegis_err_t wear_increment_before_erase_3domain(aegis_phys_hal_t *phal,
                                                        uint8_t block_id) {
    phys_wear_quorum_t quorum;
    aegis_err_t err = wear_load_quorum(phal, &quorum);
    if (err != AEGIS_OK) return err;
    if (quorum.state.generation == UINT32_MAX ||
        quorum.state.erase_count[block_id] == UINT32_MAX) return AEGIS_ERR_NO_SPARE;

    aegis_storage_t storage;
    aegis_fault_map_t committed_map;
    uint32_t healed_slots = 0U;
    aegis_phys_hal_bind_storage(phal, &storage);
    if (aegis_journal_load_storage(&storage, &committed_map, &healed_slots) == AEGIS_OK &&
        committed_map.erase_count[block_id] > quorum.state.erase_count[block_id]) {
        quorum.state.erase_count[block_id] = committed_map.erase_count[block_id];
    } else {
        quorum.state.erase_count[block_id]++;
    }
    quorum.state.generation++;
    return wear_commit_quorum(phal, &quorum.state, &quorum, false);
}

/* Journal-style copy-on-write: persist the increment into the inactive
 * metadata slot and verify it before issuing the destructive NOR erase.
 * A torn metadata update leaves the previous slot valid and the NOR untouched. */
static aegis_err_t wear_increment_before_erase(aegis_phys_hal_t *phal,
                                                uint8_t block_id) {
    if (phal != NULL && phal->three_domain) {
        return wear_increment_before_erase_3domain(phal, block_id);
    }
    phys_wear_state_t state;
    aegis_err_t err = wear_load(phal, &state);
    if (err != AEGIS_OK) return err;
    if (state.generation == UINT32_MAX ||
        state.erase_count[block_id] == UINT32_MAX) return AEGIS_ERR_NO_SPARE;

    /* Runtime relocation commits the incremented journal counter before the
     * physical erase. Reconcile that durable intent so this sidecar does not
     * count the same erase twice. Factory provisioning has a blank journal,
     * so its direct erase path increments the sidecar itself. */
    aegis_storage_t storage;
    aegis_fault_map_t committed_map;
    uint32_t healed_slots = 0U;
    aegis_phys_hal_bind_storage(phal, &storage);
    if (aegis_journal_load_storage(&storage, &committed_map, &healed_slots) == AEGIS_OK &&
        committed_map.erase_count[block_id] > state.erase_count[block_id]) {
        state.erase_count[block_id] = committed_map.erase_count[block_id];
    } else {
        state.erase_count[block_id]++;
    }
    state.generation++;
    uint8_t inactive_slot = (uint8_t)(1U - state.active_slot);
    err = wear_write_slot(phal, inactive_slot, &state);
    if (err == AEGIS_OK) state.active_slot = inactive_slot;
    return err;
}

static uint64_t phys_get_time_us(const void *ctx) {
    const aegis_phys_hal_t *phal = (const aegis_phys_hal_t *)ctx;
    if (phal == NULL || phal->nor == NULL || phal->nor->hw == NULL ||
        phal->nor->hw->get_time_us == NULL) return 0ULL;
    return phal->nor->hw->get_time_us(phal->nor->hw->ctx);
}

static uint32_t phys_get_erase_count(const void *ctx, uint8_t block_id) {
    const aegis_phys_hal_t *phal = (const aegis_phys_hal_t *)ctx;
    phys_wear_state_t state;
    if (phal == NULL || phal->fram == NULL || block_id >= AEGIS_NUM_BLOCKS) {
        return UINT32_MAX;
    }
    if (phal->three_domain) {
        phys_wear_quorum_t quorum;
        if (wear_load_quorum((aegis_phys_hal_t *)phal, &quorum) != AEGIS_OK) return UINT32_MAX;
        return quorum.state.erase_count[block_id];
    }
    if (wear_load((aegis_phys_hal_t *)phal, &state) != AEGIS_OK) return UINT32_MAX;
    return state.erase_count[block_id];
}

static uint32_t block_to_sector_addr(uint8_t block_id) {
    return ((uint32_t)PHYS_NOR_BASE_SECTOR + ((uint32_t)block_id * PHYS_NOR_SECTOR_STRIDE)) * W25Q16_SECTOR_SIZE;
}

void aegis_phys_hal_init(aegis_phys_hal_t *phal, w25q16_t *nor, mb85rs64v_t *fram) {
    if (phal == NULL) return;
    /* Initialize every optional callback and lab-only injection field as well. */
    memset(phal, 0, sizeof(*phal));
    phal->nor = nor;
    phal->fram = fram;
    phal->three_domain = false;
}

void aegis_phys_hal_init_3domain(aegis_phys_hal_t *phal, w25q16_t *nor,
                                  mb85rs64v_t *fram_spi3, mb85rs64v_t *fram_spi1,
                                  mb85rc64ta_t *fram_i2c) {
    if (phal == NULL) return;
    memset(phal, 0, sizeof(*phal));
    phal->nor = nor;
    phal->fram = fram_spi3;
    phal->fram_spi1 = fram_spi1;
    phal->fram_i2c = fram_i2c;
    phal->three_domain = true;
}

uint8_t aegis_phys_hal_three_domain_count(bool r0_ok, bool r1_ok, bool r2_ok) {
    return (uint8_t)((r0_ok ? 1U : 0U) + (r1_ok ? 1U : 0U) + (r2_ok ? 1U : 0U));
}

bool aegis_phys_hal_three_domain_quorum_ready(bool r0_ok, bool r1_ok, bool r2_ok) {
    return aegis_phys_hal_three_domain_count(r0_ok, r1_ok, r2_ok) >= 2U;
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
    /* Persist the wear increment before the NOR erase. If FRAM cannot commit
     * this metadata, do not consume an untracked erase cycle. */
    aegis_err_t wear_err = wear_increment_before_erase(phal, block_id);
    if (wear_err != AEGIS_OK) return wear_err;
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
    if (!phal || !out_bytes || slot >= AEGIS_FRAM_SLOTS ||
        len > PHYS_FRAM_SLOT_STRIDE || (!phal->three_domain && !phal->fram)) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (phal->three_domain) {
        uint8_t device = (uint8_t)(slot / 2U);
        uint8_t local_slot = (uint8_t)(slot % 2U);
        if ((device == 0U && !phal->fram) ||
            (device == 1U && !phal->fram_spi1) ||
            (device == 2U && !phal->fram_i2c)) {
            return AEGIS_ERR_INVALID_ARG;
        }
        addr = (uint16_t)(PHYS_FRAM_JOURNAL_BASE_ADDR +
                          ((uint16_t)local_slot * PHYS_FRAM_SLOT_STRIDE));
        st = (device == 0U) ? mb85rs64v_read(phal->fram, addr, out_bytes, len) :
             (device == 1U) ? mb85rs64v_read(phal->fram_spi1, addr, out_bytes, len) :
                              mb85rc64ta_read(phal->fram_i2c, addr, out_bytes, len);
    } else {
        addr = (uint16_t)(PHYS_FRAM_JOURNAL_BASE_ADDR + ((uint16_t)slot * PHYS_FRAM_SLOT_STRIDE));
        st = mb85rs64v_read(phal->fram, addr, out_bytes, len);
    }
    return map_hw_err(st);
}

aegis_err_t aegis_phys_hal_journal_write(aegis_phys_hal_t *phal, uint8_t slot,
                                         const uint8_t *in_bytes, size_t len) {
    uint16_t addr;
    uint8_t verify[AEGIS_JOURNAL_WIRE_BYTES];
    hw_status_t st;
    if (!phal || !in_bytes || slot >= AEGIS_FRAM_SLOTS ||
        len > PHYS_FRAM_SLOT_STRIDE || len > sizeof(verify)) {
        return AEGIS_ERR_INVALID_ARG;
    }
    uint8_t device = phal->three_domain ? (uint8_t)(slot / 2U) : 0U;
    uint8_t local_slot = phal->three_domain ? (uint8_t)(slot % 2U) : slot;
    if ((!phal->three_domain || device == 0U) && !phal->fram) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (phal->three_domain &&
        ((device == 1U && !phal->fram_spi1) || (device == 2U && !phal->fram_i2c))) {
        return AEGIS_ERR_INVALID_ARG;
    }
    addr = (uint16_t)(PHYS_FRAM_JOURNAL_BASE_ADDR + ((uint16_t)local_slot * PHYS_FRAM_SLOT_STRIDE));
    if (!phal->three_domain || device == 0U) {
        st = mb85rs64v_write(phal->fram, addr, in_bytes, len);
    } else if (device == 1U) {
        st = mb85rs64v_write(phal->fram_spi1, addr, in_bytes, len);
    } else {
        st = mb85rc64ta_write(phal->fram_i2c, addr, in_bytes, len);
    }
    if (st != HW_OK) return map_hw_err(st);
    if (!phal->three_domain || device == 0U) {
        st = mb85rs64v_read(phal->fram, addr, verify, len);
    } else if (device == 1U) {
        st = mb85rs64v_read(phal->fram_spi1, addr, verify, len);
    } else {
        st = mb85rc64ta_read(phal->fram_i2c, addr, verify, len);
    }
    if (st != HW_OK) return map_hw_err(st);
    return (memcmp(in_bytes, verify, len) == 0) ? AEGIS_OK : AEGIS_ERR_WRITE_VERIFY_FAIL;
}

aegis_err_t aegis_phys_hal_factory_reset_journal(aegis_phys_hal_t *phal) {
    uint8_t blank[AEGIS_JOURNAL_WIRE_BYTES];
    if (phal == NULL || phal->fram == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    /* If a previous firmware version stored wear counts only in the journal,
     * import the newest valid map before clearing the journal. Existing
     * dedicated metadata is merged monotonically with those counters. */
    aegis_storage_t existing_storage;
    aegis_fault_map_t existing_map;
    uint32_t healed_slots = 0U;
    const uint32_t *seed_counts = NULL;
    aegis_phys_hal_bind_storage(phal, &existing_storage);
    if (aegis_journal_load_storage(&existing_storage, &existing_map, &healed_slots) == AEGIS_OK) {
        seed_counts = existing_map.erase_count;
    }
    /* If the journal is not recoverable, the factory image is the explicit
     * destructive boundary: initialize counters from zero only when no valid
     * wear record exists. Existing valid wear metadata is always preserved. */
    aegis_err_t wear_err = wear_ensure_initialized(phal, seed_counts);
    if (wear_err != AEGIS_OK) return wear_err;
    memset(blank, 0xFF, sizeof(blank));
    for (uint8_t slot = 0U; slot < AEGIS_FRAM_SLOTS; ++slot) {
        aegis_err_t err = aegis_phys_hal_journal_write(phal, slot, blank, sizeof(blank));
        if (err != AEGIS_OK) {
            return err;
        }
    }
    return AEGIS_OK;
}

aegis_err_t aegis_phys_hal_factory_prepare_spares(aegis_phys_hal_t *phal) {
    if (phal == NULL || phal->nor == NULL || phal->fram == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    for (uint8_t block = (uint8_t)(5U + AEGIS_MAX_TASKS);
         block < AEGIS_NUM_BLOCKS; ++block) {
        aegis_err_t err = aegis_phys_hal_erase_block(phal, block);
        if (err != AEGIS_OK) return err;
        aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
        uint32_t stored_crc = 0U;
        err = aegis_phys_hal_read_block(phal, block, words, &stored_crc);
        if (err != AEGIS_OK) return err;
        if (stored_crc != UINT32_MAX) return AEGIS_ERR_WRITE_VERIFY_FAIL;
        for (uint8_t word = 0U; word < AEGIS_BLOCK_WORDS; ++word) {
            if (words[word].data != UINT64_MAX || words[word].ecc != 0xFFU) {
                return AEGIS_ERR_WRITE_VERIFY_FAIL;
            }
        }
        /* Each erase is a bounded 300 ms operation; service both watchdogs
         * only after the full erase/readback milestone has been verified. */
        if (phal->progress_callback != NULL) {
            phal->progress_callback(phal->progress_callback_ctx);
        }
    }
    return AEGIS_OK;
}

/* ---- Backend-neutral storage adapter (Package A) ---- */

static aegis_err_t phys_read_block_op(void *ctx, uint8_t block_id,
                                      aegis_ecc_word_t *out_words, uint32_t *out_crc) {
    aegis_phys_hal_t *phal = (aegis_phys_hal_t *)ctx;
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
    aegis_phys_fault_injection_t *fault = &phal->fault_injection;
    if (fault->enabled && fault->block_id == block_id && fault->transport_reads_remaining != 0U) {
        if (fault->transport_reads_remaining != UINT32_MAX) fault->transport_reads_remaining--;
        return fault->transport_error;
    }
#endif
    aegis_err_t err = aegis_phys_hal_read_block(phal, block_id, out_words, out_crc);
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
    if (err == AEGIS_OK && fault->enabled && fault->block_id == block_id &&
        fault->data_reads_remaining != 0U) {
        out_words[fault->word_index].data ^= fault->data_xor_mask;
        if (fault->data_reads_remaining != UINT32_MAX) fault->data_reads_remaining--;
        if (fault->data_reads_remaining == 0U && fault->transport_reads_remaining == 0U) {
            fault->enabled = false;
        }
    }
#endif
    return err;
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

static void phys_progress_checkpoint_op(void *ctx) {
    aegis_phys_hal_t *phal = (aegis_phys_hal_t *)ctx;
    if (phal != NULL && phal->progress_callback != NULL) {
        phal->progress_callback(phal->progress_callback_ctx);
    }
}

static aegis_err_t phys_restore_golden_block_op(void *ctx, const uint64_t *plain_words,
                                                  uint32_t expected_crc32c) {
    aegis_phys_hal_t *phal = (aegis_phys_hal_t *)ctx;
    aegis_ecc_word_t encoded[AEGIS_BLOCK_WORDS];
    if (phal == NULL || plain_words == NULL ||
        aegis_crc32c((const uint8_t *)plain_words,
                     AEGIS_BLOCK_WORDS * sizeof(uint64_t)) != expected_crc32c) {
        return AEGIS_ERR_INVALID_ARG;
    }
    for (uint8_t i = 0U; i < AEGIS_BLOCK_WORDS; ++i) {
        encoded[i].data = plain_words[i];
        encoded[i].ecc = aegis_hamming7264_encode(plain_words[i]);
    }
    bool was_unlocked = phal->golden_write_unlocked;
    phal->golden_write_unlocked = true;
    aegis_err_t err = aegis_phys_hal_erase_block(phal, AEGIS_GOLDEN_BLOCK_ID);
    if (err == AEGIS_OK) {
        err = aegis_phys_hal_write_block(phal, AEGIS_GOLDEN_BLOCK_ID,
                                         encoded, expected_crc32c);
    }
    phal->golden_write_unlocked = was_unlocked;
    return err;
}

static const aegis_storage_ops_t g_phys_storage_ops = {
    phys_read_block_op,
    phys_erase_block_op,
    phys_write_block_op,
    phys_journal_read_op,
    phys_journal_write_op,
    NULL, /* journal_slot_is_blank: falls back to reading 0xFF pattern from FRAM */
    phys_get_erase_count, /* durable FRAM wear metadata, separate from journal slots */
    phys_get_time_us, /* monotonic target time from the STM32 SysTick phase */
    NULL, /* add_time_us */
    NULL, /* reset_runtime */
    phys_progress_checkpoint_op,
    phys_restore_golden_block_op
};

void aegis_phys_hal_set_progress_callback(aegis_phys_hal_t *phal,
                                          void (*callback)(void *ctx),
                                          void *callback_ctx) {
    if (phal == NULL) return;
    phal->progress_callback = callback;
    phal->progress_callback_ctx = callback_ctx;
}

void aegis_phys_hal_bind_storage(aegis_phys_hal_t *phal, aegis_storage_t *out_storage) {
    if (!out_storage) {
        return;
    }
    out_storage->ops = &g_phys_storage_ops;
    out_storage->ctx = phal;
}

#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
void aegis_phys_hal_fault_clear(aegis_phys_hal_t *phal) {
    if (phal != NULL) memset(&phal->fault_injection, 0, sizeof(phal->fault_injection));
}

aegis_err_t aegis_phys_hal_fault_inject_data_xor(aegis_phys_hal_t *phal, uint8_t block_id,
                                                  uint8_t word_index, uint64_t xor_mask,
                                                  uint32_t reads_remaining) {
    if (phal == NULL || block_id >= AEGIS_NUM_BLOCKS || word_index >= AEGIS_BLOCK_WORDS ||
        xor_mask == 0U || reads_remaining == 0U) return AEGIS_ERR_INVALID_ARG;
    memset(&phal->fault_injection, 0, sizeof(phal->fault_injection));
    phal->fault_injection.enabled = true;
    phal->fault_injection.block_id = block_id;
    phal->fault_injection.word_index = word_index;
    phal->fault_injection.data_xor_mask = xor_mask;
    phal->fault_injection.data_reads_remaining = reads_remaining;
    return AEGIS_OK;
}

aegis_err_t aegis_phys_hal_fault_inject_transport(aegis_phys_hal_t *phal, uint8_t block_id,
                                                   aegis_err_t error, uint32_t reads_remaining) {
    if (phal == NULL || block_id >= AEGIS_NUM_BLOCKS || reads_remaining == 0U ||
        (error != AEGIS_ERR_BUS_ERROR && error != AEGIS_ERR_TIMEOUT)) return AEGIS_ERR_INVALID_ARG;
    memset(&phal->fault_injection, 0, sizeof(phal->fault_injection));
    phal->fault_injection.enabled = true;
    phal->fault_injection.block_id = block_id;
    phal->fault_injection.transport_error = error;
    phal->fault_injection.transport_reads_remaining = reads_remaining;
    return AEGIS_OK;
}
#endif
