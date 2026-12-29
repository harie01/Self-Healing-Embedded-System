/* Watchdog servicing policy for one engine health cycle (host-testable; used by main.c). */
#ifndef AEGISMEM_HEALTH_POLICY_H
#define AEGISMEM_HEALTH_POLICY_H

#include <stdbool.h>
#include "aegismem_engine.h"

/* Returns true when the watchdog may be serviced for this cycle.
 *  - OK, not crashed: servicing allowed (includes degraded-but-alive shedding).
 *  - NO_SPARE in SYS_FAIL_CLOSED: servicing allowed; diagnostics remain alive.
 *  - RECOVERY_PENDING in SYS_RELOCATING/SYS_DEGRADED: one bounded step was durably recorded;
 *    servicing is safe before the next spare candidate is attempted.
 *  - Crashed state or any other engine error: servicing forbidden, so the watchdog resets the MCU. */
bool aegis_health_cycle_may_service_watchdog(aegis_err_t tick_rc, aegis_sys_state_t state);

/* Boot result usable by the health cycle: OK, NO_SPARE, or bounded RECOVERY_PENDING. */
bool aegis_boot_result_is_usable(aegis_err_t boot_rc);

#endif