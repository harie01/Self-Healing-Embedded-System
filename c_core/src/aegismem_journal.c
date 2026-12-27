#include "aegismem_journal.h"
#include "aegismem_ecc.h"
#include <string.h>

uint32_t aegis_journal_compute_crc(const aegis_fault_map_t *map) {
    if (map == NULL) {
        return 0U;
    }
    /* Compute CRC32C over all fields preceding record_crc32c */
    size_t len = offsetof(aegis_fault_map_t, record_crc32c);
    return aegis_crc32c((const uint8_t *)map, len);
}

bool aegis_journal_is_valid(const aegis_fault_map_t *map) {
    if (map == NULL) {
        return false;
    }
    if (map->magic != AEGIS_FAULT_MAP_MAGIC) {
        return false;
    }
    if (map->phase != 1U) {
        return false;
    }
    return aegis_journal_compute_crc(map) == map->record_crc32c;
}

aegis_err_t aegis_journal_load(aegis_sim_hal_t *hal, aegis_fault_map_t *out_map, uint32_t *healed_slots) {
    if (hal == NULL || out_map == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }

    aegis_fault_map_t copies[AEGIS_TMR_COPIES];
    bool valid[AEGIS_TMR_COPIES];
    uint32_t best_seq = 0U;
    int best_idx = -1;

    for (uint8_t s = 0U; s < AEGIS_TMR_COPIES; ++s) {
        memset(&copies[s], 0, sizeof(copies[s]));
        aegis_err_t err = aegis_hal_fram_read(hal, s, &copies[s]);
        valid[s] = (err == AEGIS_OK) && aegis_journal_is_valid(&copies[s]);
        if (valid[s]) {
            if (best_idx < 0 || (int32_t)(copies[s].seq_num - best_seq) > 0) {
                best_seq = copies[s].seq_num;
                best_idx = (int)s;
            }
        }
    }

    if (best_idx < 0) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }

    *out_map = copies[best_idx];

    /* Auto-heal any invalid or stale FRAM slot */
    uint32_t healed = 0U;
    for (uint8_t s = 0U; s < AEGIS_TMR_COPIES; ++s) {
        if (!valid[s] || copies[s].seq_num != best_seq) {
            if (aegis_hal_fram_write(hal, s, out_map) == AEGIS_OK) {
                healed++;
            }
        }
    }
    if (healed_slots != NULL) {
        *healed_slots = healed;
    }
    return AEGIS_OK;
}

aegis_err_t aegis_journal_commit(aegis_sim_hal_t *hal, aegis_fault_map_t *map) {
    if (hal == NULL || map == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }

    /* Normalize all struct padding bytes to 0 before computing CRC32C */
    map->_pad[0] = 0U;
    map->_pad[1] = 0U;
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        map->tasks[t]._pad[0] = 0U;
        map->tasks[t]._pad[1] = 0U;
        map->tasks[t]._pad[2] = 0U;
    }

    map->magic = AEGIS_FAULT_MAP_MAGIC;
    map->phase = 1U;
    map->seq_num++;
    map->record_crc32c = aegis_journal_compute_crc(map);

    uint8_t written = 0U;
    aegis_err_t last_err = AEGIS_OK;

    /*
     * Sequential TMR commit:
     * - Power cut during slot 0: slots 1 & 2 still hold intact previous seq_num.
     * - Power cut during slot 1: slot 0 holds intact new seq_num, slot 2 holds intact prev.
     * - Power cut during slot 2: slots 0 & 1 hold intact new seq_num.
     * In ALL cases, at least 2 slots remain valid and aegis_journal_load recovers cleanly!
     */
    for (uint8_t s = 0U; s < AEGIS_TMR_COPIES; ++s) {
        aegis_err_t err = aegis_hal_fram_write(hal, s, map);
        if (err == AEGIS_OK) {
            written++;
        } else {
            last_err = err;
            if (err == AEGIS_ERR_POWER_CUT) {
                /* Stop committing remaining slots on power loss */
                return AEGIS_ERR_POWER_CUT;
            }
        }
    }

    return (written > 0U) ? AEGIS_OK : last_err;
}
