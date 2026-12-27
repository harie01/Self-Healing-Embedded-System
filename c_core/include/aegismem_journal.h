#ifndef AEGISMEM_JOURNAL_H
#define AEGISMEM_JOURNAL_H

#include "aegismem_types.h"
#include "aegismem_hal.h"

uint32_t aegis_journal_compute_crc(const aegis_fault_map_t *map);
bool     aegis_journal_is_valid(const aegis_fault_map_t *map);

/* Loads latest valid committed Fault Map across 3 TMR FRAM slots and auto-heals any stale/corrupt slot */
aegis_err_t aegis_journal_load(aegis_sim_hal_t *hal, aegis_fault_map_t *out_map, uint32_t *healed_slots);

/* Two-phase / sequential TMR atomic commit: increments seq_num, seals CRC, writes all 3 slots safely */
aegis_err_t aegis_journal_commit(aegis_sim_hal_t *hal, aegis_fault_map_t *map);

#endif /* AEGISMEM_JOURNAL_H */
