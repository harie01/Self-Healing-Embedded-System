/* Progress-gated watchdog servicing policy (host-testable and used by main.c). */
#ifndef AEGISMEM_HEALTH_POLICY_H
#define AEGISMEM_HEALTH_POLICY_H

#include <stdbool.h>
#include "aegismem_engine.h"

/*
 * A RECOVERY_PENDING cycle may service WDI only if the persistent logical
 * recovery map changed during that exact engine tick. The comparison excludes
 * journal sequence/CRC and padding: a metadata rewrite alone is not progress.
 *
 * before/after are snapshots of aegis_fault_map_t taken immediately around
 * aegis_engine_tick(). They may be NULL for non-pending return codes.
 */
bool aegis_health_cycle_may_service_watchdog(
    aegis_err_t tick_rc,
    aegis_sys_state_t state,
    const aegis_fault_map_t *before,
    const aegis_fault_map_t *after);

/* Boot result usable by the health cycle: OK, NO_SPARE, or bounded RECOVERY_PENDING. */
bool aegis_boot_result_is_usable(aegis_err_t boot_rc);

#endif
