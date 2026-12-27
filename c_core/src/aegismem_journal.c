#include "aegismem_journal.h"
#include "aegismem_ecc.h"
#include <string.h>

typedef struct {
    bool valid;
    uint8_t slot;
    aegis_fault_map_t map;
} journal_replica_t;

uint32_t aegis_journal_compute_crc(const aegis_fault_map_t *map) {
    if (map == NULL) {
        return 0U;
    }
    return aegis_crc32c((const uint8_t *)map, offsetof(aegis_fault_map_t, record_crc32c));
}

static bool journal_map_fields_valid(const aegis_fault_map_t *map) {
    if (map == NULL || map->magic != AEGIS_FAULT_MAP_MAGIC || map->phase != 1U ||
        map->sys_state > SYS_CRASHED || map->block_state[AEGIS_GOLDEN_BLOCK_ID] != BLOCK_GOLDEN) {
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
            task->backup_block == AEGIS_GOLDEN_BLOCK_ID ||
            task->backup_block >= AEGIS_NUM_BLOCKS ||
            task->active_block == task->backup_block || task->mode > TASK_CRASHED) {
            return false;
        }
        if (task->mode == TASK_GOLDEN_FALLBACK) {
            if (task->active_block != AEGIS_GOLDEN_BLOCK_ID) {
                return false;
            }
        } else if (task->active_block == AEGIS_GOLDEN_BLOCK_ID) {
            return false;
        }

        for (uint8_t other = 0U; other < t; ++other) {
            const aegis_reloc_entry_t *prior = &map->tasks[other];
            if (task->backup_block == prior->backup_block) {
                return false; /* A persistent backup must have one owner. */
            }
            bool task_running = task->mode == TASK_NORMAL || task->mode == TASK_RELOCATED;
            bool prior_running = prior->mode == TASK_NORMAL || prior->mode == TASK_RELOCATED;
            if ((task_running && task->active_block == prior->backup_block) ||
                (prior_running && prior->active_block == task->backup_block) ||
                (task_running && prior_running && task->active_block == prior->active_block)) {
                return false; /* No active/backup aliasing or duplicate live mappings. */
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

/* Serial-number arithmetic: returns 1 if a is newer, -1 if b is newer,
 * 0 if equal, and 2 for the undefined half-range case. */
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

static uint8_t replica_slot(uint8_t replica, uint8_t slot_in_replica) {
    return (uint8_t)(replica * AEGIS_JOURNAL_SLOTS_PER_REPLICA + slot_in_replica);
}

static bool maps_equal(const aegis_fault_map_t *a, const aegis_fault_map_t *b) {
    if (a->magic != b->magic || a->seq_num != b->seq_num ||
        a->phase != b->phase || a->sys_state != b->sys_state ||
        a->record_crc32c != b->record_crc32c ||
        memcmp(a->block_state, b->block_state, sizeof(a->block_state)) != 0 ||
        memcmp(a->fail_count, b->fail_count, sizeof(a->fail_count)) != 0) {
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

static void read_replica(aegis_sim_hal_t *hal, uint8_t replica,
                         journal_replica_t *out, bool *any_valid) {
    aegis_fault_map_t records[AEGIS_JOURNAL_SLOTS_PER_REPLICA];
    bool valid[AEGIS_JOURNAL_SLOTS_PER_REPLICA] = { false, false };

    out->valid = false;
    out->slot = 0U;
    memset(&out->map, 0, sizeof(out->map));

    for (uint8_t s = 0U; s < AEGIS_JOURNAL_SLOTS_PER_REPLICA; ++s) {
        uint8_t physical_slot = replica_slot(replica, s);
        aegis_err_t err = aegis_hal_fram_read(hal, physical_slot, &records[s]);
        valid[s] = (err == AEGIS_OK) && aegis_journal_is_valid(&records[s]);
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
            return; /* same generation with conflicting valid content */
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
    /* Ambiguous half-range generation difference deliberately fails closed. */
}

aegis_err_t aegis_journal_load(aegis_sim_hal_t *hal, aegis_fault_map_t *out_map,
                               uint32_t *healed_slots) {
    if (hal == NULL || out_map == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }

    journal_replica_t replicas[AEGIS_TMR_COPIES];
    bool any_valid = false;
    for (uint8_t r = 0U; r < AEGIS_TMR_COPIES; ++r) {
        read_replica(hal, r, &replicas[r], &any_valid);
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
            if (winner >= 0 && !maps_equal(&replicas[(uint8_t)winner].map, &replicas[i].map)) {
                return AEGIS_ERR_JOURNAL_CORRUPT;
            }
            winner = (int)i;
        }
    }

    if (winner < 0) {
        (void)any_valid;
        if (healed_slots != NULL) {
            *healed_slots = 0U;
        }
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }

    *out_map = replicas[(uint8_t)winner].map;
    /* Boot is read-only. Damaged replicas are repaired only by a later
     * committed transaction; silently rewriting them here is not safe. */
    if (healed_slots != NULL) {
        *healed_slots = 0U;
    }
    return AEGIS_OK;
}

static int choose_inactive_slot(aegis_sim_hal_t *hal, uint8_t replica) {
    journal_replica_t current;
    bool any_valid = false;
    read_replica(hal, replica, &current, &any_valid);
    if (!current.valid) {
        return any_valid ? -1 : 0;
    }
    return (int)(1U - current.slot);
}

aegis_err_t aegis_journal_commit(aegis_sim_hal_t *hal, aegis_fault_map_t *map) {
    if (hal == NULL || map == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }

    aegis_fault_map_t current;
    aegis_err_t load_err = aegis_journal_load(hal, &current, NULL);
    bool blank = true;

    if (load_err == AEGIS_OK) {
        map->seq_num = current.seq_num + 1U;
    } else {
        /* Blank media is not the same as media containing only corrupt records. */
        for (uint8_t slot = 0U; slot < AEGIS_FRAM_SLOTS; ++slot) {
            if (hal->fram_slots[slot].initialized) {
                blank = false;
                break;
            }
        }
        if (!blank) {
            return AEGIS_ERR_JOURNAL_CORRUPT;
        }
        map->seq_num++;
    }

    map->_pad[0] = 0U;
    map->_pad[1] = 0U;
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        map->tasks[t]._pad[0] = 0U;
        map->tasks[t]._pad[1] = 0U;
        map->tasks[t]._pad[2] = 0U;
    }
    map->magic = AEGIS_FAULT_MAP_MAGIC;
    map->phase = 1U;
    map->record_crc32c = aegis_journal_compute_crc(map);
    if (!journal_map_fields_valid(map)) {
        return AEGIS_ERR_INVALID_ARG;
    }

    uint8_t committed_replicas = 0U;
    aegis_err_t last_error = AEGIS_ERR_JOURNAL_CORRUPT;

    for (uint8_t replica = 0U; replica < AEGIS_TMR_COPIES; ++replica) {
        int target = choose_inactive_slot(hal, replica);
        if (target < 0) {
            last_error = AEGIS_ERR_JOURNAL_CORRUPT;
            continue;
        }

        uint8_t physical_slot = replica_slot(replica, (uint8_t)target);
        aegis_err_t err = aegis_hal_fram_write(hal, physical_slot, map);
        if (err == AEGIS_OK) {
            committed_replicas++;
        } else {
            last_error = err;
            if (err == AEGIS_ERR_POWER_CUT) {
                return AEGIS_ERR_POWER_CUT;
            }
        }
    }

    return (committed_replicas >= 2U) ? AEGIS_OK : last_error;
}
