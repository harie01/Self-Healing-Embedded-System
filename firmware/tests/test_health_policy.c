/* Host tests for the firmware watchdog servicing policy. */
#include <stdio.h>
#include "health_policy.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (cond) { printf("[PASS] %s\n", msg); } else { printf("[FAIL] %s\n", msg); failures++; } } while (0)

int main(void) {
    CHECK(aegis_health_cycle_may_service_watchdog(AEGIS_OK, SYS_NORMAL), "healthy cycle services the watchdog");
    CHECK(aegis_health_cycle_may_service_watchdog(AEGIS_OK, SYS_DEGRADED), "degraded but alive cycle services the watchdog");
    CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_OK, SYS_CRASHED), "crashed controller must not service the watchdog");
    CHECK(aegis_health_cycle_may_service_watchdog(AEGIS_ERR_NO_SPARE, SYS_FAIL_CLOSED), "fail-closed keeps the watchdog serviced (no reset loop)");
    CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_ERR_NO_SPARE, SYS_CRASHED), "NO_SPARE on a crashed controller must not service");
    CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_ERR_CRC_MISMATCH, SYS_NORMAL), "engine CRC error must not service the watchdog");
    CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_ERR_POWER_CUT, SYS_NORMAL), "power-cut error must not service the watchdog");
    CHECK(aegis_boot_result_is_usable(AEGIS_OK), "clean boot is usable");
    CHECK(aegis_boot_result_is_usable(AEGIS_ERR_NO_SPARE), "boot with explicit fail-closed stays usable (no reset loop)");
    CHECK(!aegis_boot_result_is_usable(AEGIS_ERR_JOURNAL_CORRUPT), "corrupt journal is not usable");
    printf("Summary: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}