#ifndef AEGISMEM_ENGINE_H
#define AEGISMEM_ENGINE_H

#include "aegismem_types.h"
#include "aegismem_storage.h"
#ifndef AEGIS_TARGET_NO_SIM
#include "aegismem_hal.h"
#endif

typedef struct {
    aegis_engine_mode_t mode;
    aegis_storage_t     storage; /* Backend-neutral storage interface (Package A) */
    aegis_fault_map_t   map;
    aegis_metrics_t     metrics;
    uint8_t             last_fault_block;
    uint8_t             last_fault_type;
    uint16_t            telemetry_seq;
    uint32_t            golden_ref_crc;
#ifndef AEGIS_TARGET_NO_SIM
    aegis_sim_hal_t     hal; /* Embedded storage for legacy host single-instance API only. */
    aegis_sim_hal_t    *hal_ref;
    uint64_t            task_ref_images[AEGIS_MAX_TASKS][AEGIS_BLOCK_WORDS];
    uint32_t            task_ref_crc[AEGIS_MAX_TASKS];
    uint64_t            golden_ref_image[AEGIS_BLOCK_WORDS];
#endif
} aegis_engine_t;

/* Backend-neutral target & host APIs (Package A) */
aegis_err_t aegis_engine_cold_boot_storage(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                           const aegis_storage_t *storage, uint32_t golden_ref_crc);
aegis_err_t aegis_engine_factory_init_storage(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                              const aegis_storage_t *storage);
aegis_err_t aegis_engine_boot_recover(aegis_engine_t *eng);
uint32_t aegis_engine_default_golden_crc(void);
aegis_err_t aegis_engine_tick(aegis_engine_t *eng, aegis_telemetry_pkt_t *out_pkt);

#ifndef AEGIS_TARGET_NO_SIM
/* Legacy simulator APIs preserved verbatim for existing host tests & experiments */
aegis_err_t aegis_engine_init(aegis_engine_t *eng, aegis_engine_mode_t mode, uint32_t block_endurance);
aegis_err_t aegis_engine_factory_init_with_hal(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                               aegis_sim_hal_t *persistent_hal, uint32_t block_endurance);
aegis_err_t aegis_engine_cold_boot(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                   aegis_sim_hal_t *persistent_hal);
#endif

/* Encode & verify compact 20-byte binary delta-telemetry packet */
aegis_err_t aegis_encode_telemetry(aegis_engine_t *eng, aegis_telemetry_pkt_t *out_pkt);
bool        aegis_verify_telemetry(const aegis_telemetry_pkt_t *pkt);

/* Helper queries */
uint8_t aegis_count_blocks_in_state(const aegis_engine_t *eng, aegis_block_state_t state);
bool    aegis_is_telemetry_alive(const aegis_engine_t *eng);

#endif /* AEGISMEM_ENGINE_H */
