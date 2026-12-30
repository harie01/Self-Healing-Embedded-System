#include "aegismem_engine.h"
#include "aegismem_ecc.h"
#include "aegismem_journal.h"
#include <stdio.h>
#include <string.h>

/*
 * Static zero-heap C ABI wrapper for Python ctypes experiment harness.
 * Uses a single static engine instance so even the FFI boundary uses zero malloc().
 */
static aegis_engine_t g_engine;
/* Host-side NVM image is separate from controller state and survives cold-boot reconstruction. */
static aegis_sim_hal_t g_persistent_nvm;

int aegis_ffi_init(int mode, uint32_t block_endurance) {
    return (int)aegis_engine_factory_init_with_hal(&g_engine, (aegis_engine_mode_t)mode,
                                                   &g_persistent_nvm, block_endurance);
}

int aegis_ffi_boot_recover(void) {
    return (int)aegis_engine_boot_recover(&g_engine);
}

int aegis_ffi_cold_boot(void) {
    /* The reference image is test-oracle state, not volatile controller state.
     * Preserve it across engine reconstruction so post-boot checks still compare
     * recovered media against the original factory image. */
    uint64_t saved_ref_images[AEGIS_MAX_TASKS][AEGIS_BLOCK_WORDS];
    uint32_t saved_ref_crc[AEGIS_MAX_TASKS];
    aegis_engine_mode_t saved_mode = g_engine.mode;
    memcpy(saved_ref_images, g_engine.task_ref_images, sizeof(saved_ref_images));
    memcpy(saved_ref_crc, g_engine.task_ref_crc, sizeof(saved_ref_crc));
    aegis_err_t result = aegis_engine_cold_boot(&g_engine, saved_mode, &g_persistent_nvm);
    memcpy(g_engine.task_ref_images, saved_ref_images, sizeof(saved_ref_images));
    memcpy(g_engine.task_ref_crc, saved_ref_crc, sizeof(saved_ref_crc));
    return (int)result;
}

int aegis_ffi_tick(void) {
    aegis_telemetry_pkt_t pkt;
    return (int)aegis_engine_tick(&g_engine, &pkt);
}

int aegis_ffi_inject_stuck(uint8_t block_id, uint8_t word_idx, uint64_t stuck0, uint64_t stuck1) {
    return (int)aegis_hal_inject_stuck_at(g_engine.hal_ref, block_id, word_idx, stuck0, stuck1);
}

int aegis_ffi_inject_transient(uint8_t block_id, uint8_t word_idx, uint64_t data_flip, uint8_t ecc_flip) {
    return (int)aegis_hal_inject_transient_flip(g_engine.hal_ref, block_id, word_idx, data_flip, ecc_flip);
}

int aegis_ffi_inject_fram_corrupt(uint8_t slot, uint32_t byte_offset, uint8_t xor_mask) {
    return (int)aegis_hal_inject_fram_corrupt(g_engine.hal_ref, slot, (size_t)byte_offset, xor_mask);
}

void aegis_ffi_arm_power_cut(int32_t ops_until_cut) {
    aegis_hal_arm_power_cut(g_engine.hal_ref, ops_until_cut);
}

int aegis_ffi_get_sys_state(void) {
    return (int)g_engine.map.sys_state;
}

int aegis_ffi_is_telemetry_alive(void) {
    return aegis_is_telemetry_alive(&g_engine) ? 1 : 0;
}

uint8_t aegis_ffi_get_task_active_block(uint8_t task_id) {
    if (task_id >= AEGIS_MAX_TASKS) {
        return 0xFFU;
    }
    return g_engine.map.tasks[task_id].active_block;
}

uint8_t aegis_ffi_get_task_mode(uint8_t task_id) {
    if (task_id >= AEGIS_MAX_TASKS) {
        return 0xFFU;
    }
    return g_engine.map.tasks[task_id].mode;
}

uint8_t aegis_ffi_get_block_state(uint8_t block_id) {
    if (block_id >= AEGIS_NUM_BLOCKS) {
        return 0xFFU;
    }
    return g_engine.map.block_state[block_id];
}

void aegis_ffi_get_metrics(aegis_metrics_t *out_metrics) {
    if (out_metrics != NULL) {
        *out_metrics = g_engine.metrics;
    }
}

uint32_t aegis_ffi_get_sizeof_engine(void) {
    return (uint32_t)sizeof(aegis_engine_t);
}

uint32_t aegis_ffi_get_sizeof_fault_map(void) {
    return (uint32_t)sizeof(aegis_fault_map_t);
}

uint32_t aegis_ffi_get_telemetry_pkt_size(void) {
    return (uint32_t)AEGIS_TELEMETRY_PKT_SIZE;
}

uint32_t aegis_ffi_get_journal_wire_bytes(void) {
    return (uint32_t)(AEGIS_FRAM_SLOTS * AEGIS_JOURNAL_WIRE_BYTES);
}


/* Host experiment hooks: verify logical task contents against the factory image. */
int aegis_ffi_verify_task_block(uint8_t task_id, uint8_t block_id) {
    aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
    uint32_t stored_crc = 0U;
    if (task_id >= AEGIS_MAX_TASKS || block_id >= AEGIS_NUM_BLOCKS ||
        g_engine.storage.ops == NULL || g_engine.storage.ops->read_block == NULL) {
        return 0;
    }
    if (g_engine.storage.ops->read_block(g_engine.storage.ctx, block_id, words, &stored_crc) != AEGIS_OK ||
        stored_crc != g_engine.task_ref_crc[task_id]) {
        return 0;
    }
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        /* Compare raw payload bytes: the benchmark must not let its verifier
         * silently ECC-correct a baseline that does not use SECDED. */
        if (words[w].data != g_engine.task_ref_images[task_id][w] ||
            words[w].ecc != aegis_hamming7264_encode(g_engine.task_ref_images[task_id][w])) {
            return 0;
        }
    }
    return 1;
}


/* Verify the application-visible record through the real ECC/CRC read path.
 * This is the correct integrity oracle for AegisMem when a raw stored bit is
 * correctable. Baseline comparisons continue to use the raw verifier above. */
int aegis_ffi_verify_task_data(uint8_t task_id) {
    uint8_t record[AEGIS_RECORD_BYTES];
    if (task_id >= AEGIS_MAX_TASKS ||
        aegis_engine_read_record(&g_engine, task_id, record) != AEGIS_OK) {
        return 0;
    }
    for (uint8_t word = 0U; word < AEGIS_BLOCK_WORDS; ++word) {
        uint64_t reference = g_engine.task_ref_images[task_id][word];
        for (uint8_t byte = 0U; byte < 8U; ++byte) {
            uint8_t expected = (uint8_t)(reference >> (8U * byte));
            if (record[(size_t)word * 8U + byte] != expected) {
                return 0;
            }
        }
    }
    return 1;
}

uint64_t aegis_ffi_get_task_reference_word(uint8_t task_id, uint8_t word_idx) {
    if (task_id >= AEGIS_MAX_TASKS || word_idx >= AEGIS_BLOCK_WORDS) {
        return 0ULL;
    }
    return g_engine.task_ref_images[task_id][word_idx];
}

uint32_t aegis_ffi_get_block_erase_count(uint8_t block_id) {
    if (block_id >= AEGIS_NUM_BLOCKS || g_engine.hal_ref == NULL) {
        return 0U;
    }
    return g_engine.hal_ref->blocks[block_id].erase_count;
}

uint64_t aegis_ffi_get_sim_time_us(void) {
    return (g_engine.hal_ref != NULL) ? g_engine.hal_ref->sim_time_us : 0ULL;
}

#ifdef AEGIS_BUILD_CLI
int main(void) {
    aegis_telemetry_pkt_t pkt;
    (void)aegis_engine_init(&g_engine, AEGIS_MODE_AEGISMEM, 100000U);
    printf("AegisMem C99 Engine Initialized (sizeof(engine)=%zu B, sizeof(fault_map)=%zu B, telemetry_pkt=%u B)\n",
           sizeof(aegis_engine_t), sizeof(aegis_fault_map_t), AEGIS_TELEMETRY_PKT_SIZE);
    (void)aegis_hal_inject_stuck_at(g_engine.hal_ref, 1U, 0U, 0xFFULL, 0ULL);
    (void)aegis_engine_tick(&g_engine, &pkt);
    printf("After Block 1 stuck-at-0 fault: sys_state=%u, task0_block=%u, dead_blocks=%u, pkt_valid=%d\n",
           g_engine.map.sys_state,
           g_engine.map.tasks[0].active_block,
           aegis_count_blocks_in_state(&g_engine, BLOCK_DEAD),
           aegis_verify_telemetry(&pkt) ? 1 : 0);
    return 0;
}
#endif
