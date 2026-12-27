#ifndef AEGISMEM_JOURNAL_H
#define AEGISMEM_JOURNAL_H

#include "aegismem_types.h"
#include "aegismem_hal.h"

uint32_t aegis_journal_compute_crc(const aegis_fault_map_t *map);
bool     aegis_journal_is_valid(const aegis_fault_map_t *map);

/* Read-only load: selects an exact 2-of-3 quorum across three replicas with two alternating slots each. */
aegis_err_t aegis_journal_load(aegis_sim_hal_t *hal, aegis_fault_map_t *out_map, uint32_t *healed_slots);

/* Commit a new generation to inactive replica slots; preserve the prior generation and require a 2-of-3 quorum. */
aegis_err_t aegis_journal_commit(aegis_sim_hal_t *hal, aegis_fault_map_t *map);

#endif /* AEGISMEM_JOURNAL_H */
