/* Host tests for the progress-gated firmware watchdog servicing policy. */
#include <stdio.h>
#include "health_policy.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (cond) { printf("[PASS] %s\n", msg); } else { printf("[FAIL] %s\n", msg); failures++; } } while (0)

int main(void) {
    aegis_fault_map_t before = {0};
    aegis_fault_map_t after = {0};

    CHECK(aegis_health_cycle_may_service_watchdog(AEGIS_OK, SYS_NORMAL, NULL, NULL),
          "healthy cycle services the watchdog");
    CHECK(aegis_health_cycle_may_service_watchdog(AEGIS_OK, SYS_DEGRADED, NULL, NULL),
          "degraded but alive cycle services the watchdog");
    CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_OK, SYS_CRASHED, NULL, NULL),
          "crashed controller must not service the watchdog");
    CHECK(aegis_health_cycle_may_service_watchdog(AEGIS_ERR_NO_SPARE, SYS_FAIL_CLOSED, NULL, NULL),
          "explicit fail-closed keeps diagnostics alive");
    CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_ERR_NO_SPARE, SYS_CRASHED, NULL, NULL),
          "NO_SPARE on a crashed controller must not service");
    CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_ERR_CRC_MISMATCH, SYS_NORMAL, NULL, NULL),
          "engine CRC error must not service the watchdog");
    CHECK(!aegis_health_cycle_may_service_watchdog(AEGIS_ERR_POWER_CUT, SYS_NORMAL, NULL, NULL),
          "power-cut error must not service the watchdog");

    before.sys_state = SYS_RELOCATING;
    after = before;
    after.block_state[7] = BLOCK_DEAD;
    after.fail_count[7] = 1U;
    CHECK(aegis_health_cycle_may_service_watchdog(
              AEGIS_ERR_RECOVERY_PENDING, SYS_RELOCATING, &before, &after),
          "pending cycle with a newly quarantined spare services WDI");

    after = before;
    CHECK(!aegis_health_cycle_may_service_watchdog(
              AEGIS_ERR_RECOVERY_PENDING, SYS_RELOCATING, &before, &after),
          "repeated pending cycle with no logical progress withholds WDI");

    after = before;
    after.seq_num++;
    after.record_crc32c++;
    CHECK(!aegis_health_cycle_may_service_watchdog(
              AEGIS_ERR_RECOVERY_PENDING, SYS_RELOCATING, &before, &after),
          "sequence and CRC churn alone do not count as recovery progress");

    after = before;
    after.erase_count[9]++;
    CHECK(aegis_health_cycle_may_service_watchdog(
              AEGIS_ERR_RECOVERY_PENDING, SYS_RELOCATING, &before, &after),
          "durable erase-intent advancement counts as progress");

    after = before;
    after.tasks[0].active_block = 9U;
    after.tasks[0].version++;
    CHECK(aegis_health_cycle_may_service_watchdog(
              AEGIS_ERR_RECOVERY_PENDING, SYS_RELOCATING, &before, &after),
          "verified task remapping counts as progress");

    after = before;
    after.sys_state = SYS_FAIL_CLOSED;
    CHECK(aegis_health_cycle_may_service_watchdog(
              AEGIS_ERR_RECOVERY_PENDING, SYS_FAIL_CLOSED, &before, &after),
          "durable transition into fail-closed diagnostic mode counts as progress");

    CHECK(!aegis_health_cycle_may_service_watchdog(
              AEGIS_ERR_RECOVERY_PENDING, SYS_CRASHED, &before, &after),
          "pending result in crashed state never services WDI");
    CHECK(!aegis_health_cycle_may_service_watchdog(
              AEGIS_ERR_RECOVERY_PENDING, SYS_RELOCATING, NULL, &after),
          "missing pre-tick snapshot fails closed");

    CHECK(aegis_boot_result_is_usable(AEGIS_OK), "clean boot is usable");
    CHECK(aegis_boot_result_is_usable(AEGIS_ERR_NO_SPARE), "boot with explicit fail-closed stays usable");
    CHECK(!aegis_boot_result_is_usable(AEGIS_ERR_JOURNAL_CORRUPT), "corrupt journal is not usable");

    printf("Summary: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
