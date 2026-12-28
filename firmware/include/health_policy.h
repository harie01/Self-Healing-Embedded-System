/* Watchdog servicing policy for one engine health cycle (host-testable; used by main.c). */
#ifndef AEGISMEM_HEALTH_POLICY_H
#define AEGISMEM_HEALTH_POLICY_H

#include <stdbool.h>
#include "aegismem_engine.h"

/* Returns true when the watchdog may be serviced for this cycle.
 *  - OK, not crashed: servicing allowed (includes degraded-but-alive shedding).
 *  - NO_SPARE in SYS_FAIL_CLOSED: servicing allowed. The controller is alive and reporting
 *    an explicit, observable failure; stopping servicing would create a reset loop.
 *  - Crashed state or any other engine error: servicing forbidden, so the watchdog resets the MCU. */
bool aegis_health_cycle_may_service_watchdog(aegis_err_t tick_rc, aegis_sys_state_t state);

/* Boot result usable by the health cycle: OK, or NO_SPARE (fail-closed, still diagnosable). */
bool aegis_boot_result_is_usable(aegis_err_t boot_rc);

#endif