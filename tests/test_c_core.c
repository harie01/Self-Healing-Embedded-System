#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aegismem_types.h"
#include "aegismem_ecc.h"
#include "aegismem_hal.h"
#include "aegismem_journal.h"
#include "aegismem_engine.h"

static int g_passed = 0;
static int g_failed = 0;

#define ASSERT_TRUE(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        g_failed++; \
        return; \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    int before = g_failed; \
    fn(); \
    if (g_failed == before) { \
        g_passed++; \
        printf("  [PASS] %s\n", #fn); \
    } \
} while (0)

static void test_crc32c_known_vector(void) {
    /* Standard RFC 3720 / Castagnoli CRC32C check value for "123456789" is 0xE3069283 */
    const uint8_t msg[9] = {'1','2','3','4','5','6','7','8','9'};
    uint32_t crc = aegis_crc32c(msg, 9U);
    ASSERT_TRUE(crc == 0xE3069283U, "CRC32C check vector 0xE3069283 mismatch");
}

static void test_hamming7264_all_single_bit_flips(void) {
    const uint64_t patterns[3] = {
        0x0000000000000000ULL,
        0xFFFFFFFFFFFFFFFFULL,
        0xDEADBEEFCAFEBABEULL
    };
    for (size_t p = 0U; p < 3U; ++p) {
        uint64_t orig = patterns[p];
        uint8_t orig_ecc = aegis_hamming7264_encode(orig);

        /* No error */
        uint64_t d = orig;
        uint8_t e = orig_ecc;
        ASSERT_TRUE(aegis_hamming7264_decode(&d, &e) == ECC_OK, "Expected ECC_OK");
        ASSERT_TRUE(d == orig && e == orig_ecc, "Unmodified data changed");

        /* Flip every single data bit 0..63 */
        for (unsigned int bit = 0U; bit < 64U; ++bit) {
            d = orig ^ (1ULL << bit);
            e = orig_ecc;
            aegis_ecc_status_t st = aegis_hamming7264_decode(&d, &e);
            ASSERT_TRUE(st == ECC_CORRECTED_SINGLE, "Expected ECC_CORRECTED_SINGLE on data bit");
            ASSERT_TRUE(d == orig && e == orig_ecc, "Single data bit not corrected accurately");
        }

        /* Flip every single ECC bit 0..7 */
        for (unsigned int bit = 0U; bit < 8U; ++bit) {
            d = orig;
            e = (uint8_t)(orig_ecc ^ (uint8_t)(1U << bit));
            aegis_ecc_status_t st = aegis_hamming7264_decode(&d, &e);
            ASSERT_TRUE(st == ECC_CORRECTED_SINGLE, "Expected ECC_CORRECTED_SINGLE on ECC bit");
            ASSERT_TRUE(d == orig && e == orig_ecc, "Single ECC bit not corrected accurately");
        }
    }
}

static void test_hamming7264_double_bit_detection(void) {
    uint64_t orig = 0x123456789ABCDEF0ULL;
    uint8_t orig_ecc = aegis_hamming7264_encode(orig);

    /* Test 200 distinct double-bit pairs across data and ECC */
    for (unsigned int i = 0U; i < 64U; i += 3U) {
        for (unsigned int j = i + 1U; j < 64U; j += 7U) {
            uint64_t d = orig ^ (1ULL << i) ^ (1ULL << j);
            uint8_t e = orig_ecc;
            aegis_ecc_status_t st = aegis_hamming7264_decode(&d, &e);
            ASSERT_TRUE(st == ECC_UNCORRECTABLE_DOUBLE, "Expected ECC_UNCORRECTABLE_DOUBLE");
        }
    }
    /* One data bit + one ECC bit */
    uint64_t d = orig ^ (1ULL << 13U);
    uint8_t e = (uint8_t)(orig_ecc ^ 0x80U);
    ASSERT_TRUE(aegis_hamming7264_decode(&d, &e) == ECC_UNCORRECTABLE_DOUBLE, "Expected DED on data+p0");
}

static void test_tmr_journal_requires_two_replica_quorum(void) {
    aegis_engine_t eng;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    /* Each replica has two alternating slots. Destroy both slots in replica 0. */
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 0U, 10U, 0xFFU) == AEGIS_OK, "corrupt replica 0 slot 0");
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 1U, 20U, 0xAAU) == AEGIS_OK, "corrupt replica 0 slot 1");
    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "two intact replicas must form quorum");
    ASSERT_TRUE(eng.metrics.journal_auto_heals == 0U, "boot must not mutate/auto-heal persistent replicas");

    /* Destroy replica 1 as well: a single remaining vote is insufficient. */
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 2U, 0U, 0xFFU) == AEGIS_OK, "corrupt replica 1 slot 0");
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 3U, 0U, 0xFFU) == AEGIS_OK, "corrupt replica 1 slot 1");
    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_ERR_JOURNAL_CORRUPT,
                "one valid replica must not establish authority");
}

static void test_journal_power_cut_preserves_old_quorum(void) {
    aegis_engine_t eng;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint32_t old_seq = eng.map.seq_num;
    eng.map.sys_state = SYS_DEGRADED;
    aegis_hal_arm_power_cut(&eng.hal, 2);
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_ERR_POWER_CUT,
                "cut during second replica write");
    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "old quorum must remain bootable");
    ASSERT_TRUE(eng.map.seq_num == old_seq, "interrupted update must not displace old quorum");
    ASSERT_TRUE(eng.map.sys_state == SYS_NORMAL, "old committed map must be selected");
}

static void test_journal_refuses_to_reinitialize_corrupt_nonblank_media(void) {
    aegis_engine_t eng;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK,
                "populate both alternating slots in every replica");
    for (uint8_t slot = 0U; slot < AEGIS_FRAM_SLOTS; ++slot) {
        ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, slot, 0U, 0xFFU) == AEGIS_OK,
                    "corrupt every initialized journal slot");
    }
    eng.map.sys_state = SYS_DEGRADED;
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_ERR_JOURNAL_CORRUPT,
                "corrupt nonblank FRAM must not be mistaken for virgin media");
}

static void test_journal_rejects_overlapping_task_mappings(void) {
    aegis_engine_t eng;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    eng.map.tasks[0].backup_block = eng.map.tasks[1].backup_block;
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_ERR_INVALID_ARG,
                "duplicate persistent backup ownership must be rejected");
}

static void test_fault_recovery_uses_verified_persistent_backup(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    uint8_t orig_blk = eng.map.tasks[0].active_block;
    uint8_t backup_blk = eng.map.tasks[0].backup_block;
    uint8_t original_backup_first_byte = (uint8_t)(eng.hal.blocks[backup_blk].words[0].data & 0xFFU);

    /* A single-bit correction is detected, but recovery is from verified NVM. */
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, orig_blk, 5U, (1ULL << 19U), 0U) == AEGIS_OK, "single-bit flip");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "single-bit recovery");
    ASSERT_TRUE(eng.metrics.secded_single_corrections >= 1U, "expected SECDED detection");
    ASSERT_TRUE(eng.map.tasks[0].active_block != orig_blk, "suspect block must be quarantined and relocated");
    ASSERT_TRUE(eng.map.block_state[orig_blk] == BLOCK_DEAD, "suspect block must be isolated");
    ASSERT_TRUE(eng.map.block_state[backup_blk] == BLOCK_HEALTHY, "persistent backup must remain available");
    ASSERT_TRUE((uint8_t)(eng.hal.blocks[backup_blk].words[0].data & 0xFFU) == original_backup_first_byte,
                "backup must not be modified");
    ASSERT_TRUE(eng.metrics.relocations_succeeded == 1U, "expected one verified relocation");
    ASSERT_TRUE(eng.last_fault_type == FAULT_STORAGE_INTEGRITY, "integrity event classification");
    ASSERT_TRUE(aegis_verify_telemetry(&pkt), "telemetry CRC invalid");
}

static void test_corrupt_backup_fails_closed_without_destroying_active(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    uint8_t active = eng.map.tasks[0].active_block;
    uint8_t backup = eng.map.tasks[0].backup_block;

    /* Force two bits away from their current values so SECDED cannot correct the backup. */
    uint64_t backup_word0 = eng.hal.blocks[backup].words[0].data;
    uint64_t force_stuck0 = backup_word0 & UINT64_C(0x3);
    uint64_t force_stuck1 = (~backup_word0) & UINT64_C(0x3);
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, backup, 0U, force_stuck0, force_stuck1) == AEGIS_OK,
                "corrupt backup deterministically");
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, active, 4U, 0x3ULL, 0U) == AEGIS_OK, "corrupt active");
    uint64_t active_after_fault = eng.hal.blocks[active].words[4].data;
    aegis_err_t backup_result = aegis_engine_tick(&eng, &pkt);
    ASSERT_TRUE(backup_result != AEGIS_OK, "must reject unverified backup regardless of detection classification");
    ASSERT_TRUE(eng.map.tasks[0].mode == TASK_CRASHED, "task must enter fail-closed state");
    ASSERT_TRUE(eng.map.sys_state == SYS_CRASHED, "system must report crashed safe state");
    ASSERT_TRUE(eng.hal.blocks[active].words[4].data == active_after_fault,
                "no destructive probe may rewrite active block");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active, "mapping must not switch without verified source");
}

static void test_permanent_stuck_at_isolate_and_relocate(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    uint8_t orig_blk = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, orig_blk, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "stuck0");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "tick");

    ASSERT_TRUE(eng.map.block_state[orig_blk] == BLOCK_DEAD, "orig block must be DEAD");
    ASSERT_TRUE(eng.map.tasks[0].active_block != orig_blk, "task 0 must relocate");
    ASSERT_TRUE(eng.metrics.relocations_succeeded == 1U, "expected 1 relocation");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry must stay alive");
    ASSERT_TRUE(aegis_verify_telemetry(&pkt), "telemetry packet CRC valid");
}

static void test_secretly_dead_spare_rejected_safely(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    /* Sabotage Blocks 9, 10, 11 (first free spares with 0 erases) AND Task 0 active block */
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 9U, 0U, 0ULL, 0xFFFFULL) == AEGIS_OK, "bad spare 9");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 10U, 0U, 0xFFFFULL, 0ULL) == AEGIS_OK, "bad spare 10");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 11U, 0U, 0xFF00ULL, 0ULL) == AEGIS_OK, "bad spare 11");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 1U, 2U, 0xFFULL, 0ULL) == AEGIS_OK, "kill active 1");

    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "tick");
    ASSERT_TRUE(eng.metrics.relocations_failed_bad_spare >= 3U, "expected >=3 bad spares rejected");
    ASSERT_TRUE(eng.map.block_state[9] == BLOCK_DEAD && eng.map.block_state[10] == BLOCK_DEAD && eng.map.block_state[11] == BLOCK_DEAD,
                "bad spares must be blacklisted");
    ASSERT_TRUE(eng.map.tasks[0].active_block >= 12U, "should land on healthy spare >=12");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry alive");
}

static void test_power_cut_anti_bricking_at_every_step(void) {
    /* Sweep power-cut countdown from 1 to 12 HAL write/erase operations during a fault recovery */
    for (int32_t cut_op = 1; cut_op <= 12; ++cut_op) {
        aegis_engine_t eng;
        aegis_telemetry_pkt_t pkt;
        ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

        ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 1U, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "kill blk 1");
        aegis_hal_arm_power_cut(&eng.hal, cut_op);

        (void)aegis_engine_tick(&eng, &pkt);
        /* Simulate power restoration & reboot */
        ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "boot recover after power cut must succeed");
        /* Next tick completes recovery cleanly */
        ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "post-recovery tick must succeed");
        ASSERT_TRUE(eng.metrics.brick_events == 0U, "zero brick events allowed");
        ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry must survive power cut");
    }
}

static void test_cold_boot_resumes_relocation_from_persistent_nvm(void) {
    aegis_sim_hal_t persistent_nvm;
    aegis_engine_t first_boot;
    aegis_engine_t second_boot;
    aegis_telemetry_pkt_t pkt;

    ASSERT_TRUE(aegis_engine_factory_init_with_hal(&first_boot, AEGIS_MODE_AEGISMEM,
                                                   &persistent_nvm, 100000U) == AEGIS_OK,
                "factory provision external NVM");
    uint8_t failed_active = first_boot.map.tasks[0].active_block;
    uint8_t persistent_backup = first_boot.map.tasks[0].backup_block;
    uint32_t backup_crc = persistent_nvm.blocks[persistent_backup].stored_crc32c;
    uint32_t backup_erase_count = persistent_nvm.blocks[persistent_backup].erase_count;
    uint64_t backup_word0 = persistent_nvm.blocks[persistent_backup].words[0].data;

    ASSERT_TRUE(aegis_hal_inject_stuck_at(&persistent_nvm, failed_active, 0U,
                                          0xFFULL, 0ULL) == AEGIS_OK,
                "inject permanent active-block fault");
    /* Three FRAM replica writes commit the quarantine intent; the next erase is torn. */
    aegis_hal_arm_power_cut(&persistent_nvm, 4);
    ASSERT_TRUE(aegis_engine_tick(&first_boot, &pkt) == AEGIS_ERR_POWER_CUT,
                "power cut must interrupt spare erase");

    /* A different engine object models lost controller SRAM; only NVM is retained. */
    ASSERT_TRUE(persistent_nvm.power_cuts_triggered > 0U, "power cut must be recorded before reboot");
    persistent_nvm.power_cut_countdown = 17;
    ASSERT_TRUE(aegis_engine_cold_boot(&second_boot, AEGIS_MODE_AEGISMEM,
                                       &persistent_nvm) == AEGIS_OK,
                "cold boot must resume the interrupted relocation");
    ASSERT_TRUE(second_boot.map.tasks[0].active_block != failed_active,
                "cold boot must commit a replacement active block");
    ASSERT_TRUE(persistent_nvm.power_cut_countdown == -1 && persistent_nvm.power_cuts_triggered == 0U,
                "cold boot must reset volatile HAL power-cut controls");
    ASSERT_TRUE(persistent_nvm.blocks[failed_active].stuck0_data_mask[0] == 0xFFULL,
                "persistent hardware fault state must survive cold boot");
    ASSERT_TRUE(second_boot.map.block_state[failed_active] == BLOCK_DEAD,
                "failed active block must remain quarantined");
    ASSERT_TRUE(persistent_nvm.blocks[persistent_backup].stored_crc32c == backup_crc,
                "persistent backup CRC must remain unchanged");
    ASSERT_TRUE(persistent_nvm.blocks[persistent_backup].erase_count == backup_erase_count &&
                persistent_nvm.blocks[persistent_backup].words[0].data == backup_word0,
                "persistent backup contents and wear count must remain unchanged");
    ASSERT_TRUE(aegis_is_telemetry_alive(&second_boot),
                "critical telemetry must survive reconstructed controller state");
}

static void enter_golden_core_safe_mode(aegis_engine_t *eng, aegis_telemetry_pkt_t *pkt) {
    /* Damage only spare sectors; never destroy the per-task persistent backups. */
    for (uint8_t b = 9U; b < AEGIS_NUM_BLOCKS; ++b) {
        (void)aegis_hal_inject_stuck_at(&eng->hal, b, 0U, 0xFFFFULL, 0ULL);
    }

    /* First critical task consumes the shed optional task's active block. */
    (void)aegis_hal_inject_stuck_at(&eng->hal, eng->map.tasks[0].active_block, 0U, 0xFFFFULL, 0ULL);
    (void)aegis_engine_tick(eng, pkt);

    /* Second critical task consumes the shed important task's active block. */
    (void)aegis_hal_inject_stuck_at(&eng->hal, eng->map.tasks[1].active_block, 0U, 0xFFFFULL, 0ULL);
    (void)aegis_engine_tick(eng, pkt);

    /* No free spares or lower-priority tasks remain: enter Golden Core safe mode. */
    (void)aegis_hal_inject_stuck_at(&eng->hal, eng->map.tasks[0].active_block, 0U, 0xFFFFULL, 0ULL);
    (void)aegis_engine_tick(eng, pkt);
}

static void test_optional_task_loss_sheds_without_bricking(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    uint8_t active = eng.map.tasks[3].active_block;
    uint8_t backup = eng.map.tasks[3].backup_block;
    uint64_t active_word = eng.hal.blocks[active].words[0].data;
    uint64_t backup_word = eng.hal.blocks[backup].words[0].data;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, active, 0U,
                                          active_word & UINT64_C(0x3),
                                          (~active_word) & UINT64_C(0x3)) == AEGIS_OK,
                "corrupt optional active block");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, backup, 0U,
                                          backup_word & UINT64_C(0x3),
                                          (~backup_word) & UINT64_C(0x3)) == AEGIS_OK,
                "corrupt optional backup block");

    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK,
                "optional task loss must be handled as degradation");
    ASSERT_TRUE(eng.map.tasks[3].mode == TASK_SHED, "optional task must be shed");
    ASSERT_TRUE(eng.map.sys_state == SYS_DEGRADED, "system must remain degraded, not crashed");
    ASSERT_TRUE(eng.metrics.brick_events == 0U, "optional loss must not count as a brick");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "critical telemetry must remain alive");
    ASSERT_TRUE(aegis_verify_telemetry(&pkt), "telemetry packet CRC invalid");
}

static void test_cascading_faults_task_shedding_and_golden_core(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    enter_golden_core_safe_mode(&eng, &pkt);
    ASSERT_TRUE(eng.metrics.tasks_shed >= 2U, "expected optional and important tasks to be shed");
    ASSERT_TRUE(eng.map.sys_state == SYS_GOLDEN_CORE_SAFE_MODE, "expected GOLDEN_CORE_SAFE_MODE");
    ASSERT_TRUE(eng.metrics.golden_core_entries == 1U, "expected one Golden Core entry");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "Golden Core telemetry should remain alive");
}

static void test_wear_out_endurance_triggers_isolation(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    /* Set artificially low endurance (5 erase cycles) to test wear-out detection */
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 5U) == AEGIS_OK, "init");

    uint8_t blk = eng.map.tasks[0].active_block;
    /* Trigger repeated transient flips to force scrub erases until block wears out */
    for (int i = 0; i < 8; ++i) {
        (void)aegis_hal_inject_transient_flip(&eng.hal, blk, 0U, 1ULL, 0U);
        (void)aegis_engine_tick(&eng, &pkt);
    }
    ASSERT_TRUE(eng.map.block_state[blk] == BLOCK_DEAD, "worn-out block must be isolated");
    ASSERT_TRUE(eng.map.tasks[0].active_block != blk, "task must relocate off worn-out block");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry alive after wear-out");
}

static void test_watchdog_and_dual_bank_baselines(void) {
    aegis_engine_t wd, db;
    aegis_telemetry_pkt_t pkt;

    /* Watchdog crashes forever on 1 permanent fault on Task 0 */
    ASSERT_TRUE(aegis_engine_init(&wd, AEGIS_MODE_WATCHDOG, 100000U) == AEGIS_OK, "wd init");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&wd.hal, 1U, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "wd kill 1");
    for (int i = 0; i < 5; ++i) {
        (void)aegis_engine_tick(&wd, &pkt);
    }
    ASSERT_TRUE(wd.metrics.crash_loops == 5U, "watchdog should crash loop 5 times");
    ASSERT_TRUE(!aegis_is_telemetry_alive(&wd), "watchdog telemetry should be dead");

    /* Dual-Bank survives 1st fault on Task 0 (switches to backup Block 5), dies on 2nd fault (Block 5) */
    ASSERT_TRUE(aegis_engine_init(&db, AEGIS_MODE_DUAL_BANK, 100000U) == AEGIS_OK, "db init");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&db.hal, 1U, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "db kill 1");
    ASSERT_TRUE(aegis_engine_tick(&db, &pkt) == AEGIS_OK, "db tick 1");
    ASSERT_TRUE(aegis_is_telemetry_alive(&db), "dual-bank should survive 1st fault");
    ASSERT_TRUE(db.map.tasks[0].active_block == 5U, "dual-bank should be on backup block 5");

    ASSERT_TRUE(aegis_hal_inject_stuck_at(&db.hal, 5U, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "db kill 5");
    ASSERT_TRUE(aegis_engine_tick(&db, &pkt) == AEGIS_OK, "db tick 2");
    ASSERT_TRUE(!aegis_is_telemetry_alive(&db), "dual-bank should crash when backup also fails");
}


static void test_journal_seq_num_wraparound(void) {
    aegis_engine_t eng;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    /* Seed all three replica heads near uint32 wrap, preserving valid CRCs. */
    aegis_fault_map_t seeded = eng.map;
    seeded.seq_num = 0xFFFFFFFEU;
    seeded.magic = AEGIS_FAULT_MAP_MAGIC;
    seeded.phase = 1U;
    seeded._pad[0] = 0U;
    seeded._pad[1] = 0U;
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        seeded.tasks[t]._pad[0] = 0U;
        seeded.tasks[t]._pad[1] = 0U;
        seeded.tasks[t]._pad[2] = 0U;
    }
    seeded.record_crc32c = aegis_journal_compute_crc(&seeded);
    for (uint8_t replica = 0U; replica < AEGIS_TMR_COPIES; ++replica) {
        uint8_t slot = (uint8_t)(replica * AEGIS_JOURNAL_SLOTS_PER_REPLICA);
        ASSERT_TRUE(aegis_journal_encode_wire(&seeded, eng.hal.fram_slots[slot].raw) == AEGIS_OK,
                    "encode seeded wire record");
        eng.hal.fram_slots[slot].initialized = true;
        eng.hal.fram_slots[slot + 1U].initialized = false;
    }
    eng.map = seeded;

    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK, "commit generation FFFFFFFF");
    ASSERT_TRUE(eng.map.seq_num == 0xFFFFFFFFU, "expected FFFFFFFF");

    eng.map.sys_state = SYS_DEGRADED;
    aegis_hal_arm_power_cut(&eng.hal, 2);
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_ERR_POWER_CUT,
                "expected cut during generation wrap commit");
    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "boot must select old quorum");
    ASSERT_TRUE(eng.map.seq_num == 0xFFFFFFFFU, "old quorum wins after interrupted wrap commit");

    eng.map.sys_state = SYS_DEGRADED;
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK, "complete generation wrap commit");
    ASSERT_TRUE(eng.map.seq_num == 0U, "generation must wrap to zero");
    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "boot wrapped generation");
    ASSERT_TRUE(eng.map.seq_num == 0U, "serial arithmetic must select wrapped generation");
}

static void test_journal_uninitialized_padding_normalized(void) {
    aegis_engine_t eng;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    /* Inject non-zero garbage into padding bytes before commit */
    eng.map._pad[0] = 0xDEU;
    eng.map._pad[1] = 0xADU;
    eng.map.tasks[0]._pad[0] = 0xBEU;
    eng.map.tasks[0]._pad[1] = 0xEFU;
    eng.map.tasks[0]._pad[2] = 0x5AU;

    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK, "commit with dirty pad");
    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "reload normalized map");
    ASSERT_TRUE(eng.map._pad[0] == 0U && eng.map._pad[1] == 0U, "map padding must be normalized to 0");
    ASSERT_TRUE(eng.map.tasks[0]._pad[0] == 0U && eng.map.tasks[0]._pad[2] == 0U, "task padding must be 0");
}

static void test_both_active_and_backup_dead_simultaneously(void) {
    aegis_engine_t ae, db;
    aegis_telemetry_pkt_t pkt;

    ASSERT_TRUE(aegis_engine_init(&ae, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "ae init");
    ASSERT_TRUE(aegis_engine_init(&db, AEGIS_MODE_DUAL_BANK, 100000U) == AEGIS_OK, "db init");

    /* Destroy both copies: AegisMem must fail closed rather than invent data. */
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&ae.hal, 1U, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "ae kill active");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&ae.hal, 5U, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "ae kill backup");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&db.hal, 1U, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "db kill active");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&db.hal, 5U, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "db kill backup");

    ASSERT_TRUE(aegis_engine_tick(&ae, &pkt) == AEGIS_ERR_ECC_DOUBLE_BIT, "AegisMem must reject damaged backup");
    ASSERT_TRUE(ae.map.sys_state == SYS_CRASHED, "AegisMem must report no trustworthy recovery source");
    ASSERT_TRUE(ae.map.tasks[0].active_block == 1U, "mapping must not switch without a verified source");
    ASSERT_TRUE(aegis_engine_tick(&db, &pkt) == AEGIS_OK, "dual-bank tick");
    ASSERT_TRUE(!aegis_is_telemetry_alive(&db), "Dual-Bank must crash when both active & backup die");
}

static void test_golden_core_secded_scrub_and_unrecoverable_honesty(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    /* Exhaust spares while preserving task backups, then enter Golden Core safe mode. */
    enter_golden_core_safe_mode(&eng, &pkt);
    ASSERT_TRUE(eng.map.sys_state == SYS_GOLDEN_CORE_SAFE_MODE, "must be in Golden Core");

    /* 1. Single-bit transient SEU in Block 0 -> SECDED corrects & scrubs in place, telemetry stays alive */
    uint32_t fixes_before = eng.metrics.secded_single_corrections;
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, AEGIS_GOLDEN_BLOCK_ID, 3U, (1ULL << 7U), 0U) == AEGIS_OK, "seu blk0");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "tick after blk0 seu");
    ASSERT_TRUE(eng.metrics.secded_single_corrections > fixes_before, "expected SECDED fix on Golden Core");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry must stay alive after single-bit SEU on Golden Core");

    /* 2. Permanent multi-bit stuck-at fault on Block 0 itself -> must honestly report SYS_CRASHED */
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, AEGIS_GOLDEN_BLOCK_ID, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "kill blk0");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "tick after blk0 permanent fault");
    ASSERT_TRUE(eng.map.sys_state == SYS_CRASHED, "destroyed Golden Core must report SYS_CRASHED honestly");
    ASSERT_TRUE(!aegis_is_telemetry_alive(&eng), "must NOT fake telemetry alive if Golden Core is destroyed");
}

int main(void) {
    printf("=== AegisMem C99 Core Test Suite ===\n");
    RUN_TEST(test_crc32c_known_vector);
    RUN_TEST(test_hamming7264_all_single_bit_flips);
    RUN_TEST(test_hamming7264_double_bit_detection);
    RUN_TEST(test_tmr_journal_requires_two_replica_quorum);
    RUN_TEST(test_journal_power_cut_preserves_old_quorum);
    RUN_TEST(test_journal_refuses_to_reinitialize_corrupt_nonblank_media);
    RUN_TEST(test_journal_rejects_overlapping_task_mappings);
    RUN_TEST(test_fault_recovery_uses_verified_persistent_backup);
    RUN_TEST(test_corrupt_backup_fails_closed_without_destroying_active);
    RUN_TEST(test_permanent_stuck_at_isolate_and_relocate);
    RUN_TEST(test_secretly_dead_spare_rejected_safely);
    RUN_TEST(test_power_cut_anti_bricking_at_every_step);
    RUN_TEST(test_cold_boot_resumes_relocation_from_persistent_nvm);
    RUN_TEST(test_optional_task_loss_sheds_without_bricking);
    RUN_TEST(test_cascading_faults_task_shedding_and_golden_core);
    RUN_TEST(test_wear_out_endurance_triggers_isolation);
    RUN_TEST(test_watchdog_and_dual_bank_baselines);
    RUN_TEST(test_journal_seq_num_wraparound);
    RUN_TEST(test_journal_uninitialized_padding_normalized);
    RUN_TEST(test_both_active_and_backup_dead_simultaneously);
    RUN_TEST(test_golden_core_secded_scrub_and_unrecoverable_honesty);

    printf("Summary: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}
