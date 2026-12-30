#include <stdio.h>
#include <string.h>

#include "device_profiles.h"
#include "board_pins_f411.h"
#include "aegismem_boot.h"

static int g_pass = 0;
static int g_fail = 0;
static int g_cur_fail = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        g_cur_fail = 1; \
        return; \
    } \
} while (0)

#define RUN(fn) do { \
    g_cur_fail = 0; \
    fn(); \
    if (g_cur_fail == 0) { g_pass++; printf("  [PASS] %s\n", #fn); } \
    else { g_fail++; } \
} while (0)

static void test_device_profiles(void) {
    const uint8_t nor_rv_m[3] = { 0xEFU, 0x70U, 0x15U };
    const uint8_t nor_jv[3] = { 0xEFU, 0x40U, 0x15U };
    const uint8_t nor_32[3] = { 0xEFU, 0x40U, 0x16U };
    const uint8_t fram_t[4] = { 0x04U, 0x7FU, 0x23U, 0x03U };
    const uint8_t fram_v[4] = { 0x04U, 0x7FU, 0x03U, 0x02U };
    const uint8_t bad_id[4] = { 0xFFU, 0xFFU, 0xFFU, 0xFFU };

    const aegis_mem_profile_t *p = aegis_find_nor_profile_by_id(nor_rv_m);
    CHECK(p && p->approved_for_default && p->capacity_bytes == 2U * 1024U * 1024U &&
          strcmp(p->mpn, "W25Q16RVCNJM") == 0 && p->t_pp_max_us == 2000U && p->t_se_max_ms == 240U,
          "W25Q16RVCNJM profile and RV timing limits");
    p = aegis_find_nor_profile_by_id(nor_jv);
    CHECK(p && !p->approved_for_default, "W25Q16JV EF 40 15 requires explicit reel approval");
    p = aegis_find_nor_profile_by_id(nor_32);
    CHECK(p && p->capacity_bytes == 4U * 1024U * 1024U, "W25Q32JV-IQ 4 MiB");
    p = aegis_find_fram_profile_by_id(fram_t);
    CHECK(p && p->approved_for_default && p->capacity_bytes == 8192U, "MB85RS64T active");
    p = aegis_find_fram_profile_by_id(fram_v);
    CHECK(p && p->capacity_bytes == 8192U, "MB85RS64V legacy");
    CHECK(aegis_find_fram_profile_by_id(bad_id) == NULL, "unknown FRAM rejected");

    CHECK(aegis_get_supervisor_profile(true)->open_drain_reset, "TPS3828 open-drain");
    CHECK(!aegis_get_supervisor_profile(false)->open_drain_reset, "TPS3823 push-pull");
}

static void test_second_mcu_profile_constants(void) {
    CHECK(BOARD_FLASH_TOTAL_BYTES == 512U * 1024U, "F411 512 KiB Flash");
    CHECK(BOARD_SRAM_TOTAL_BYTES == 128U * 1024U, "F411 128 KiB SRAM");
    CHECK(BOARD_PIN_NOR_CS_BIT == 4U && BOARD_PIN_FRAM_CS_BIT == 0U, "F411 CS pins");
}

static void test_boot_update_confirm_and_anti_rollback(void) {
    aegis_boot_meta_t m;
    uint8_t w0[AEGIS_BOOT_WIRE_BYTES], w1[AEGIS_BOOT_WIRE_BYTES];

    aegis_boot_meta_init(&m, 10U, 0x11111111U);
    CHECK(aegis_boot_encode_wire(&m, w0), "encode initial");
    CHECK(!aegis_boot_stage_update(&m, 10U, 0x22222222U), "same version rejected");
    CHECK(!aegis_boot_stage_update(&m, 9U, 0x22222222U), "downgrade rejected");
    CHECK(aegis_boot_stage_update(&m, 11U, 0x33333333U), "upgrade staged to B");
    CHECK(aegis_boot_encode_wire(&m, w1), "encode staged");

    /* Interrupted update: corrupt w1 -> older valid w0 wins */
    w1[15] ^= 0xFFU;
    CHECK(aegis_boot_select_newest(w0, w1, &m) && m.active_slot == BOOT_SLOT_A, "torn update falls back to A");

    /* Valid upgrade to B and confirm */
    CHECK(aegis_boot_stage_update(&m, 11U, 0x33333333U), "stage B again");
    CHECK(aegis_boot_step(&m, true, true) == BOOT_DECISION_RUN_SLOT_B, "trial boot B");
    aegis_boot_confirm(&m);
    CHECK(m.confirmed == 1U && m.attempts_used == 0U, "B confirmed");
}

static void test_boot_max_attempts_rollback_and_recovery(void) {
    aegis_boot_meta_t m;
    aegis_boot_meta_init(&m, 1U, 0xAAAAAAAAU);
    CHECK(aegis_boot_stage_update(&m, 2U, 0xBBBBBBBBU), "stage v2 on B");

    CHECK(aegis_boot_step(&m, true, true) == BOOT_DECISION_RUN_SLOT_B, "attempt 1");
    CHECK(aegis_boot_step(&m, true, true) == BOOT_DECISION_RUN_SLOT_B, "attempt 2");
    CHECK(aegis_boot_step(&m, true, true) == BOOT_DECISION_RUN_SLOT_B, "attempt 3");
    /* 4th unconfirmed boot triggers automatic rollback to A */
    CHECK(aegis_boot_step(&m, true, true) == BOOT_DECISION_ROLLBACK_A, "auto rollback to A");
    CHECK(m.active_slot == BOOT_SLOT_A && m.confirmed == 1U, "slot A active & confirmed");

    /* Both slots corrupt -> explicit recovery entry */
    CHECK(aegis_boot_step(&m, false, false) == BOOT_DECISION_ENTER_RECOVERY, "enter recovery when both bad");
}

int main(void) {
    printf("=== AegisMem Device Profiles, 2nd MCU Config & Boot State Tests ===\n");
    RUN(test_device_profiles);
    RUN(test_second_mcu_profile_constants);
    RUN(test_boot_update_confirm_and_anti_rollback);
    RUN(test_boot_max_attempts_rollback_and_recovery);
    printf("Summary: %d passed, %d failed\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
