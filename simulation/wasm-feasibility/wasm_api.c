/* Narrow feasibility-test API around one instance of the real AegisMem C engine. */
#include <stdint.h>
#include "aegismem_engine.h"
#include "aegismem_hal.h"

static aegis_engine_t g_eng;
static aegis_sim_hal_t g_nvm;
static aegis_telemetry_pkt_t g_pkt;
static uint8_t g_initialized;

int32_t api_init(uint32_t mode) {
    g_initialized = 0U;
    aegis_err_t rc = aegis_engine_factory_init_with_hal(
        &g_eng, (aegis_engine_mode_t)mode, &g_nvm, 100000U);
    if (rc == AEGIS_OK) {
        g_initialized = 1U;
    }
    return (int32_t)rc;
}

int32_t api_tick(void) {
    if (g_initialized == 0U) return -1;
    return (int32_t)aegis_engine_tick(&g_eng, &g_pkt);
}

int32_t api_inject_stuck(uint32_t block, uint32_t word, uint64_t s0, uint64_t s1) {
    if (g_initialized == 0U || block >= AEGIS_NUM_BLOCKS || word >= AEGIS_BLOCK_WORDS) return -1;
    return (int32_t)aegis_hal_inject_stuck_at(
        &g_nvm, (uint8_t)block, (uint8_t)word, s0, s1);
}

int32_t api_sys_state(void) {
    return g_initialized ? (int32_t)g_eng.map.sys_state : -1;
}

int32_t api_task_mode(uint32_t task) {
    if (g_initialized == 0U || task >= AEGIS_MAX_TASKS) return -1;
    return (int32_t)g_eng.map.tasks[task].mode;
}

int32_t api_task_active(uint32_t task) {
    if (g_initialized == 0U || task >= AEGIS_MAX_TASKS) return -1;
    return (int32_t)g_eng.map.tasks[task].active_block;
}

int32_t api_telemetry_alive(void) {
    return g_initialized ? (aegis_is_telemetry_alive(&g_eng) ? 1 : 0) : 0;
}
