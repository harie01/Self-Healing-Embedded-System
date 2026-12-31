#ifndef AEGISMEM_JOURNAL_H
#define AEGISMEM_JOURNAL_H

#include "aegismem_types.h"
#include "aegismem_storage.h"
#ifndef AEGIS_TARGET_NO_SIM
#include "aegismem_hal.h"
#endif

uint32_t aegis_journal_compute_crc(const aegis_fault_map_t *map);
bool     aegis_journal_is_valid(const aegis_fault_map_t *map);

/* Package D: explicit fixed-endian versioned wire codec (192 B/slot, no raw struct cast). */
aegis_err_t aegis_journal_encode_wire(const aegis_fault_map_t *map,
                                      uint8_t out_wire[AEGIS_JOURNAL_WIRE_BYTES]);
aegis_err_t aegis_journal_decode_wire(const uint8_t in_wire[AEGIS_JOURNAL_WIRE_BYTES],
                                      aegis_fault_map_t *out_map);

/* Backend-neutral journal operations (Package A). */
aegis_err_t aegis_journal_load_storage(const aegis_storage_t *storage,
                                       aegis_fault_map_t *out_map,
                                       uint32_t *healed_slots);
aegis_err_t aegis_journal_commit_storage(const aegis_storage_t *storage,
                                         aegis_fault_map_t *map);
/* Read-only 2-of-3 journal quorum preflight. Physical failure-domain independence depends on board-HAL mapping; B2-M uses three distinct FRAM dies and bus paths, with shared MCU/supply common-mode risks. */
aegis_err_t aegis_journal_validate_quorum_storage(const aegis_storage_t *storage);

#ifndef AEGIS_TARGET_NO_SIM
/* Legacy simulator wrappers preserved for existing host tests. */
aegis_err_t aegis_journal_load(aegis_sim_hal_t *hal, aegis_fault_map_t *out_map, uint32_t *healed_slots);
aegis_err_t aegis_journal_commit(aegis_sim_hal_t *hal, aegis_fault_map_t *map);
#endif

#endif /* AEGISMEM_JOURNAL_H */
