#include "aegismem_journal.h"
#include "aegismem_ecc.h"
#include <string.h>

#define WIRE_PAYLOAD_LEN 166U /* bytes [8..173]: seq_num..tasks..32-bit erase counters */

typedef struct {
    bool valid;
    uint8_t slot;
    aegis_fault_map_t map;
} journal_replica_t;

static void put_le16(uint8_t *dst, uint16_t v) {
    dst[0] = (uint8_t)(v & 0xFFU);
    dst[1] = (uint8_t)((v >> 8U) & 0xFFU);
}

static uint16_t get_le16(const uint8_t *src) {
    return (uint16_t)((uint16_t)src[0] | (uint16_t)((uint16_t)src[1] << 8U));
}

static void put_le32(uint8_t *dst, uint32_t v) {
    dst[0] = (uint8_t)(v & 0xFFU);
    dst[1] = (uint8_t)((v >> 8U) & 0xFFU);
    dst[2] = (uint8_t)((v >> 16U) & 0xFFU);
    dst[3] = (uint8_t)((v >> 24U) & 0xFFU);
}

static uint32_t get_le32(const uint8_t *src) {
    return ((uint32_t)src[0]) |
           ((uint32_t)src[1] << 8U) |
           ((uint32_t)src[2] << 16U) |
           ((uint32_t)src[3] << 24U);
}

uint32_t aegis_journal_compute_crc(const aegis_fault_map_t *map) {
    if (map == NULL) {
        return 0U;
    }
    return aegis_crc32c((const uint8_t *)map, offsetof(aegis_fault_map_t, record_crc32c));
}

static bool journal_map_fields_valid(const aegis_fault_map_t *map) {
    if (map == NULL || map->magic != AEGIS_FAULT_MAP_MAGIC || map->phase != 1U ||
        map->sys_state > SYS_FAIL_CLOSED || map->sys_state == SYS_RESERVED_LEGACY_5 || map->block_state[AEGIS_GOLDEN_BLOCK_ID] != BLOCK_GOLDEN) {
        return false;
    }
    for (uint8_t b = 1U; b < AEGIS_NUM_BLOCKS; ++b) {
        if (map->block_state[b] > BLOCK_DEAD) {
            return false;
        }
    }
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        const aegis_reloc_entry_t *task = &map->tasks[t];
        if (task->task_id != t || task->priority < TASK_PRIO_CRITICAL ||
            task->priority > TASK_PRIO_OPTIONAL || task->active_block >= AEGIS_NUM_BLOCKS ||
            task->active_block == AEGIS_GOLDEN_BLOCK_ID ||
            task->mode > TASK_FAILED_CLOSED || task->mode == TASK_RESERVED_LEGACY_3) {
            return false;
        }
        if (task->mode == TASK_SHED) {
            if (task->backup_block != AEGIS_INVALID_BLOCK) return false;
            continue;
        }
        if (task->backup_block == AEGIS_GOLDEN_BLOCK_ID ||
            task->backup_block >= AEGIS_NUM_BLOCKS ||
            task->active_block == task->backup_block) {
            return false;
        }

        for (uint8_t other = 0U; other < t; ++other) {
            const aegis_reloc_entry_t *prior = &map->tasks[other];
            if (prior->mode != TASK_SHED && task->backup_block == prior->backup_block) {
                return false;
            }
            bool task_running = task->mode == TASK_NORMAL || task->mode == TASK_RELOCATED;
            bool prior_running = prior->mode == TASK_NORMAL || prior->mode == TASK_RELOCATED;
            if ((task_running && prior_running && task->active_block == prior->active_block) ||
                (task_running && task->active_block == prior->backup_block) ||
                (prior_running && prior->active_block == task->backup_block)) {
                return false;
            }
        }
    }
    return true;
}

bool aegis_journal_is_valid(const aegis_fault_map_t *map) {
    if (!journal_map_fields_valid(map)) {
        return false;
    }
    return aegis_journal_compute_crc(map) == map->record_crc32c;
}

aegis_err_t aegis_journal_encode_wire(const aegis_fault_map_t *map,
                                      uint8_t out_wire[AEGIS_JOURNAL_WIRE_BYTES]) {
    if (map == NULL || out_wire == NULL || !journal_map_fields_valid(map)) {
        return AEGIS_ERR_INVALID_ARG;
    }
    memset(out_wire, 0, AEGIS_JOURNAL_WIRE_BYTES);

    put_le32(&out_wire[0], AEGIS_FAULT_MAP_MAGIC);
    put_le16(&out_wire[4], (uint16_t)AEGIS_JOURNAL_FORMAT_VERSION);
    put_le16(&out_wire[6], (uint16_t)WIRE_PAYLOAD_LEN);
    put_le32(&out_wire[8], map->seq_num);
    out_wire[12] = map->phase;
    out_wire[13] = map->sys_state;
    memcpy(&out_wire[14], map->block_state, AEGIS_NUM_BLOCKS);
    memcpy(&out_wire[30], map->fail_count, AEGIS_NUM_BLOCKS);

    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        size_t base = 46U + ((size_t)t * 16U);
        const aegis_reloc_entry_t *task = &map->tasks[t];
        out_wire[base + 0U] = task->task_id;
        out_wire[base + 1U] = task->priority;
        out_wire[base + 2U] = task->active_block;
        out_wire[base + 3U] = task->backup_block;
        out_wire[base + 4U] = task->mode;
        put_le32(&out_wire[base + 8U], task->expected_crc32c);
        put_le32(&out_wire[base + 12U], task->version);
    }

    for (uint8_t b = 0U; b < AEGIS_NUM_BLOCKS; ++b) {
        put_le32(&out_wire[110U + ((size_t)b * 4U)], map->erase_count[b]);
    }

    /* Bytes 174..183 are reserved and zero-filled for future format extensions. */
    uint32_t wire_crc = aegis_crc32c(out_wire, 184U);
    put_le32(&out_wire[184], wire_crc);
    put_le32(&out_wire[188], AEGIS_JOURNAL_COMMIT_MARKER);
    return AEGIS_OK;
}

aegis_err_t aegis_journal_decode_wire(const uint8_t in_wire[AEGIS_JOURNAL_WIRE_BYTES],
                                      aegis_fault_map_t *out_map) {
    if (in_wire == NULL || out_map == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    if (get_le32(&in_wire[188]) != AEGIS_JOURNAL_COMMIT_MARKER) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }
    if (get_le32(&in_wire[0]) != AEGIS_FAULT_MAP_MAGIC) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }
    if (get_le16(&in_wire[4]) != (uint16_t)AEGIS_JOURNAL_FORMAT_VERSION) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }
    if (get_le16(&in_wire[6]) != (uint16_t)WIRE_PAYLOAD_LEN) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }
    if (aegis_crc32c(in_wire, 184U) != get_le32(&in_wire[184])) {
        return AEGIS_ERR_CRC_MISMATCH;
    }

    memset(out_map, 0, sizeof(*out_map));
    out_map->magic = AEGIS_FAULT_MAP_MAGIC;
    out_map->seq_num = get_le32(&in_wire[8]);
    out_map->phase = in_wire[12];
    out_map->sys_state = in_wire[13];
    memcpy(out_map->block_state, &in_wire[14], AEGIS_NUM_BLOCKS);
    memcpy(out_map->fail_count, &in_wire[30], AEGIS_NUM_BLOCKS);

    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        size_t base = 46U + ((size_t)t * 16U);
        aegis_reloc_entry_t *task = &out_map->tasks[t];
        task->task_id = in_wire[base + 0U];
        task->priority = in_wire[base + 1U];
        task->active_block = in_wire[base + 2U];
        task->backup_block = in_wire[base + 3U];
        task->mode = in_wire[base + 4U];
        task->expected_crc32c = get_le32(&in_wire[base + 8U]);
        task->version = get_le32(&in_wire[base + 12U]);
    }

    for (uint8_t b = 0U; b < AEGIS_NUM_BLOCKS; ++b) {
        out_map->erase_count[b] = get_le32(&in_wire[110U + ((size_t)b * 4U)]);
    }

    out_map->record_crc32c = aegis_journal_compute_crc(out_map);
    if (!journal_map_fields_valid(out_map)) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }
    return AEGIS_OK;
}

static int compare_generation(uint32_t a, uint32_t b) {
    uint32_t delta = a - b;
    if (delta == 0U) {
        return 0;
    }
    if (delta == 0x80000000U) {
        return 2;
    }
    return (delta < 0x80000000U) ? 1 : -1;
}

/*
 * read_replica() has already selected the newest valid slot in each replica.
 * The global newest among those three is therefore the newest valid record in
 * all six physical slots, without issuing a second FRAM read sweep.
 */
static aegis_err_t find_newest_valid_generation(
        const journal_replica_t replicas[AEGIS_TMR_COPIES],
        const bool any_valid[AEGIS_TMR_COPIES],
        uint32_t *out_sequence) {
    int newest = -1;

    if (replicas == NULL || any_valid == NULL || out_sequence == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }

    for (uint8_t i = 0U; i < AEGIS_TMR_COPIES; ++i) {
        if (any_valid[i] && !replicas[i].valid) {
            return AEGIS_ERR_JOURNAL_CORRUPT;
        }
        if (!replicas[i].valid) {
            continue;
        }
        bool dominates_all = true;
        for (uint8_t j = 0U; j < AEGIS_TMR_COPIES; ++j) {
            if (!replicas[j].valid) {
                continue;
            }
            int order = compare_generation(replicas[i].map.seq_num,
                                           replicas[j].map.seq_num);
            if (order == 2) {
                return AEGIS_ERR_JOURNAL_CORRUPT;
            }
            if (order == -1) {
                dominates_all = false;
            }
        }
        if (dominates_all) {
            if (newest >= 0 &&
                replicas[(uint8_t)newest].map.seq_num != replicas[i].map.seq_num) {
                return AEGIS_ERR_JOURNAL_CORRUPT;
            }
            newest = (int)i;
        }
    }

    if (newest < 0) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }
    *out_sequence = replicas[(uint8_t)newest].map.seq_num;
    return AEGIS_OK;
}

static uint8_t replica_slot(uint8_t replica, uint8_t slot_in_replica) {
    return (uint8_t)(replica * AEGIS_JOURNAL_SLOTS_PER_REPLICA + slot_in_replica);
}

static bool maps_equal(const aegis_fault_map_t *a, const aegis_fault_map_t *b) {
    if (a->magic != b->magic || a->seq_num != b->seq_num ||
        a->phase != b->phase || a->sys_state != b->sys_state ||
        a->record_crc32c != b->record_crc32c ||
        memcmp(a->block_state, b->block_state, sizeof(a->block_state)) != 0 ||
        memcmp(a->fail_count, b->fail_count, sizeof(a->fail_count)) != 0 ||
        memcmp(a->erase_count, b->erase_count, sizeof(a->erase_count)) != 0) {
        return false;
    }
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        const aegis_reloc_entry_t *x = &a->tasks[t];
        const aegis_reloc_entry_t *y = &b->tasks[t];
        if (x->task_id != y->task_id || x->priority != y->priority ||
            x->active_block != y->active_block || x->backup_block != y->backup_block ||
            x->mode != y->mode || x->expected_crc32c != y->expected_crc32c ||
            x->version != y->version) {
            return false;
        }
    }
    return true;
}

static bool slot_bytes_are_blank(const uint8_t wire[AEGIS_JOURNAL_WIRE_BYTES]) {
    for (size_t i = 0U; i < AEGIS_JOURNAL_WIRE_BYTES; ++i) {
        if (wire[i] != 0xFFU) {
            return false;
        }
    }
    return true;
}

static __attribute__((noinline)) void read_replica(const aegis_storage_t *storage, uint8_t replica,
                         journal_replica_t *out, bool *any_valid) {
    aegis_fault_map_t records[AEGIS_JOURNAL_SLOTS_PER_REPLICA];
    bool valid[AEGIS_JOURNAL_SLOTS_PER_REPLICA] = { false, false };

    out->valid = false;
    out->slot = 0U;
    memset(&out->map, 0, sizeof(out->map));

    for (uint8_t s = 0U; s < AEGIS_JOURNAL_SLOTS_PER_REPLICA; ++s) {
        uint8_t physical_slot = replica_slot(replica, s);
        uint8_t wire[AEGIS_JOURNAL_WIRE_BYTES];
        aegis_err_t err = storage->ops->journal_read(storage->ctx, physical_slot, wire, sizeof(wire));
        if (err == AEGIS_OK) {
            valid[s] = (aegis_journal_decode_wire(wire, &records[s]) == AEGIS_OK);
        }
        if (valid[s] && any_valid != NULL) {
            *any_valid = true;
        }
    }

    if (!valid[0] && !valid[1]) {
        return;
    }
    if (valid[0] && !valid[1]) {
        out->valid = true;
        out->slot = 0U;
        out->map = records[0];
        return;
    }
    if (!valid[0] && valid[1]) {
        out->valid = true;
        out->slot = 1U;
        out->map = records[1];
        return;
    }

    int order = compare_generation(records[0].seq_num, records[1].seq_num);
    if (order == 0) {
        if (!maps_equal(&records[0], &records[1])) {
            return;
        }
        out->valid = true;
        out->slot = 0U;
        out->map = records[0];
    } else if (order == 1) {
        out->valid = true;
        out->slot = 0U;
        out->map = records[0];
    } else if (order == -1) {
        out->valid = true;
        out->slot = 1U;
        out->map = records[1];
    }
}

static void storage_progress_checkpoint(const aegis_storage_t *storage) {
    if (storage != NULL && storage->ops != NULL &&
        storage->ops->progress_checkpoint != NULL) {
        storage->ops->progress_checkpoint(storage->ctx);
    }
}

static aegis_err_t load_storage_internal(
        const aegis_storage_t *storage,
        aegis_fault_map_t *out_map,
        uint32_t *healed_slots,
        journal_replica_t out_replicas[AEGIS_TMR_COPIES],
        bool out_any_valid[AEGIS_TMR_COPIES]) {
    if (storage == NULL || storage->ops == NULL ||
        storage->ops->journal_read == NULL || out_map == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }

    journal_replica_t replicas[AEGIS_TMR_COPIES];
    bool any_valid[AEGIS_TMR_COPIES] = { false, false, false };
    if (healed_slots != NULL) {
        *healed_slots = 0U;
    }

    for (uint8_t r = 0U; r < AEGIS_TMR_COPIES; ++r) {
        read_replica(storage, r, &replicas[r], &any_valid[r]);
    }

    int winner = -1;
    for (uint8_t i = 0U; i < AEGIS_TMR_COPIES; ++i) {
        if (!replicas[i].valid) {
            continue;
        }
        uint8_t votes = 0U;
        for (uint8_t j = 0U; j < AEGIS_TMR_COPIES; ++j) {
            if (replicas[j].valid && maps_equal(&replicas[i].map, &replicas[j].map)) {
                votes++;
            }
        }
        if (votes >= 2U) {
            if (winner >= 0 &&
                !maps_equal(&replicas[(uint8_t)winner].map, &replicas[i].map)) {
                return AEGIS_ERR_JOURNAL_CORRUPT;
            }
            winner = (int)i;
        }
    }

    if (winner < 0) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }

    *out_map = replicas[(uint8_t)winner].map;
    if (out_replicas != NULL && out_any_valid != NULL) {
        for (uint8_t r = 0U; r < AEGIS_TMR_COPIES; ++r) {
            out_replicas[r] = replicas[r];
            out_any_valid[r] = any_valid[r];
        }
    }
    return AEGIS_OK;
}

aegis_err_t aegis_journal_validate_quorum_storage(const aegis_storage_t *storage) {
    aegis_fault_map_t current;
    if (storage == NULL || storage->ops == NULL || storage->ops->journal_read == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    /* This is deliberately read-only: no repair or write is allowed during preflight. */
    return load_storage_internal(storage, &current, NULL, NULL, NULL);
}

aegis_err_t aegis_journal_load_storage(const aegis_storage_t *storage,
                                       aegis_fault_map_t *out_map,
                                       uint32_t *healed_slots) {
    aegis_err_t err = load_storage_internal(storage, out_map, healed_slots, NULL, NULL);
    if (err == AEGIS_OK) storage_progress_checkpoint(storage);
    return err;
}

/*
 * Restore one physical replica to the current quorum record before publishing
 * a new generation. A newer unquorate record is replaced in its slot; a lagging
 * replica is updated in its inactive slot. The current two-vote quorum is thus
 * retained if this repair is interrupted.
 */
static aegis_err_t heal_replica_to_map(const aegis_storage_t *storage,
                                       uint8_t replica,
                                       journal_replica_t *state,
                                       bool any_valid,
                                       const aegis_fault_map_t *committed,
                                       const uint8_t committed_wire[AEGIS_JOURNAL_WIRE_BYTES]) {
    int target;
    uint8_t physical_slot;
    uint8_t verify[AEGIS_JOURNAL_WIRE_BYTES];
    aegis_fault_map_t decoded;

    if (state->valid && maps_equal(&state->map, committed)) {
        return AEGIS_OK;
    }
    if (!state->valid) {
        if (any_valid) {
            return AEGIS_ERR_JOURNAL_CORRUPT;
        }
        target = 0;
    } else {
        int order = compare_generation(state->map.seq_num, committed->seq_num);
        if (order == 2) {
            return AEGIS_ERR_JOURNAL_CORRUPT;
        }
        target = (order >= 0) ? (int)state->slot : (int)(1U - state->slot);
    }

    physical_slot = replica_slot(replica, (uint8_t)target);
    aegis_err_t write_err = storage->ops->journal_write(storage->ctx, physical_slot,
                                                         committed_wire,
                                                         AEGIS_JOURNAL_WIRE_BYTES);
    if (write_err != AEGIS_OK) {
        return write_err;
    }

    aegis_err_t read_err = storage->ops->journal_read(storage->ctx, physical_slot,
                                                       verify, sizeof(verify));
    if (read_err == AEGIS_ERR_POWER_CUT ||
        read_err == AEGIS_ERR_TIMEOUT ||
        read_err == AEGIS_ERR_BUS_ERROR) {
        return read_err;
    }
    if (read_err != AEGIS_OK || memcmp(committed_wire, verify, sizeof(verify)) != 0) {
        return AEGIS_ERR_WRITE_VERIFY_FAIL;
    }
    if (aegis_journal_decode_wire(verify, &decoded) != AEGIS_OK ||
        !maps_equal(&decoded, committed)) {
        return AEGIS_ERR_WRITE_VERIFY_FAIL;
    }

    state->valid = true;
    state->slot = (uint8_t)target;
    state->map = *committed;
    return AEGIS_OK;
}

aegis_err_t aegis_journal_commit_storage(const aegis_storage_t *storage,
                                         aegis_fault_map_t *map) {
    if (storage == NULL || storage->ops == NULL ||
        storage->ops->journal_read == NULL || storage->ops->journal_write == NULL ||
        map == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }

    aegis_fault_map_t current;
    journal_replica_t replicas[AEGIS_TMR_COPIES];
    bool replica_any_valid[AEGIS_TMR_COPIES] = { false, false, false };
    bool replica_usable[AEGIS_TMR_COPIES] = { true, true, true };
    aegis_err_t load_err = load_storage_internal(storage, &current, NULL,
                                                   replicas, replica_any_valid);
    bool blank = true;
    aegis_err_t last_error = AEGIS_ERR_JOURNAL_CORRUPT;
    aegis_fault_map_t candidate = *map;

    if (load_err == AEGIS_OK) {
        uint32_t newest_sequence = 0U;
        uint8_t committed_wire[AEGIS_JOURNAL_WIRE_BYTES];
        aegis_err_t scan_err = find_newest_valid_generation(replicas,
                                                             replica_any_valid,
                                                             &newest_sequence);
        if (scan_err != AEGIS_OK) {
            return scan_err;
        }
        aegis_err_t encode_current = aegis_journal_encode_wire(&current, committed_wire);
        if (encode_current != AEGIS_OK) {
            return encode_current;
        }
        /* Heal only divergent replicas; the normal steady-state path adds no FRAM writes. */
        for (uint8_t replica = 0U; replica < AEGIS_TMR_COPIES; ++replica) {
            aegis_err_t heal_err = heal_replica_to_map(storage, replica,
                                                        &replicas[replica],
                                                        replica_any_valid[replica],
                                                        &current, committed_wire);
            if (heal_err == AEGIS_ERR_POWER_CUT) {
                /* A real interruption aborts this transaction; never hide it
                 * by continuing to publish a later generation. */
                return heal_err;
            }
            if (heal_err != AEGIS_OK) {
                /*
                 * A replica that cannot be repaired is excluded from this
                 * generation. The remaining two replicas still form the
                 * required quorum; one permanently failed FRAM slot must not
                 * disable journal progress for the whole node.
                 */
                replica_usable[replica] = false;
                last_error = heal_err;
            }
        }
        candidate.seq_num = newest_sequence + 1U;
    } else {
        if (load_err != AEGIS_ERR_JOURNAL_CORRUPT) {
            return load_err;
        }
        for (uint8_t slot = 0U; slot < AEGIS_FRAM_SLOTS; ++slot) {
            if (storage->ops->journal_slot_is_blank != NULL) {
                bool is_blank = false;
                if (storage->ops->journal_slot_is_blank(storage->ctx, slot, &is_blank) != AEGIS_OK || !is_blank) {
                    blank = false;
                    break;
                }
            } else {
                uint8_t probe[AEGIS_JOURNAL_WIRE_BYTES];
                aegis_err_t read_err = storage->ops->journal_read(storage->ctx, slot, probe, sizeof(probe));
                if (read_err != AEGIS_OK) {
                    return read_err;
                }
                if (!slot_bytes_are_blank(probe)) {
                    blank = false;
                    break;
                }
            }
        }
        if (!blank) {
            return AEGIS_ERR_JOURNAL_CORRUPT;
        }
        candidate.seq_num++;
    }

    candidate._pad[0] = 0U;
    candidate._pad[1] = 0U;
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        candidate.tasks[t]._pad[0] = 0U;
        candidate.tasks[t]._pad[1] = 0U;
        candidate.tasks[t]._pad[2] = 0U;
    }
    candidate.magic = AEGIS_FAULT_MAP_MAGIC;
    candidate.phase = 1U;
    candidate.record_crc32c = aegis_journal_compute_crc(&candidate);

    uint8_t wire[AEGIS_JOURNAL_WIRE_BYTES];
    aegis_err_t enc_err = aegis_journal_encode_wire(&candidate, wire);
    if (enc_err != AEGIS_OK) {
        return enc_err;
    }

    uint8_t committed_replicas = 0U;

    for (uint8_t replica = 0U; replica < AEGIS_TMR_COPIES; ++replica) {
        if (!replica_usable[replica]) {
            continue;
        }
        int target = (load_err == AEGIS_OK)
                         ? (int)(1U - replicas[replica].slot)
                         : 0;
        uint8_t physical_slot = replica_slot(replica, (uint8_t)target);
        aegis_err_t err = storage->ops->journal_write(storage->ctx, physical_slot, wire, sizeof(wire));
        if (err == AEGIS_OK) {
            uint8_t verify[AEGIS_JOURNAL_WIRE_BYTES];
            aegis_err_t read_err = storage->ops->journal_read(storage->ctx, physical_slot, verify, sizeof(verify));
            if (read_err == AEGIS_ERR_POWER_CUT) {
                return AEGIS_ERR_POWER_CUT;
            }
            if (read_err == AEGIS_OK && memcmp(wire, verify, sizeof(wire)) == 0) {
                committed_replicas++;
            } else {
                last_error = (read_err == AEGIS_ERR_TIMEOUT || read_err == AEGIS_ERR_BUS_ERROR)
                                 ? read_err
                                 : AEGIS_ERR_WRITE_VERIFY_FAIL;
            }
        } else {
            last_error = err;
            if (err == AEGIS_ERR_POWER_CUT) {
                return AEGIS_ERR_POWER_CUT;
            }
        }
    }

    if (committed_replicas >= 2U) {
        *map = candidate;
        storage_progress_checkpoint(storage);
        return AEGIS_OK;
    }
    return last_error;
}

#ifndef AEGIS_TARGET_NO_SIM
aegis_err_t aegis_journal_load(aegis_sim_hal_t *hal, aegis_fault_map_t *out_map,
                               uint32_t *healed_slots) {
    aegis_storage_t st;
    if (hal == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    aegis_sim_hal_bind_storage(hal, &st);
    return aegis_journal_load_storage(&st, out_map, healed_slots);
}

aegis_err_t aegis_journal_commit(aegis_sim_hal_t *hal, aegis_fault_map_t *map) {
    aegis_storage_t st;
    if (hal == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    aegis_sim_hal_bind_storage(hal, &st);
    return aegis_journal_commit_storage(&st, map);
}
#endif
