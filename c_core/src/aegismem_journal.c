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

bool aegis_journal_is_valid(const aegis_fault_map_t *map) {
    if (map == NULL || map->magic != AEGIS_FAULT_MAP_MAGIC || map->phase != 1U) {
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
    return memcmp(a, b, sizeof(*a)) == 0;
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
        for (uint8_t slot = 0U; slot < AEGIS_FRAM_SLOTS; ++slot) {
            aegis_fault_map_t record;
            if (aegis_hal_fram_read(hal, slot, &record) == AEGIS_OK &&
                aegis_journal_is_valid(&record)) {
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
