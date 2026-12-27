#ifndef AEGISMEM_ENGINE_H
#define AEGISMEM_ENGINE_H

#include "aegismem_types.h"
#include "aegismem_hal.h"

typedef struct {
    aegis_engine_mode_t mode;
    aegis_sim_hal_t     hal; /* Embedded storage for the legacy single-instance API. */
    aegis_sim_hal_t    *hal_ref; /* Optional external NVM image that survives controller reconstruction. */
    aegis_fault_map_t   map;
    aegis_metrics_t     metrics;
    uint8_t             last_fault_block;
    uint8_t             last_fault_type;
    uint16_t            telemetry_seq;
    /* Immutable reference images for tasks (models protected read-only golden ROM / ground-verified image) */
    uint64_t            task_ref_images[AEGIS_MAX_TASKS][AEGIS_BLOCK_WORDS];
    uint32_t            task_ref_crc[AEGIS_MAX_TASKS];
    uint64_t            golden_ref_image[AEGIS_BLOCK_WORDS];
    uint32_t            golden_ref_crc;
} aegis_engine_t;

aegis_err_t aegis_engine_init(aegis_engine_t *eng, aegis_engine_mode_t mode, uint32_t block_endurance);

/* Factory-provision a caller-owned NVM image. The caller must retain it across controller resets. */
aegis_err_t aegis_engine_factory_init_with_hal(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                               aegis_sim_hal_t *persistent_hal, uint32_t block_endurance);

/* Reconstruct volatile controller state from an existing NVM image and resume interrupted recovery. */
aegis_err_t aegis_engine_cold_boot(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                   aegis_sim_hal_t *persistent_hal);

/* Reload the journal into the current controller object; read-only and does not reconstruct controller SRAM. */
aegis_err_t aegis_engine_boot_recover(aegis_engine_t *eng);

/* Execute one operational tick: scrub, detect, isolate, relocate, and emit telemetry */
aegis_err_t aegis_engine_tick(aegis_engine_t *eng, aegis_telemetry_pkt_t *out_pkt);

/* Encode & verify compact 20-byte binary delta-telemetry packet */
aegis_err_t aegis_encode_telemetry(aegis_engine_t *eng, aegis_telemetry_pkt_t *out_pkt);
bool        aegis_verify_telemetry(const aegis_telemetry_pkt_t *pkt);

/* Helper queries */
uint8_t aegis_count_blocks_in_state(const aegis_engine_t *eng, aegis_block_state_t state);
bool    aegis_is_telemetry_alive(const aegis_engine_t *eng);

#endif /* AEGISMEM_ENGINE_H */
