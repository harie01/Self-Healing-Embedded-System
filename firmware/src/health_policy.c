#include "health_policy.h"

static bool recovery_map_advanced(const aegis_fault_map_t *before,
                                  const aegis_fault_map_t *after) {
    uint8_t i;

    if (before == NULL || after == NULL) {
        return false;
    }

    if (before->sys_state != after->sys_state) {
        return true;
    }

    for (i = 0U; i < AEGIS_NUM_BLOCKS; ++i) {
        if (before->block_state[i] != after->block_state[i] ||
            before->fail_count[i] != after->fail_count[i] ||
            before->erase_count[i] != after->erase_count[i]) {
            return true;
        }
    }

    for (i = 0U; i < AEGIS_MAX_TASKS; ++i) {
        const aegis_reloc_entry_t *old_task = &before->tasks[i];
        const aegis_reloc_entry_t *new_task = &after->tasks[i];

        if (old_task->task_id != new_task->task_id ||
            old_task->priority != new_task->priority ||
            old_task->active_block != new_task->active_block ||
            old_task->backup_block != new_task->backup_block ||
            old_task->mode != new_task->mode ||
            old_task->expected_crc32c != new_task->expected_crc32c ||
            old_task->version != new_task->version) {
            return true;
        }
    }

    return false;
}

bool aegis_health_cycle_may_service_watchdog(
    aegis_err_t tick_rc,
    aegis_sys_state_t state,
    const aegis_fault_map_t *before,
    const aegis_fault_map_t *after) {
    if (tick_rc == AEGIS_OK) {
        return state != SYS_CRASHED;
    }
    if (tick_rc == AEGIS_ERR_NO_SPARE) {
        /* Explicit fail-closed is a terminal diagnostic mode, not a recovery loop. */
        return state == SYS_FAIL_CLOSED;
    }
    if (tick_rc == AEGIS_ERR_RECOVERY_PENDING) {
        const bool recoverable_state =
            state == SYS_RELOCATING || state == SYS_DEGRADED ||
            state == SYS_FAIL_CLOSED;
        return recoverable_state && recovery_map_advanced(before, after);
    }
    return false;
}

bool aegis_boot_result_is_usable(aegis_err_t boot_rc) {
    return boot_rc == AEGIS_OK || boot_rc == AEGIS_ERR_NO_SPARE ||
           boot_rc == AEGIS_ERR_RECOVERY_PENDING;
}
