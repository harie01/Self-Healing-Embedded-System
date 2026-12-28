#include "health_policy.h"

bool aegis_health_cycle_may_service_watchdog(aegis_err_t tick_rc, aegis_sys_state_t state) {
    if (tick_rc == AEGIS_OK) {
        return state != SYS_CRASHED;
    }
    if (tick_rc == AEGIS_ERR_NO_SPARE) {
        return state == SYS_FAIL_CLOSED;
    }
    return false;
}
bool aegis_boot_result_is_usable(aegis_err_t boot_rc) {
    return boot_rc == AEGIS_OK || boot_rc == AEGIS_ERR_NO_SPARE;
}
