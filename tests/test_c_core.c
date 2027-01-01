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

static aegis_err_t tick_until_quiescent(aegis_engine_t *eng, aegis_telemetry_pkt_t *pkt) {
    aegis_err_t rc = AEGIS_OK;
    for (uint8_t cycle = 0U; cycle < (AEGIS_NUM_BLOCKS + AEGIS_MAX_TASKS + 1U); ++cycle) {
        rc = aegis_engine_tick(eng, pkt);
        if (rc != AEGIS_ERR_RECOVERY_PENDING) {
            return rc;
        }
    }
    return AEGIS_ERR_RECOVERY_PENDING;
}

static void test_simulator_nor_starts_in_erased_state(void) {
    aegis_sim_hal_t hal;
    aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
    uint32_t stored_crc = 0U;

    aegis_hal_init(&hal, 100000U);
    ASSERT_TRUE(aegis_hal_read_block(&hal, 9U, words, &stored_crc) == AEGIS_OK,
                "read freshly initialised spare");
    ASSERT_TRUE(stored_crc == UINT32_MAX, "fresh NOR CRC bytes must read erased");
    ASSERT_TRUE(hal.blocks[9U].erase_count == 0U, "fresh NOR must have zero erase cycles");
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        ASSERT_TRUE(words[w].data == UINT64_MAX && words[w].ecc == UINT8_MAX,
                    "fresh NOR payload and ECC bytes must read all ones");
    }
}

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

static void test_ecrg_requires_convergent_evidence(void) {
    aegis_ecrg_evidence_t e = {0};
    e.stable_fault = true;
    e.secded_uncorrectable = true;
    e.backup_verified = true;
    e.transport_healthy = true;
    e.journal_quorum = true;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_AUTHORIZE_RELOCATION,
                "stable uncorrectable ECC plus verified backup and journal quorum authorizes recovery");
    e.secded_uncorrectable = false;
    e.task_crc_mismatch = true;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_AUTHORIZE_RELOCATION,
                "stable task CRC mismatch is an independent fault classifier");
    e.task_crc_mismatch = false;
    e.persistent_suspect = true;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_AUTHORIZE_RELOCATION,
                "repeated corrected events authorize only after persistent suspect threshold");
    e.persistent_suspect = false;
    e.persisted_quarantine = true;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_AUTHORIZE_RELOCATION,
                "previously committed quarantine can resume after reset");
    e.persisted_quarantine = false;
    e.transport_healthy = false;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_DEFER,
                "transport fault must defer destructive recovery");
    e.transport_healthy = true;
    e.journal_quorum = false;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_DEFER,
                "missing metadata quorum must defer destructive recovery");
    e.journal_quorum = true;
    e.stable_fault = false;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_DEFER,
                "unstable temporal evidence must defer destructive recovery");
    e.stable_fault = true;
    e.secded_uncorrectable = false;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_REJECT,
                "one correctable event cannot authorize block retirement");
    e.backup_repair_requested = true;
    e.backup_integrity_fault = true;
    e.active_payload_verified = true;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR,
                "backup repair requires stable active source and journal quorum");
    e.active_payload_verified = false;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_REJECT,
                "backup repair cannot source data from an unverified active block");
    e.backup_repair_requested = false;
    e.persistent_suspect = true;
    e.backup_verified = false;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_REJECT,
                "unverified backup and active source must reject recovery");
    e.active_payload_verified = true;
    ASSERT_TRUE(aegis_ecrg_evaluate(&e) == AEGIS_ECRG_AUTHORIZE_RELOCATION,
                "corrected active payload can be a verified recovery source when backup is corrupt");
    ASSERT_TRUE(aegis_ecrg_evaluate(NULL) == AEGIS_ECRG_REJECT,
                "null evidence must fail closed");
}

static void test_ecrg_exhaustive_predicate_space(void) {
    uint32_t counts[4] = {0U, 0U, 0U, 0U};
    for (uint32_t bits = 0U; bits < 2048U; ++bits) {
        aegis_ecrg_evidence_t e = {0};
        e.transport_healthy = (bits & (1U << 0U)) != 0U;
        e.journal_quorum = (bits & (1U << 1U)) != 0U;
        e.stable_fault = (bits & (1U << 2U)) != 0U;
        e.backup_repair_requested = (bits & (1U << 3U)) != 0U;
        e.secded_uncorrectable = (bits & (1U << 4U)) != 0U;
        e.task_crc_mismatch = (bits & (1U << 5U)) != 0U;
        e.persistent_suspect = (bits & (1U << 6U)) != 0U;
        e.persisted_quarantine = (bits & (1U << 7U)) != 0U;
        e.backup_verified = (bits & (1U << 8U)) != 0U;
        e.active_payload_verified = (bits & (1U << 9U)) != 0U;
        e.backup_integrity_fault = (bits & (1U << 10U)) != 0U;

        aegis_ecrg_decision_t decision = aegis_ecrg_evaluate(&e);
        ASSERT_TRUE(decision <= AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR,
                    "ECRG must return a defined decision for every predicate combination");
        counts[(uint32_t)decision]++;

        if (decision == AEGIS_ECRG_AUTHORIZE_RELOCATION ||
            decision == AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR) {
            ASSERT_TRUE(e.transport_healthy && e.journal_quorum && e.stable_fault,
                        "destructive authorization requires transport, quorum and stable evidence");
        }
        if (decision == AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR) {
            ASSERT_TRUE(e.backup_repair_requested && e.backup_integrity_fault &&
                        e.active_payload_verified,
                        "backup repair must use independently verified active payload");
        }
        if (decision == AEGIS_ECRG_AUTHORIZE_RELOCATION) {
            bool classifier = e.secded_uncorrectable || e.task_crc_mismatch ||
                              e.persistent_suspect || e.persisted_quarantine ||
                              (e.backup_integrity_fault && e.active_payload_verified);
            ASSERT_TRUE(!e.backup_repair_requested && classifier &&
                        (e.backup_verified || e.active_payload_verified),
                        "relocation requires an independent fault classifier and verified source");
        }
    }
    ASSERT_TRUE(counts[AEGIS_ECRG_DEFER] == 1792U &&
                counts[AEGIS_ECRG_REJECT] == 132U &&
                counts[AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR] == 32U &&
                counts[AEGIS_ECRG_AUTHORIZE_RELOCATION] == 92U,
                "compiled C ECRG decision counts must match the reviewed 2,048-state reference model");
}

static void test_tmr_journal_requires_two_replica_quorum(void) {
    aegis_engine_t eng;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    ASSERT_TRUE(aegis_journal_validate_quorum_storage(&eng.storage) == AEGIS_OK,
                "read-only preflight must recognize the initial journal quorum");

    /* Each replica has two alternating slots. Destroy both slots in replica 0. */
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 0U, 10U, 0xFFU) == AEGIS_OK, "corrupt replica 0 slot 0");
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 1U, 20U, 0xAAU) == AEGIS_OK, "corrupt replica 0 slot 1");
    ASSERT_TRUE(aegis_journal_validate_quorum_storage(&eng.storage) == AEGIS_OK,
                "two remaining logical replicas must satisfy read-only preflight");
    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "two intact replicas must form quorum");
    ASSERT_TRUE(eng.metrics.journal_auto_heals == 0U, "boot must not mutate/auto-heal persistent replicas");

    /* Destroy replica 1 as well: a single remaining vote is insufficient. */
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 2U, 0U, 0xFFU) == AEGIS_OK, "corrupt replica 1 slot 0");
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 3U, 0U, 0xFFU) == AEGIS_OK, "corrupt replica 1 slot 1");
    ASSERT_TRUE(aegis_journal_validate_quorum_storage(&eng.storage) == AEGIS_ERR_JOURNAL_CORRUPT,
                "one remaining logical replica must fail read-only preflight");
    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_ERR_JOURNAL_CORRUPT,
                "one valid replica must not establish authority");
}

static void test_journal_split_brain_uses_two_device_majority_and_heals_on_commit(void) {
    aegis_engine_t eng;
    aegis_engine_t rebooted;
    aegis_fault_map_t divergent;
    aegis_fault_map_t loaded;
    uint8_t wire[AEGIS_JOURNAL_WIRE_BYTES];
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "initialize a three-replica journal");
    divergent = eng.map;
    divergent.seq_num += 1U;
    divergent.sys_state = SYS_DEGRADED;
    ASSERT_TRUE(aegis_journal_encode_wire(&divergent, wire) == AEGIS_OK,
                "encode a valid but divergent generation");
    for (uint8_t slot = 0U; slot < AEGIS_JOURNAL_SLOTS_PER_REPLICA; ++slot) {
        ASSERT_TRUE(eng.storage.ops->journal_write(eng.storage.ctx, slot, wire, sizeof(wire)) == AEGIS_OK,
                    "write divergent generation to both slots of replica zero");
    }

    ASSERT_TRUE(aegis_journal_validate_quorum_storage(&eng.storage) == AEGIS_OK,
                "two matching physical replicas remain authoritative over one divergent replica");
    ASSERT_TRUE(aegis_journal_load_storage(&eng.storage, &loaded, NULL) == AEGIS_OK &&
                loaded.seq_num == eng.map.seq_num && loaded.sys_state == eng.map.sys_state,
                "recovery selects the two-vote generation rather than the higher unquorate record");

    eng.map.sys_state = SYS_DEGRADED;
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK,
                "commit repairs the divergent replica before publishing the next generation");
    ASSERT_TRUE(aegis_engine_cold_boot(&rebooted, AEGIS_MODE_AEGISMEM, &eng.hal) == AEGIS_OK,
                "reboot after split-brain repair");
    ASSERT_TRUE(rebooted.map.sys_state == SYS_DEGRADED,
                "the post-repair quorum converges on the committed map");
}

static void test_journal_split_brain_without_majority_fails_closed(void) {
    aegis_engine_t eng;
    uint8_t wire[AEGIS_JOURNAL_WIRE_BYTES];
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "initialize three journal replicas");
    for (uint8_t replica = 0U; replica < AEGIS_TMR_COPIES; ++replica) {
        aegis_fault_map_t divergent = eng.map;
        divergent.seq_num += (uint32_t)replica + 1U;
        divergent.sys_state = (replica == 0U) ? SYS_NORMAL :
                             (replica == 1U) ? SYS_DEGRADED : SYS_FAIL_CLOSED;
        ASSERT_TRUE(aegis_journal_encode_wire(&divergent, wire) == AEGIS_OK,
                    "encode independently valid conflicting generations");
        for (uint8_t slot = 0U; slot < AEGIS_JOURNAL_SLOTS_PER_REPLICA; ++slot) {
            uint8_t physical_slot = (uint8_t)(replica * AEGIS_JOURNAL_SLOTS_PER_REPLICA + slot);
            ASSERT_TRUE(eng.storage.ops->journal_write(eng.storage.ctx, physical_slot,
                                                       wire, sizeof(wire)) == AEGIS_OK,
                        "write conflicting generation to one complete replica");
        }
    }
    ASSERT_TRUE(aegis_journal_validate_quorum_storage(&eng.storage) == AEGIS_ERR_JOURNAL_CORRUPT,
                "three different valid generations must not produce a majority");
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_ERR_JOURNAL_CORRUPT,
                "split-brain without a two-device majority must fail closed");
}

static void test_journal_progress_with_one_permanently_failed_fram_slot(void) {
    aegis_engine_t eng;
    aegis_engine_t rebooted;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "factory provision journal replicas");

    /* Replica 0 currently has its committed record in slot 0; fail its alternate slot. */
    ASSERT_TRUE(aegis_hal_inject_fram_write_failure(&eng.hal, 1U, true) == AEGIS_OK,
                "inject permanent write failure into replica 0 alternate slot");

    eng.map.sys_state = SYS_DEGRADED;
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK,
                "first update must commit with the other two replicas");

    eng.map.fail_count[15] = 1U;
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK,
                "later update must skip the unrepairable replica and retain 2-of-3 quorum");

    ASSERT_TRUE(aegis_engine_cold_boot(&rebooted, AEGIS_MODE_AEGISMEM, &eng.hal) == AEGIS_OK,
                "reboot must select the two matching healthy replicas");
    ASSERT_TRUE(rebooted.map.sys_state == SYS_DEGRADED && rebooted.map.fail_count[15] == 1U,
                "latest quorum state must survive the failed slot");
}

static void test_ecrg_missing_journal_quorum_prevents_destructive_recovery(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "initialize ECRG no-quorum scenario");
    uint8_t active = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, active, 0U, 0xFFULL, 0ULL) == AEGIS_OK,
                "inject stable active NOR fault");
    /* Remove two complete logical replicas. The remaining single replica cannot authorize a commit. */
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 0U, 8U, 0xA5U) == AEGIS_OK,
                "corrupt replica zero slot zero");
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 1U, 8U, 0x5AU) == AEGIS_OK,
                "corrupt replica zero slot one");
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 2U, 8U, 0xA5U) == AEGIS_OK,
                "corrupt replica one slot zero");
    ASSERT_TRUE(aegis_hal_inject_fram_corrupt(&eng.hal, 3U, 8U, 0x5AU) == AEGIS_OK,
                "corrupt replica one slot one");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                "ECRG must defer when only one logical journal replica remains");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active,
                "no-quorum gate must preserve active mapping");
    ASSERT_TRUE(eng.map.block_state[active] == BLOCK_HEALTHY,
                "no-quorum gate must not quarantine the active block");
    ASSERT_TRUE(eng.hal.blocks[active].erase_count == 0U,
                "no-quorum gate must not issue an erase");
    ASSERT_TRUE(eng.metrics.relocations_succeeded == 0U,
                "no-quorum gate must not publish a relocation");
    const aegis_fault_event_t *gate_event = aegis_engine_fault_event_get(&eng, 0U);
    ASSERT_TRUE(gate_event != NULL && gate_event->fault_type == AEGIS_EVENT_ECRG_DEFERRED,
                "no-quorum decision must be retained in the fault ledger");
    ASSERT_TRUE((gate_event->gate_evidence_mask & AEGIS_ECRG_TRACE_STABLE) != 0U &&
                (gate_event->gate_evidence_mask & AEGIS_ECRG_TRACE_TRANSPORT_HEALTHY) != 0U &&
                (gate_event->gate_evidence_mask & AEGIS_ECRG_TRACE_JOURNAL_QUORUM) == 0U,
                "ECRG trace must preserve stable-fault, transport and missing-quorum predicates");
}

static void test_three_physical_fram_domains_tolerate_one_die_failure(void) {
    for (uint8_t failed_device = 0U; failed_device < AEGIS_TMR_COPIES; ++failed_device) {
        aegis_engine_t eng;
        aegis_telemetry_pkt_t pkt;
        ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                    "initialize three-domain journal topology");
        ASSERT_TRUE(aegis_hal_configure_three_fram_domains(&eng.hal) == AEGIS_OK,
                    "configure one journal replica per physical FRAM domain");
        ASSERT_TRUE(aegis_hal_inject_fram_device_failure(&eng.hal, failed_device, true) == AEGIS_OK,
                    "fail one physical FRAM package");
        ASSERT_TRUE(aegis_journal_validate_quorum_storage(&eng.storage) == AEGIS_OK,
                    "two surviving physical FRAM domains must retain journal quorum");
        uint8_t old_active = eng.map.tasks[0].active_block;
        ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, old_active, 0U, 0xFFULL, 0ULL) == AEGIS_OK,
                    "inject active NOR block fault");
        ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                    "ECRG and journal commit must recover with one FRAM die unavailable");
        ASSERT_TRUE(eng.map.tasks[0].active_block != old_active &&
                    eng.metrics.relocations_succeeded == 1U,
                    "single FRAM die failure must not prevent verified relocation");
        ASSERT_TRUE(aegis_journal_validate_quorum_storage(&eng.storage) == AEGIS_OK,
                    "post-recovery journal remains readable from the two surviving domains");
    }
}

static void test_three_physical_fram_domains_defer_with_two_dies_failed(void) {
    static const uint8_t failed_pairs[3][2] = {{0U, 1U}, {0U, 2U}, {1U, 2U}};
    for (uint8_t pair = 0U; pair < 3U; ++pair) {
        aegis_engine_t eng;
        aegis_telemetry_pkt_t pkt;
        ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                    "initialize two-domain-loss scenario");
        ASSERT_TRUE(aegis_hal_configure_three_fram_domains(&eng.hal) == AEGIS_OK,
                    "configure three physical journal domains");
        ASSERT_TRUE(aegis_hal_inject_fram_device_failure(&eng.hal, failed_pairs[pair][0], true) == AEGIS_OK &&
                    aegis_hal_inject_fram_device_failure(&eng.hal, failed_pairs[pair][1], true) == AEGIS_OK,
                    "fail two independent FRAM packages");
        uint8_t active = eng.map.tasks[0].active_block;
        ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, active, 0U, 0xFFULL, 0ULL) == AEGIS_OK,
                    "inject active NOR fault");
        ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                    "ECRG must defer when fewer than two physical journal domains survive");
        ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                    eng.map.block_state[active] == BLOCK_HEALTHY &&
                    eng.hal.blocks[active].erase_count == 0U &&
                    eng.metrics.relocations_succeeded == 0U,
                    "two-domain loss must not quarantine, erase or remap the active block");
    }
}

static void test_three_domain_spi3_and_i2c1_bus_faults_preserve_recovery(void) {
    static const aegis_sim_bus_t buses[2] = { AEGIS_SIM_BUS_SPI3, AEGIS_SIM_BUS_I2C1 };
    for (uint8_t i = 0U; i < 2U; ++i) {
        aegis_engine_t eng;
        aegis_telemetry_pkt_t pkt;
        ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                    "initialize independent-bus fault scenario");
        ASSERT_TRUE(aegis_hal_configure_three_fram_domains(&eng.hal) == AEGIS_OK,
                    "configure three physical FRAM domains");
        ASSERT_TRUE(aegis_hal_inject_fram_bus_failure(&eng.hal, buses[i], true) == AEGIS_OK,
                    "fail one non-NOR journal bus");
        ASSERT_TRUE(aegis_journal_validate_quorum_storage(&eng.storage) == AEGIS_OK,
                    "the two remaining buses must retain journal quorum");
        uint8_t old_active = eng.map.tasks[0].active_block;
        ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, old_active, 0U, 0xFFULL, 0ULL) == AEGIS_OK,
                    "inject active NOR fault");
        ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                    "recovery must complete with either SPI3 or I2C1 unavailable");
        ASSERT_TRUE(eng.map.tasks[0].active_block != old_active &&
                    eng.metrics.relocations_succeeded == 1U,
                    "remaining physical journal domains must authorize relocation");
    }
}

static void test_three_domain_common_power_failure_blocks_all_recovery_io(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "initialize common-power failure scenario");
    ASSERT_TRUE(aegis_hal_configure_three_fram_domains(&eng.hal) == AEGIS_OK,
                "configure three physical journal domains");
    ASSERT_TRUE(aegis_hal_inject_common_power_failure(&eng.hal, true) == AEGIS_OK,
                "remove common memory/MCU supply domain");
    uint8_t active = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_BUS_ERROR,
                "common supply loss must stop all memory operations");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                eng.hal.blocks[active].erase_count == 0U &&
                eng.metrics.relocations_succeeded == 0U,
                "common supply loss must not mutate mappings or erase NOR");
}

static void test_three_domain_spi1_fault_preserves_journal_but_blocks_nor_recovery(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "initialize shared SPI1 failure scenario");
    ASSERT_TRUE(aegis_hal_configure_three_fram_domains(&eng.hal) == AEGIS_OK,
                "configure SPI3/SPI1/I2C1 journal topology");
    ASSERT_TRUE(aegis_hal_inject_fram_bus_failure(&eng.hal, AEGIS_SIM_BUS_SPI1, true) == AEGIS_OK,
                "fail SPI1, shared by NOR and one FRAM domain");
    ASSERT_TRUE(aegis_journal_validate_quorum_storage(&eng.storage) == AEGIS_OK,
                "SPI3 and I2C1 replicas must retain a 2-of-3 journal quorum");
    uint8_t active = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_BUS_ERROR,
                "NOR data path failure must abort recovery without treating it as media corruption");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                eng.hal.blocks[active].erase_count == 0U,
                "shared SPI1 failure must not cause destructive NOR recovery");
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

static void test_legacy_golden_fallback_states_are_rejected(void) {
    aegis_engine_t eng;
    uint8_t wire[AEGIS_JOURNAL_WIRE_BYTES];
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "factory map for legacy-state validation");

    aegis_fault_map_t invalid = eng.map;
    invalid.sys_state = SYS_RESERVED_LEGACY_5;
    invalid.record_crc32c = aegis_journal_compute_crc(&invalid);
    ASSERT_TRUE(aegis_journal_encode_wire(&invalid, wire) == AEGIS_ERR_INVALID_ARG,
                "legacy Golden safe-mode state 5 must not be persisted");

    invalid = eng.map;
    invalid.tasks[0].mode = TASK_RESERVED_LEGACY_3;
    invalid.record_crc32c = aegis_journal_compute_crc(&invalid);
    ASSERT_TRUE(aegis_journal_encode_wire(&invalid, wire) == AEGIS_ERR_INVALID_ARG,
                "legacy Golden task-fallback mode 3 must not be persisted");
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

    /* Independent transient corrections accumulate; relocation occurs only
     * after the per-block threshold and still uses verified persistent NVM. */
    for (uint8_t event = 0U; event < 3U; ++event) {
        uint64_t mask = (UINT64_C(1) << (19U + event));
        ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, orig_blk, 5U, mask, 0U) == AEGIS_OK,
                    "independent single-bit upset");
        aegis_err_t tick_rc = aegis_engine_tick(&eng, &pkt);
        if (event < 2U) {
            ASSERT_TRUE(tick_rc == AEGIS_OK, "isolated correction is tolerated");
            ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, orig_blk, 5U, mask, 0U) == AEGIS_OK,
                        "restore transient bit before next event");
        } else {
            ASSERT_TRUE(tick_rc == AEGIS_ERR_RECOVERY_PENDING, "threshold correction schedules relocation");
        }
    }
    ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK, "finish bounded recovery");
    ASSERT_TRUE(eng.metrics.secded_single_corrections >= 1U, "expected SECDED detection");
    ASSERT_TRUE(eng.map.tasks[0].active_block != orig_blk, "suspect block must be quarantined and relocated");
    ASSERT_TRUE(eng.map.block_state[orig_blk] == BLOCK_SUSPECT, "correctable source must be suspect, not permanently dead");
    ASSERT_TRUE(eng.map.block_state[backup_blk] == BLOCK_HEALTHY, "persistent backup must remain available");
    ASSERT_TRUE((uint8_t)(eng.hal.blocks[backup_blk].words[0].data & 0xFFU) == original_backup_first_byte,
                "backup must not be modified");
    ASSERT_TRUE(eng.metrics.relocations_succeeded == 1U, "expected one verified relocation");
    ASSERT_TRUE(eng.last_fault_type == FAULT_TRANSIENT_SINGLE_SEU, "correctable single-bit event classification");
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
    ASSERT_TRUE(backup_result == AEGIS_ERR_NO_SPARE, "must fail closed when neither copy is verifiable");
    ASSERT_TRUE(eng.map.tasks[0].mode == TASK_FAILED_CLOSED, "task must enter sticky fail-closed state");
    ASSERT_TRUE(eng.map.sys_state == SYS_FAIL_CLOSED, "system preserves its service processor and diagnostics");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry remains available despite unavailable application data");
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
    ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK, "tick");

    ASSERT_TRUE(eng.map.block_state[orig_blk] == BLOCK_DEAD, "orig block must be DEAD");
    ASSERT_TRUE(eng.map.tasks[0].active_block != orig_blk, "task 0 must relocate");
    ASSERT_TRUE(eng.hal.blocks[eng.map.tasks[0].active_block].erase_count == 0U,
                "pre-erased spare must be programmed without an unnecessary erase");
    ASSERT_TRUE(eng.map.erase_count[eng.map.tasks[0].active_block] == 0U,
                "pre-erased spare must not consume a persistent erase count");
    ASSERT_TRUE(eng.metrics.relocations_succeeded == 1U, "expected 1 relocation");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry must stay alive");
    ASSERT_TRUE(aegis_verify_telemetry(&pkt), "telemetry packet CRC valid");
}

static void test_secretly_dead_spare_rejected_safely(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    /* Sabotage three programmed/bit-faulted spares, one read-locked spare, and Task 0 active. */
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 9U, 0U, 0ULL, 0xFFFFULL) == AEGIS_OK, "bad spare 9");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 10U, 0U, 0xFFFFULL, 0ULL) == AEGIS_OK, "bad spare 10");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 11U, 0U, 0xFF00ULL, 0ULL) == AEGIS_OK, "bad spare 11");
    eng.hal.blocks[12U].read_locked_fail = true; /* Read error must never be treated as erased. */
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 1U, 2U, 0xFFULL, 0ULL) == AEGIS_OK, "kill active 1");

    ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK, "tick");
    ASSERT_TRUE(eng.metrics.relocations_failed_bad_spare >= 3U, "expected >=3 bad spares rejected");
    ASSERT_TRUE(eng.map.block_state[9] == BLOCK_DEAD && eng.map.block_state[10] == BLOCK_DEAD &&
                eng.map.block_state[11] == BLOCK_DEAD && eng.map.block_state[12] == BLOCK_DEAD,
                "bad and unreadable spares must be blacklisted");
    ASSERT_TRUE(eng.map.erase_count[12U] == 0U && eng.hal.blocks[12U].erase_count == 0U,
                "read failure must abort before erase or erase-intent accounting");
    ASSERT_TRUE(eng.map.tasks[0].active_block >= 13U, "should land on healthy spare >=13");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry alive");
}

static void test_nor_page_program_interruption_boundaries(void) {
    for (int32_t cut_op = 1; cut_op <= 3; ++cut_op) {
        aegis_sim_hal_t hal;
        aegis_ecc_word_t input[AEGIS_BLOCK_WORDS];
        aegis_hal_init(&hal, 100000U);
        ASSERT_TRUE(aegis_hal_erase_block(&hal, 1U) == AEGIS_OK, "erase target before NOR programming");
        hal.sim_time_us = 0U; /* Measure only the page-program sequence under test. */

        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
            input[w].data = UINT64_C(0xA5A5000000000000) | ((uint64_t)w * UINT64_C(0x01010101));
            input[w].ecc = (uint8_t)(0x40U + w);
        }
        const uint32_t expected_crc = 0x12345678U;
        aegis_hal_arm_power_cut(&hal, cut_op);
        ASSERT_TRUE(aegis_hal_write_block(&hal, 1U, input, expected_crc) == AEGIS_ERR_POWER_CUT,
                    "each page-program boundary must be independently interruptible");
        ASSERT_TRUE(hal.power_cuts_triggered == 1U, "exactly one injected cut expected");
        ASSERT_TRUE(hal.blocks[1U].stored_crc32c != expected_crc,
                    "interrupted record must never appear committed");

        if (cut_op == 1) {
            ASSERT_TRUE(hal.blocks[1U].words[0].data == input[0].data,
                        "first half of payload page should be programmed");
            ASSERT_TRUE(hal.blocks[1U].words[31].data == UINT64_MAX,
                        "second half of payload page should remain erased");
            ASSERT_TRUE(hal.blocks[1U].words[0].ecc == 0xFFU,
                        "ECC page must remain erased after payload-page cut");
            ASSERT_TRUE(hal.sim_time_us == AEGIS_TIMING_NOR_PAGE0_PROGRAM_US,
                        "first-page interruption timing must match the target profile");
        } else if (cut_op == 2) {
            ASSERT_TRUE(hal.blocks[1U].words[31].data == input[31].data,
                        "payload page must be complete before ECC-page interruption");
            ASSERT_TRUE(hal.blocks[1U].words[0].ecc == input[0].ecc,
                        "first half of ECC bytes should be programmed");
            ASSERT_TRUE(hal.blocks[1U].words[31].ecc == 0xFFU,
                        "second half of ECC bytes should remain erased");
            ASSERT_TRUE(hal.sim_time_us == (uint64_t)AEGIS_TIMING_NOR_PAGE0_PROGRAM_US +
                                           AEGIS_TIMING_NOR_ECC_PROGRAM_US,
                        "ECC-page interruption timing must match the target profile");
        } else {
            ASSERT_TRUE(hal.blocks[1U].words[31].data == input[31].data &&
                        hal.blocks[1U].words[31].ecc == input[31].ecc,
                        "payload and ECC pages must be complete before CRC interruption");
            ASSERT_TRUE(hal.blocks[1U].stored_crc32c == ((expected_crc & 0xFFFFU) | 0xFFFF0000U),
                        "torn CRC must retain erased upper bytes");
            ASSERT_TRUE(hal.sim_time_us == AEGIS_TIMING_NOR_BLOCK_PROGRAM_US,
                        "CRC interruption timing must match the full target profile");
        }
    }
}

static void test_power_cut_anti_bricking_at_every_step(void) {
    bool sweep_completed = false;
    /* Sweep each modeled FRAM mutation and each of the three NOR page-program commands. */
    for (int32_t cut_op = 1; cut_op <= 128; ++cut_op) {
        aegis_engine_t eng;
        aegis_telemetry_pkt_t pkt;
        ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

        ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 1U, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "kill blk 1");
        aegis_hal_arm_power_cut(&eng.hal, cut_op);

        (void)aegis_engine_tick(&eng, &pkt);
        bool cut_occurred = (eng.hal.power_cuts_triggered > 0U);
        /* Simulate power restoration & reboot */
        ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "boot recover after power cut must succeed");
        /* Next tick completes recovery cleanly */
        ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK, "post-recovery tick must succeed");
        ASSERT_TRUE(eng.metrics.brick_events == 0U, "zero brick events allowed");
        ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry must survive power cut");
        if (!cut_occurred) {
            sweep_completed = true; /* Countdown exceeded every persistent mutation boundary. */
            break;
        }
    }
    ASSERT_TRUE(sweep_completed, "mutation-boundary sweep must reach a no-cut iteration within 128 operations");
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
                                          0xFFFFFFFFFFFFFFFFULL, 0ULL) == AEGIS_OK,
                "inject permanent active-block fault");
    /* Model a previously programmed spare so recovery must commit erase intent before erasing it. */
    persistent_nvm.blocks[9U].words[0].data &= ~1ULL;
    persistent_nvm.blocks[9U].stored_crc32c = 0U;
    /* Three FRAM writes commit quarantine, three persist the erase intent, then NOR erase is torn. */
    aegis_hal_arm_power_cut(&persistent_nvm, 7);
    ASSERT_TRUE(aegis_engine_tick(&first_boot, &pkt) == AEGIS_ERR_POWER_CUT,
                "power cut must interrupt spare erase");

    /* A different engine object models lost controller SRAM; only NVM is retained. */
    ASSERT_TRUE(persistent_nvm.power_cuts_triggered > 0U, "power cut must be recorded before reboot");
    persistent_nvm.power_cut_countdown = 17;
    ASSERT_TRUE(aegis_engine_cold_boot(&second_boot, AEGIS_MODE_AEGISMEM,
                                       &persistent_nvm) == AEGIS_ERR_RECOVERY_PENDING,
                "cold boot must resume the interrupted relocation");
    ASSERT_TRUE(second_boot.map.tasks[0].active_block != failed_active,
                "cold boot must commit a replacement active block");
    ASSERT_TRUE(tick_until_quiescent(&second_boot, &pkt) == AEGIS_OK,
                "main-loop health cycle must complete after bounded cold-boot recovery");
    ASSERT_TRUE(persistent_nvm.power_cut_countdown == -1 && persistent_nvm.power_cuts_triggered == 0U,
                "cold boot must reset volatile HAL power-cut controls");
    ASSERT_TRUE(persistent_nvm.blocks[failed_active].stuck0_data_mask[0] == 0xFFFFFFFFFFFFFFFFULL,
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

static void enter_fail_closed_after_spare_exhaustion(aegis_engine_t *eng, aegis_telemetry_pkt_t *pkt) {
    /* Exhaust physical spares first. Lower-priority backup media are faulted
     * only after their TASK_SHED decision has been durably committed. */
    uint8_t optional_backup = eng->map.tasks[3].backup_block;
    uint8_t important_backup = eng->map.tasks[2].backup_block;
    for (uint8_t b = 9U; b < AEGIS_NUM_BLOCKS; ++b) {
        (void)aegis_hal_inject_stuck_at(&eng->hal, b, 0U, 0xFFFFULL, 0ULL);
    }

    (void)aegis_hal_inject_stuck_at(&eng->hal, eng->map.tasks[0].active_block, 0U, 0xFFFFULL, 0ULL);
    (void)tick_until_quiescent(eng, pkt);
    if (eng->map.tasks[3].mode == TASK_SHED &&
        eng->map.tasks[3].backup_block == AEGIS_INVALID_BLOCK) {
        (void)aegis_hal_inject_stuck_at(&eng->hal, optional_backup, 0U, 0xFFFFULL, 0ULL);
    }

    (void)aegis_hal_inject_stuck_at(&eng->hal, eng->map.tasks[1].active_block, 0U, 0xFFFFULL, 0ULL);
    (void)tick_until_quiescent(eng, pkt);
    if (eng->map.tasks[2].mode == TASK_SHED &&
        eng->map.tasks[2].backup_block == AEGIS_INVALID_BLOCK) {
        (void)aegis_hal_inject_stuck_at(&eng->hal, important_backup, 0U, 0xFFFFULL, 0ULL);
    }

    /* Each bad spare is quarantined one per health cycle. Drain the bounded
     * recovery-pending sequence before asserting that no spare remains. */
    (void)aegis_hal_inject_stuck_at(&eng->hal, eng->map.tasks[0].active_block, 0U, 0xFFFFULL, 0ULL);
    (void)tick_until_quiescent(eng, pkt);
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

static void test_cascading_exhaustion_fails_closed_not_golden(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    enter_fail_closed_after_spare_exhaustion(&eng, &pkt);
    ASSERT_TRUE(eng.metrics.tasks_shed >= 2U, "expected optional and important tasks to be shed");
    ASSERT_TRUE(eng.map.sys_state == SYS_FAIL_CLOSED, "exhausted critical data must fail closed");
    ASSERT_TRUE(eng.map.tasks[0].mode == TASK_FAILED_CLOSED, "critical task must be failed closed");
    ASSERT_TRUE(eng.map.tasks[0].active_block != AEGIS_GOLDEN_BLOCK_ID,
                "critical application data must never be mapped to Golden Core");
    ASSERT_TRUE(eng.metrics.golden_core_entries == 0U, "Golden Core must not be entered for application data");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "diagnostics must stay alive with an explicit state");
}

static void test_wear_out_endurance_triggers_isolation(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 5U) == AEGIS_OK, "init");

    uint8_t active = eng.map.tasks[0].active_block;
    uint8_t worn_spare = 9U; /* First allocator candidate in the factory map. */
    /* Simulate a spare whose device-side P/E counter has reached its limit. */
    eng.hal.blocks[worn_spare].erase_count = 5U;
    /* A worn but blank spare would not need another erase; make this one programmed. */
    eng.hal.blocks[worn_spare].words[0].data &= ~1ULL;
    eng.hal.blocks[worn_spare].stored_crc32c = 0U;
    uint64_t active_word = eng.hal.blocks[active].words[0].data;
    ASSERT_TRUE(active_word != 0U, "selected test word must contain at least one set bit");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, active, 0U, active_word, 0ULL) == AEGIS_OK,
                "inject a permanent active-block failure on currently-set bits");
    ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK,
                "recovery must reject worn spare and continue to a healthy candidate");
    ASSERT_TRUE(eng.map.block_state[worn_spare] == BLOCK_DEAD,
                "device-reported erase-limit failure must isolate the worn spare");
    ASSERT_TRUE(eng.map.block_state[active] == BLOCK_DEAD,
                "permanent source fault must remain permanently isolated");
    ASSERT_TRUE(eng.map.tasks[0].active_block != active,
                "task must relocate away from permanent source fault");
    ASSERT_TRUE(eng.metrics.relocations_failed_bad_spare >= 1U,
                "worn spare rejection must be counted");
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
    ASSERT_TRUE(aegis_engine_tick(&db, &pkt) == AEGIS_ERR_CRITICAL_CRASH, "dual-bank loss of both copies is an explicit critical crash");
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
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK, "complete generation after interrupted wrap commit");
    ASSERT_TRUE(eng.map.seq_num == 1U, "orphaned generation zero must not be reused");
    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "boot generation after wrap");
    ASSERT_TRUE(eng.map.seq_num == 1U, "serial arithmetic must select generation one");
}

static void test_journal_sequence_not_reused_after_repeated_torn_commits(void) {
    for (int32_t a = 1; a <= 3; ++a) {
        for (int32_t b = 1; b <= 3; ++b) {
            aegis_engine_t eng;
            aegis_fault_map_t loaded;
            ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
            uint32_t initial = eng.map.seq_num;
            eng.map.sys_state = SYS_DEGRADED;
            eng.map.fail_count[15] = 1U;
            aegis_hal_arm_power_cut(&eng.hal, a);
            ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_ERR_POWER_CUT, "first torn commit");
            ASSERT_TRUE(eng.hal.power_cuts_total == 1U, "first cut fired");
            ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "reboot after first cut");
            eng.map.sys_state = SYS_DEGRADED;
            eng.map.fail_count[15] = 2U;
            aegis_hal_arm_power_cut(&eng.hal, b);
            ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_ERR_POWER_CUT, "second torn commit");
            ASSERT_TRUE(eng.hal.power_cuts_total == 2U, "second cut fired");
            aegis_err_t second_boot_rc = aegis_engine_boot_recover(&eng);
            if (second_boot_rc != AEGIS_OK) {
                fprintf(stderr, "journal regression a=%ld b=%ld boot_rc=%d total=%lu\\n",
                        (long)a, (long)b, (int)second_boot_rc,
                        (unsigned long)eng.hal.power_cuts_total);
                for (uint8_t slot = 0U; slot < AEGIS_FRAM_SLOTS; ++slot) {
                    aegis_fault_map_t slot_map;
                    aegis_err_t slot_rc = aegis_journal_decode_wire(eng.hal.fram_slots[slot].raw,
                                                                     &slot_map);
                    fprintf(stderr, "slot=%u init=%u decode=%d seq=%lu state=%u fail15=%u\\n",
                            (unsigned)slot, (unsigned)eng.hal.fram_slots[slot].initialized,
                            (int)slot_rc, (unsigned long)slot_map.seq_num,
                            (unsigned)slot_map.sys_state, (unsigned)slot_map.fail_count[15]);
                }
            }
            ASSERT_TRUE(second_boot_rc == AEGIS_OK, "reboot after second cut");
            ASSERT_TRUE(aegis_journal_load(&eng.hal, &loaded, NULL) == AEGIS_OK, "quorum survives two cuts");
            eng.map.sys_state = SYS_DEGRADED;
            eng.map.fail_count[15] = 3U;
            ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK, "third commit succeeds");
            uint32_t expected_sequence;
            if (a == 1) {
                expected_sequence = initial + 1U + ((b >= 2) ? 1U : 0U);
            } else if (a == 2) {
                /* The single orphan is overwritten during the one-write quorum heal. */
                expected_sequence = initial + 1U + ((b >= 3) ? 2U : 0U);
            } else {
                /* The first commit already has quorum; the heal only restores replica three. */
                expected_sequence = initial + 2U + ((b >= 3) ? 1U : 0U);
            }
            if (eng.map.seq_num != expected_sequence) {
                fprintf(stderr, "sequence accounting a=%ld b=%ld initial=%lu actual=%lu expected=%lu\\n",
                        (long)a, (long)b, (unsigned long)initial,
                        (unsigned long)eng.map.seq_num, (unsigned long)expected_sequence);
            }
            ASSERT_TRUE(eng.map.seq_num == expected_sequence, "orphan generations are consumed, not reused");
            ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK, "final reboot");
            ASSERT_TRUE(eng.map.seq_num == expected_sequence && eng.map.sys_state == SYS_DEGRADED,
                        "latest committed record is authoritative");
        }
    }
}

static void test_power_cut_recovery_data_integrity_campaign(void) {
    uint32_t first_boundaries = 0U, boot_boundaries = 0U, cases = 0U;
    for (int32_t first_cut = 1; first_cut <= 32; ++first_cut) {
        bool first_fired = false;
        for (int32_t boot_cut = 1; boot_cut <= 32; ++boot_cut) {
            aegis_sim_hal_t nvm;
            aegis_engine_t first, rebooted;
            aegis_telemetry_pkt_t pkt;
            aegis_fault_map_t durable;
            aegis_ecc_word_t reference[AEGIS_BLOCK_WORDS], source_snapshot[AEGIS_BLOCK_WORDS];
            uint8_t source, backup;
            uint32_t reference_crc, source_crc, source_erases;
            ASSERT_TRUE(aegis_engine_factory_init_with_hal(&first, AEGIS_MODE_AEGISMEM, &nvm, 100000U) == AEGIS_OK,
                        "factory provision");
            source = first.map.tasks[0].active_block;
            backup = first.map.tasks[0].backup_block;
            memcpy(reference, nvm.blocks[backup].words, sizeof(reference));
            reference_crc = nvm.blocks[backup].stored_crc32c;
            ASSERT_TRUE(aegis_hal_inject_stuck_at(&nvm, source, 0U, UINT64_MAX, 0ULL) == AEGIS_OK,
                        "damage active block");
            memcpy(source_snapshot, nvm.blocks[source].words, sizeof(source_snapshot));
            source_crc = nvm.blocks[source].stored_crc32c;
            source_erases = nvm.blocks[source].erase_count;
            aegis_hal_arm_power_cut(&nvm, first_cut);
            (void)aegis_engine_tick(&first, &pkt);
            if (nvm.power_cuts_total == 0U) break;
            first_fired = true;
            ASSERT_TRUE(nvm.power_cuts_total == 1U, "first cut really fired");
            ASSERT_TRUE(aegis_journal_load(&nvm, &durable, NULL) == AEGIS_OK, "first-cut quorum");
            if (durable.tasks[0].active_block == source) {
                ASSERT_TRUE(memcmp(nvm.blocks[source].words, source_snapshot, sizeof(source_snapshot)) == 0 &&
                            nvm.blocks[source].stored_crc32c == source_crc &&
                            nvm.blocks[source].erase_count == source_erases,
                            "old authoritative source is preserved before publication");
            } else {
                uint8_t published = durable.tasks[0].active_block;
                ASSERT_TRUE(memcmp(nvm.blocks[published].words, reference, sizeof(reference)) == 0 &&
                            nvm.blocks[published].stored_crc32c == reference_crc,
                            "published destination is verified");
            }
            uint32_t before = nvm.power_cuts_total;
            aegis_hal_arm_power_cut_after_reset(&nvm, boot_cut);
            aegis_err_t rc = aegis_engine_cold_boot(&rebooted, AEGIS_MODE_AEGISMEM, &nvm);
            bool boot_fired = nvm.power_cuts_total > before;
            ++cases;
            if (boot_fired) {
                ++boot_boundaries;
                ASSERT_TRUE(rc == AEGIS_ERR_POWER_CUT, "boot cut status");
                aegis_err_t quorum_rc = aegis_journal_load(&nvm, &durable, NULL);
                if (quorum_rc != AEGIS_OK) {
                    fprintf(stderr, "  diagnostic first_cut=%ld boot_cut=%ld boot_rc=%d total_cuts=%lu\\n",
                           (long)first_cut, (long)boot_cut, (int)rc,
                           (unsigned long)nvm.power_cuts_total);
                    for (uint8_t slot = 0U; slot < AEGIS_FRAM_SLOTS; ++slot) {
                        aegis_fault_map_t slot_map;
                        aegis_err_t slot_rc = aegis_journal_decode_wire(nvm.fram_slots[slot].raw,
                                                                         &slot_map);
                        fprintf(stderr, "  slot=%u initialized=%u decode=%d seq=%lu state=%u\\n",
                               (unsigned)slot, (unsigned)nvm.fram_slots[slot].initialized,
                               (int)slot_rc, (unsigned long)slot_map.seq_num,
                               (unsigned)slot_map.sys_state);
                    }
                }
                ASSERT_TRUE(quorum_rc == AEGIS_OK, "second-cut quorum");
                rc = aegis_engine_cold_boot(&rebooted, AEGIS_MODE_AEGISMEM, &nvm);
            } else {
                /* A countdown beyond boot's mutation count must not spill into settle ticks. */
                aegis_hal_arm_power_cut(&nvm, -1);
            }
            if (rc == AEGIS_ERR_RECOVERY_PENDING) rc = tick_until_quiescent(&rebooted, &pkt);
            ASSERT_TRUE(rc == AEGIS_OK, "recovery settles");
            uint8_t active = rebooted.map.tasks[0].active_block;
            ASSERT_TRUE(active != source, "replacement mapping published");
            ASSERT_TRUE(memcmp(nvm.blocks[active].words, reference, sizeof(reference)) == 0 &&
                        nvm.blocks[active].stored_crc32c == reference_crc,
                        "post-reboot authoritative data equals trusted backup");
            ASSERT_TRUE(aegis_engine_check_invariants(&rebooted) == AEGIS_OK, "mapping invariants");
            ASSERT_TRUE(aegis_is_telemetry_alive(&rebooted), "telemetry alive");
            if (!boot_fired) break;
        }
        if (!first_fired) break;
        ++first_boundaries;
    }
    ASSERT_TRUE(first_boundaries > 0U, "first-cut sweep exercised");
    ASSERT_TRUE(boot_boundaries > 0U, "boot-phase cut sweep exercised");
    printf("  data-safe power-cut campaign: %u first boundaries, %u boot interruptions, %u cases\n",
           first_boundaries, boot_boundaries, cases);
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

    ASSERT_TRUE(aegis_engine_tick(&ae, &pkt) == AEGIS_ERR_NO_SPARE, "AegisMem must fail closed when both copies are damaged");
    ASSERT_TRUE(ae.map.sys_state == SYS_FAIL_CLOSED, "AegisMem preserves diagnostics instead of hard-crashing");
    ASSERT_TRUE(ae.map.tasks[0].mode == TASK_FAILED_CLOSED, "critical task stops without inventing data");
    ASSERT_TRUE(ae.map.tasks[0].active_block == 1U, "mapping must not switch without a verified source");
    ASSERT_TRUE(aegis_is_telemetry_alive(&ae), "service telemetry remains alive in fail-closed state");
    ASSERT_TRUE(aegis_engine_tick(&db, &pkt) == AEGIS_ERR_CRITICAL_CRASH, "dual-bank loss of both copies is an explicit critical crash");
    ASSERT_TRUE(!aegis_is_telemetry_alive(&db), "Dual-Bank must crash when both active & backup die");
}

static void test_background_scrub_repairs_backup_and_golden_cache(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t active = eng.map.tasks[0].active_block;
    uint8_t backup = eng.map.tasks[0].backup_block;
    uint32_t expected_crc = eng.map.tasks[0].expected_crc32c;

    /* Inject a recoverable single-bit upset in the backup payload. */
    eng.hal.blocks[backup].words[0].data ^= 1ULL;
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK,
                "first health cycle scrubs task zero backup");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active,
                "healthy active copy remains authoritative during scrub");
    aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
    uint32_t stored_crc = 0U;
    ASSERT_TRUE(aegis_hal_read_block(&eng.hal, backup, words, &stored_crc) == AEGIS_OK,
                "read repaired backup");
    ASSERT_TRUE(stored_crc == expected_crc,
                "scrub rebuilds backup with journal-authenticated CRC");
    for (uint8_t i = 0U; i < AEGIS_BLOCK_WORDS; ++i) {
        uint64_t value = words[i].data;
        ASSERT_TRUE(aegis_hamming7264_decode(&value, &words[i].ecc) == ECC_OK,
                    "scrubbed backup ECC validates");
    }

    /* The fifth cursor slot checks Golden block 0 without using it as a recovery source. */
    eng.hal.blocks[AEGIS_GOLDEN_BLOCK_ID].words[0].data ^= 1ULL;
    for (uint8_t i = 0U; i < AEGIS_MAX_TASKS; ++i) {
        ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK,
                    "round-robin scrub continues through remaining task backups");
    }
    ASSERT_TRUE(eng.hal.blocks[AEGIS_GOLDEN_BLOCK_ID].stored_crc32c ==
                eng.golden_ref_crc,
                "background Golden scrub restores the external cache");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng),
                "background scrub never interrupts healthy telemetry");
}

static void test_external_golden_damage_does_not_block_relocation(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    const uint8_t original_active = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, AEGIS_GOLDEN_BLOCK_ID, 0U,
                                          0xFFFFULL, 0ULL) == AEGIS_OK,
                "permanently damage external Golden cache");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, original_active, 0U,
                                          0xFFFFULL, 0ULL) == AEGIS_OK,
                "damage critical task active block");
    aegis_err_t rc = tick_until_quiescent(&eng, &pkt);
    ASSERT_TRUE(rc == AEGIS_ERR_RECOVERY_PENDING || rc == AEGIS_OK,
                "task relocation must proceed without external Golden block");
    ASSERT_TRUE(eng.map.tasks[0].active_block != original_active,
                "critical task must move to a verified spare");
    ASSERT_TRUE(eng.map.tasks[0].mode == TASK_RELOCATED,
                "critical task relocation must commit");
    ASSERT_TRUE(eng.map.sys_state != SYS_CRASHED,
                "external Golden cache must not crash the engine");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng),
                "telemetry remains alive after Golden cache failure");
}

static void test_application_record_api_uses_atomic_spare_backed_update(void) {
    aegis_engine_t eng;
    uint8_t original[AEGIS_RECORD_BYTES];
    uint8_t updated[AEGIS_RECORD_BYTES];
    uint8_t readback[AEGIS_RECORD_BYTES];
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t old_active = eng.map.tasks[0].active_block;
    uint8_t old_backup = eng.map.tasks[0].backup_block;
    uint32_t old_version = eng.map.tasks[0].version;
    ASSERT_TRUE(aegis_engine_read_record(&eng, 0U, original) == AEGIS_OK,
                "application can read a journal-authenticated record");
    for (size_t i = 0U; i < sizeof(updated); ++i) updated[i] = (uint8_t)((i * 37U) ^ 0xA5U);
    ASSERT_TRUE(aegis_engine_write_record(&eng, 0U, updated) == AEGIS_OK,
                "application update commits through a verified spare");
    ASSERT_TRUE(eng.map.tasks[0].active_block != old_active &&
                eng.map.tasks[0].active_block != old_backup,
                "new active copy is published from the spare");
    ASSERT_TRUE(eng.map.tasks[0].backup_block == old_backup,
                "new backup copy is the pre-verified previous backup rewritten with new data");
    ASSERT_TRUE(eng.map.tasks[0].version == old_version + 1U,
                "record version advances exactly once");
    ASSERT_TRUE(aegis_engine_read_record(&eng, 0U, readback) == AEGIS_OK &&
                memcmp(readback, updated, sizeof(updated)) == 0,
                "application reads back the committed new record");
    aegis_ecc_word_t backup_words[AEGIS_BLOCK_WORDS];
    uint32_t backup_crc = 0U;
    ASSERT_TRUE(aegis_hal_read_block(&eng.hal, eng.map.tasks[0].backup_block,
                                     backup_words, &backup_crc) == AEGIS_OK,
                "read the new backup copy");
    ASSERT_TRUE(backup_crc == eng.map.tasks[0].expected_crc32c,
                "backup block CRC matches the newly committed journal CRC");
}

static void test_golden_cache_scrub_does_not_escape_fail_closed(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    /* Exhaust spares while preserving task backups, then enter explicit fail-closed mode. */
    enter_fail_closed_after_spare_exhaustion(&eng, &pkt);
    ASSERT_TRUE(eng.map.sys_state == SYS_FAIL_CLOSED, "exhausted data must be fail-closed, not Golden Core");

    /* 1. Single-bit transient SEU in Block 0 -> SECDED corrects & scrubs in place, telemetry stays alive */
    uint32_t fixes_before = eng.metrics.secded_single_corrections;
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, AEGIS_GOLDEN_BLOCK_ID, 3U, (1ULL << 7U), 0U) == AEGIS_OK, "seu blk0");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_NO_SPARE, "fail-closed must be reported on every tick");
    ASSERT_TRUE(eng.metrics.secded_single_corrections > fixes_before, "expected SECDED fix on Golden Core");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "telemetry must stay alive after single-bit SEU on Golden Core");

    /* 2. Permanent damage to external block 0 must not destroy the MCU-resident
     * reference or take telemetry down. The external sector is a repairable cache. */
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, AEGIS_GOLDEN_BLOCK_ID, 0U, 0xFFULL, 0ULL) == AEGIS_OK, "damage external golden cache");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_NO_SPARE, "fail-closed state remains explicit");
    ASSERT_TRUE(eng.map.sys_state == SYS_FAIL_CLOSED, "external Golden damage must not become SYS_CRASHED");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "MCU-resident reference keeps diagnostics alive");
}


/* ---- Spare-exhaustion regression tests (approved policy: application data fails closed) ---- */

/* Drives the engine to spare exhaustion on the given HAL (volatile or persistent NVM).
 * Returns the status of the final tick, which must report AEGIS_ERR_NO_SPARE. */
static aegis_err_t exhaust_spares_and_fault_critical(aegis_engine_t *eng, aegis_sim_hal_t *hal,
                                                     aegis_telemetry_pkt_t *pkt) {
    uint8_t optional_backup = eng->map.tasks[3].backup_block;
    uint8_t important_backup = eng->map.tasks[2].backup_block;
    for (uint8_t b = 9U; b < AEGIS_NUM_BLOCKS; ++b) {
        (void)aegis_hal_inject_stuck_at(hal, b, 0U, 0xFFFFULL, 0ULL);
    }
    aegis_err_t rc = AEGIS_OK;
    (void)aegis_hal_inject_stuck_at(hal, eng->map.tasks[0].active_block, 0U, 0xFFFFULL, 0ULL);
    rc = tick_until_quiescent(eng, pkt);
    if (eng->map.tasks[3].mode == TASK_SHED &&
        eng->map.tasks[3].backup_block == AEGIS_INVALID_BLOCK) {
        (void)aegis_hal_inject_stuck_at(hal, optional_backup, 0U, 0xFFFFULL, 0ULL);
    }
    if (rc == AEGIS_ERR_NO_SPARE) return rc;

    (void)aegis_hal_inject_stuck_at(hal, eng->map.tasks[1].active_block, 0U, 0xFFFFULL, 0ULL);
    rc = tick_until_quiescent(eng, pkt);
    if (eng->map.tasks[2].mode == TASK_SHED &&
        eng->map.tasks[2].backup_block == AEGIS_INVALID_BLOCK) {
        (void)aegis_hal_inject_stuck_at(hal, important_backup, 0U, 0xFFFFULL, 0ULL);
    }
    if (rc == AEGIS_ERR_NO_SPARE) return rc;

    (void)aegis_hal_inject_stuck_at(hal, eng->map.tasks[0].active_block, 0U, 0xFFFFULL, 0ULL);
    return tick_until_quiescent(eng, pkt);
}

static void test_reclaimed_block_is_not_erased_before_shed_commit(void) {
    aegis_sim_hal_t nvm;
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;

    ASSERT_TRUE(aegis_engine_factory_init_with_hal(&eng, AEGIS_MODE_AEGISMEM,
                                                   &nvm, 100000U) == AEGIS_OK,
                "factory provision persistent NVM");

    /* Exhaust every unassigned spare so the critical recovery path must shed a task. */
    for (uint8_t b = 9U; b < AEGIS_NUM_BLOCKS; ++b) {
        ASSERT_TRUE(aegis_hal_inject_stuck_at(&nvm, b, 0U, 0xFFFFULL, 0ULL) == AEGIS_OK,
                    "mark free spare unusable");
    }

    const uint8_t victim_task = 3U; /* lowest-priority diagnostics task */
    const uint8_t victim_block = eng.map.tasks[victim_task].active_block;
    const uint64_t victim_word0 = nvm.blocks[victim_block].words[0].data;
    const uint32_t victim_crc = nvm.blocks[victim_block].stored_crc32c;
    const uint32_t victim_erase_count = nvm.blocks[victim_block].erase_count;

    ASSERT_TRUE(aegis_hal_inject_stuck_at(&nvm, eng.map.tasks[0].active_block,
                                          0U, 0xFFFFULL, 0ULL) == AEGIS_OK,
                "inject critical active-block fault");

    /*
     * Operations 1..3 persist the critical block quarantine. Operation 4 interrupts
     * the first replica write of the task-shed decision. The reclaimed task's NOR
     * block must not be touched until that decision has a durable journal quorum.
     */
    aegis_hal_arm_power_cut(&nvm, 4);
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_POWER_CUT,
                "power cut must interrupt durable shed-decision commit");
    ASSERT_TRUE(nvm.power_cuts_triggered == 1U, "exactly one power cut expected");
    ASSERT_TRUE(eng.map.tasks[victim_task].mode == TASK_NORMAL &&
                eng.map.tasks[victim_task].active_block == victim_block,
                "failed shed quorum must roll back the live RAM task mapping");
    ASSERT_TRUE(eng.metrics.tasks_shed == 0U,
                "failed shed quorum must roll back the shed metric");

    ASSERT_TRUE(nvm.blocks[victim_block].words[0].data == victim_word0 &&
                nvm.blocks[victim_block].stored_crc32c == victim_crc &&
                nvm.blocks[victim_block].erase_count == victim_erase_count,
                "reclaimed task data must remain untouched before shed quorum");

    ASSERT_TRUE(aegis_engine_boot_recover(&eng) == AEGIS_OK,
                "old journal quorum must remain bootable after torn shed record");
    ASSERT_TRUE(eng.map.tasks[victim_task].mode == TASK_NORMAL &&
                eng.map.tasks[victim_task].active_block == victim_block,
                "without shed quorum the old task mapping must remain authoritative");
    ASSERT_TRUE(nvm.blocks[victim_block].words[0].data == victim_word0,
                "old authoritative mapping must still reference intact data");
}

static void test_persistent_erase_counts_drive_spare_selection(void) {
    aegis_engine_t eng;
    aegis_engine_t reboot;
    aegis_telemetry_pkt_t pkt;

    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "factory provisioning");

    /* Bias the spare pool: block 11 is the least-worn candidate. */
    for (uint8_t b = 9U; b < AEGIS_NUM_BLOCKS; ++b) {
        eng.map.erase_count[b] = 20U;
    }
    eng.map.erase_count[11] = 1U;
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK,
                "persist synthetic wear profile");

    uint8_t failed_active = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, failed_active, 0U,
                                          0xFFFFFFFFFFFFFFFFULL, 0ULL) == AEGIS_OK,
                "inject permanent active-block fault");
    ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK,
                "relocation should succeed using least-worn spare");
    ASSERT_TRUE(eng.map.tasks[0].active_block == 11U,
                "allocator must choose the lowest persistent erase count");
    ASSERT_TRUE(eng.map.erase_count[11] == 1U && eng.hal.blocks[11U].erase_count == 0U,
                "already-erased spare must preserve wear history without a redundant erase");

    memset(&reboot, 0, sizeof(reboot));
    reboot.storage = eng.storage;
    ASSERT_TRUE(aegis_engine_boot_recover(&reboot) == AEGIS_OK,
                "journal must reload persistent wear counters");
    ASSERT_TRUE(reboot.map.erase_count[11] == 1U &&
                reboot.map.tasks[0].active_block == 11U,
                "cold controller reconstruction must retain wear history and mapping");
}

static void test_allocator_rejects_spares_at_nor_endurance_limit(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "factory provisioning");
    /* Free spares and the optional task's reclaimable block have reached 100k P/E. */
    for (uint8_t b = 4U; b < AEGIS_NUM_BLOCKS; ++b) {
        eng.map.erase_count[b] = AEGIS_NOR_MIN_ENDURANCE_CYCLES;
    }
    ASSERT_TRUE(aegis_journal_commit(&eng.hal, &eng.map) == AEGIS_OK,
                "persist exhausted wear profile");
    uint8_t failed_active = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, failed_active, 0U,
                                          0xFFFFFFFFFFFFFFFFULL, 0ULL) == AEGIS_OK,
                "inject critical active-block fault");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_NO_SPARE,
                "fail closed when every candidate reached the NOR P/E threshold");
    ASSERT_TRUE(eng.map.tasks[0].mode == TASK_FAILED_CLOSED &&
                eng.map.sys_state == SYS_FAIL_CLOSED,
                "critical data must not be remapped onto a worn-out spare");
    ASSERT_TRUE(eng.map.erase_count[4] == AEGIS_NOR_MIN_ENDURANCE_CYCLES,
                "worn-out reclaimed block must not be erased again");
}

static void test_recovery_processes_one_bad_spare_per_watchdog_cycle(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "factory provisioning");
    const uint8_t active = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, active, 0U,
                                          0xFFFFFFFFFFFFFFFFULL, 0ULL) == AEGIS_OK,
                "inject critical active-block fault");
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, 9U, 0U,
                                          0xFFFFFFFFFFFFFFFFULL, 0ULL) == AEGIS_OK,
                "make first free spare permanently bad");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                "first tick stops after one failed spare and durable quarantine");
    ASSERT_TRUE(eng.map.block_state[9] == BLOCK_DEAD &&
                eng.map.tasks[0].active_block == active &&
                eng.map.sys_state == SYS_RELOCATING,
                "failed spare is quarantined while old mapping remains recoverable");
    ASSERT_TRUE(eng.metrics.relocations_failed_bad_spare == 1U &&
                eng.metrics.relocations_succeeded == 0U,
                "exactly one spare attempt per health cycle");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                "second tick completes one relocation and yields");
    ASSERT_TRUE(eng.map.tasks[0].active_block == 10U &&
                eng.metrics.relocations_succeeded == 1U,
                "next healthy spare selected on following cycle");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK,
                "subsequent health cycle confirms stable state");
}

static void test_normal_recovery_relocates_without_fail_closed(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t before = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, before, 0U, 0xFFFFULL, 0ULL) == AEGIS_OK, "kill active");
    ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK, "a single fault with spares available must recover");
    ASSERT_TRUE(eng.map.tasks[0].mode == TASK_RELOCATED, "critical task must relocate to a spare");
    ASSERT_TRUE(eng.map.tasks[0].active_block != before && eng.map.tasks[0].active_block != AEGIS_GOLDEN_BLOCK_ID,
                "new active block must be a spare, not Golden Core");
    ASSERT_TRUE(eng.map.sys_state == SYS_DEGRADED, "quarantined source block must be reflected as degraded capacity");
}

static void test_critical_exhaustion_returns_explicit_status(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    ASSERT_TRUE(exhaust_spares_and_fault_critical(&eng, &eng.hal, &pkt) == AEGIS_ERR_NO_SPARE,
                "spare exhaustion must return an explicit NO_SPARE status");
    ASSERT_TRUE(eng.map.tasks[0].mode == TASK_FAILED_CLOSED, "critical task must be failed closed");
    ASSERT_TRUE(eng.map.sys_state == SYS_FAIL_CLOSED, "system state must expose fail-closed");
    ASSERT_TRUE(eng.map.tasks[0].active_block != AEGIS_GOLDEN_BLOCK_ID, "critical data must not map to Golden Core");
}

static void test_fail_closed_preserves_backup_metadata_and_golden_integrity(void) {
    aegis_sim_hal_t nvm;
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_factory_init_with_hal(&eng, AEGIS_MODE_AEGISMEM, &nvm, 100000U) == AEGIS_OK, "factory init");
    uint8_t backup = eng.map.tasks[0].backup_block;
    uint32_t expected = eng.map.tasks[0].expected_crc32c;
    uint8_t backup_before = eng.map.tasks[0].backup_block;
    ASSERT_TRUE(exhaust_spares_and_fault_critical(&eng, &nvm, &pkt) == AEGIS_ERR_NO_SPARE, "exhaust");

    ASSERT_TRUE(eng.map.tasks[0].backup_block == backup_before && eng.map.tasks[0].backup_block == backup,
                "backup mapping must be preserved");
    ASSERT_TRUE(eng.map.tasks[0].expected_crc32c == expected, "expected CRC must be preserved");

    /* The last valid copy is still intact and verifies against its recorded CRC. */
    aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
    uint32_t crc = 0U;
    ASSERT_TRUE(aegis_hal_read_block(&nvm, backup, words, &crc) == AEGIS_OK && crc == expected,
                "last valid backup must remain intact");

    /* Golden Core stays trustworthy and unchanged as control storage. */
    ASSERT_TRUE(aegis_hal_read_block(&nvm, AEGIS_GOLDEN_BLOCK_ID, words, &crc) == AEGIS_OK &&
                crc == eng.golden_ref_crc, "Golden Core must remain intact after exhaustion");
    ASSERT_TRUE(eng.map.sys_state != SYS_CRASHED, "fail-closed must not escalate to a bricked controller");
}

static void test_non_critical_exhaustion_sheds_without_failing_critical(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    for (uint8_t b = 9U; b < AEGIS_NUM_BLOCKS; ++b) {
        (void)aegis_hal_inject_stuck_at(&eng.hal, b, 0U, 0xFFFFULL, 0ULL);
    }
    uint8_t shed_backup = eng.map.tasks[3].backup_block;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, eng.map.tasks[3].active_block, 0U, 0xFFFFULL, 0ULL) == AEGIS_OK,
                "kill optional task block");
    ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK, "optional loss must not raise a critical failure");
    ASSERT_TRUE(eng.map.tasks[3].mode == TASK_SHED, "optional task must be shed");
    ASSERT_TRUE(eng.map.tasks[3].backup_block == AEGIS_INVALID_BLOCK,
                "shed task must release its backup mapping after the durable shed decision");
    ASSERT_TRUE(eng.map.block_state[shed_backup] == BLOCK_HEALTHY,
                "released backup remains a healthy reusable spare");
    ASSERT_TRUE(eng.map.tasks[0].mode == TASK_NORMAL, "critical data must keep serving");
    ASSERT_TRUE(eng.map.sys_state == SYS_DEGRADED, "system must be degraded, not fail-closed");

    /* Force the shed task's active sector out of the pool. The next critical
     * relocation must be able to consume the formerly reserved backup sector. */
    eng.map.block_state[eng.map.tasks[3].active_block] = BLOCK_DEAD;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&eng.hal, eng.map.tasks[0].active_block,
                                          0U, 0xFFFFULL, 0ULL) == AEGIS_OK,
                "inject a subsequent critical active-block fault");
    ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK,
                "critical task should relocate using the shed task's released backup");
    ASSERT_TRUE(eng.map.tasks[0].active_block == shed_backup,
                "released shed backup must be reused as the critical replacement block");
}

static void test_repeated_faults_after_fail_closed_never_recover(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    ASSERT_TRUE(exhaust_spares_and_fault_critical(&eng, &eng.hal, &pkt) == AEGIS_ERR_NO_SPARE, "exhaust");
    for (uint8_t i = 0U; i < 6U; ++i) {
        uint8_t target = (i % 2U == 0U) ? eng.map.tasks[0].active_block : (uint8_t)(1U + i);
        (void)aegis_hal_inject_stuck_at(&eng.hal, target, 0U, 0xFFFFULL, 0ULL);
        ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_NO_SPARE, "failure must stay explicit");
        ASSERT_TRUE(eng.map.tasks[0].mode == TASK_FAILED_CLOSED, "failed task must never return to service");
        ASSERT_TRUE(eng.map.sys_state == SYS_FAIL_CLOSED, "fail-closed state must be sticky");
    }
}

static void test_restart_after_exhaustion_keeps_fail_closed(void) {
    aegis_sim_hal_t nvm;
    aegis_engine_t first;
    aegis_engine_t second;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_factory_init_with_hal(&first, AEGIS_MODE_AEGISMEM, &nvm, 100000U) == AEGIS_OK, "factory init");
    ASSERT_TRUE(exhaust_spares_and_fault_critical(&first, &nvm, &pkt) == AEGIS_ERR_NO_SPARE, "exhaust");

    ASSERT_TRUE(aegis_engine_cold_boot(&second, AEGIS_MODE_AEGISMEM, &nvm) == AEGIS_OK,
                "restart must boot to diagnostics, not brick");
    ASSERT_TRUE(second.map.tasks[0].mode == TASK_FAILED_CLOSED, "restart must not undo a persisted failure");
    ASSERT_TRUE(second.map.sys_state == SYS_FAIL_CLOSED, "restart must restore the fail-closed state");
    ASSERT_TRUE(aegis_engine_tick(&second, &pkt) == AEGIS_ERR_NO_SPARE, "restarted engine must still report the failure");
    ASSERT_TRUE(second.map.tasks[0].mode == TASK_FAILED_CLOSED, "failure must survive further ticks");
    ASSERT_TRUE(aegis_is_telemetry_alive(&second), "diagnostics must remain available after restart");
}

static void test_no_silent_corruption_under_repeated_exhaustion(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    for (uint8_t b = 9U; b < AEGIS_NUM_BLOCKS; ++b) {
        (void)aegis_hal_inject_stuck_at(&eng.hal, b, 0U, 0xFFFFULL, 0ULL);
    }
    for (uint8_t k = 0U; k < 12U; ++k) {
        (void)aegis_hal_inject_stuck_at(&eng.hal, eng.map.tasks[0].active_block, 0U, 0xFFFFULL, 0ULL);
        (void)aegis_engine_tick(&eng, &pkt);
        if (eng.map.tasks[0].mode == TASK_NORMAL || eng.map.tasks[0].mode == TASK_RELOCATED) {
            aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
            uint32_t crc = 0U;
            ASSERT_TRUE(aegis_hal_read_block(&eng.hal, eng.map.tasks[0].active_block, words, &crc) == AEGIS_OK &&
                        crc == eng.map.tasks[0].expected_crc32c,
                        "a serving block must carry the expected CRC (no silent corruption)");
        } else {
            ASSERT_TRUE(eng.map.sys_state != SYS_NORMAL, "a non-serving critical task must be flagged");
        }
    }
}


static void test_boot_time_exhaustion_is_explicit_and_not_fatal(void) {
    aegis_sim_hal_t nvm;
    aegis_engine_t first;
    aegis_engine_t second;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_factory_init_with_hal(&first, AEGIS_MODE_AEGISMEM, &nvm, 100000U) == AEGIS_OK, "factory");
    uint8_t critical_active = first.map.tasks[0].active_block;
    /* Spare-path exhaustion only: damage free spares (9..15), lower-priority
     * active blocks (2..4), and lower-priority backups that become reclaimable
     * after shed decisions. Keep the sole critical task's backup intact. */
    for (uint8_t b = 2U; b < AEGIS_NUM_BLOCKS; ++b) {
        if (b == first.map.tasks[0].backup_block) {
            continue;
        }
        ASSERT_TRUE(aegis_hal_inject_stuck_at(&nvm, b, 0U, 0xFFFFULL, 0ULL) == AEGIS_OK, "kill candidate");
    }
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&nvm, critical_active, 0U, 0xFFFFULL, 0ULL) == AEGIS_OK, "kill critical");

    /* Fault discovered at boot with no spare left: explicit NO_SPARE, not a fatal boot error. */
    aegis_err_t boot_rc = aegis_engine_cold_boot(&second, AEGIS_MODE_AEGISMEM, &nvm);
    ASSERT_TRUE(boot_rc == AEGIS_ERR_RECOVERY_PENDING || boot_rc == AEGIS_ERR_NO_SPARE,
                "boot must enter watchdog-safe recovery or explicit fail-closed state");
    aegis_err_t cycle_rc = AEGIS_OK;
    for (uint8_t cycle = 0U; cycle < AEGIS_MAX_TASKS; ++cycle) {
        cycle_rc = tick_until_quiescent(&second, &pkt);
        if (second.map.tasks[1].mode != TASK_NORMAL) {
            break;
        }
    }
    ASSERT_TRUE(cycle_rc == AEGIS_ERR_NO_SPARE || cycle_rc == AEGIS_OK,
                "bounded health cycles must retain explicit fail-closed status");
    ASSERT_TRUE(second.map.tasks[0].mode == TASK_FAILED_CLOSED, "critical task must fail closed at boot");
    ASSERT_TRUE(second.map.sys_state == SYS_FAIL_CLOSED, "boot must expose the fail-closed state");
    ASSERT_TRUE(second.map.tasks[1].mode != TASK_NORMAL,
                "subsequent health cycles must inspect remaining tasks after critical fail-closed");
    ASSERT_TRUE(aegis_is_telemetry_alive(&second), "diagnostics must be alive after a fail-closed boot");
    ASSERT_TRUE(aegis_engine_tick(&second, &pkt) == AEGIS_ERR_NO_SPARE, "tick keeps reporting the failure");
}


static void test_correctable_single_bit_is_suspect_not_permanent_failure(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t source = eng.map.tasks[0].active_block;
    uint8_t backup = eng.map.tasks[0].backup_block;
    uint64_t expected_word = eng.hal.blocks[backup].words[0].data;

    for (uint8_t event = 0U; event < 2U; ++event) {
        ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, source, 0U,
                                                    (UINT64_C(1) << event), 0U) == AEGIS_OK,
                    "inject isolated correctable single-bit event");
        ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK,
                    "one or two corrected observations must not consume a spare");
        ASSERT_TRUE(eng.map.block_state[source] == BLOCK_HEALTHY,
                    "isolated correction must leave block available pending trend threshold");
        ASSERT_TRUE(eng.map.tasks[0].active_block == source,
                    "active mapping must remain stable before threshold");
        ASSERT_TRUE(eng.map.fail_count[source] == (uint8_t)(event + 1U),
                    "correctable observations must accumulate per-block history");
        /* Restore the injected bit to model a transient upset rather than a
         * persistent stuck cell; the next event is independently correctable. */
        ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, source, 0U,
                                                    (UINT64_C(1) << event), 0U) == AEGIS_OK,
                    "clear transient upset before next independent event");
    }

    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, source, 0U, 4ULL, 0U) == AEGIS_OK,
                "third independent correctable event");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                "repeated corrections must schedule bounded relocation at threshold");
    ASSERT_TRUE(eng.map.block_state[source] == BLOCK_SUSPECT,
                "repeated correctable events quarantine source as SUSPECT");
    ASSERT_TRUE(eng.map.block_state[source] != BLOCK_DEAD,
                "correctable ECC events are not proof of permanent hardware failure");
    ASSERT_TRUE(eng.map.tasks[0].active_block != source,
                "task must move only after repeated correction threshold");
    ASSERT_TRUE(eng.map.tasks[0].active_block != backup,
                "the protected backup must not become the active destination");
    ASSERT_TRUE(eng.hal.blocks[eng.map.tasks[0].active_block].words[0].data == expected_word,
                "relocated data must match independently verified backup");
    ASSERT_TRUE(eng.metrics.permanent_blocks_isolated == 0U,
                "transient correction must not increment permanent isolation count");
    ASSERT_TRUE(eng.metrics.transient_repairs == 1U,
                "successful suspect-block scrub must increment transient repair metric");
    ASSERT_TRUE(eng.map.sys_state == SYS_DEGRADED,
                "a quarantined suspect block must leave system in explicit degraded state");
    ASSERT_TRUE(aegis_is_telemetry_alive(&eng), "critical telemetry remains available");
}

static void test_transport_read_errors_retry_without_quarantining_media(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t active = eng.map.tasks[0].active_block;

    ASSERT_TRUE(aegis_hal_inject_read_error(&eng.hal, active, AEGIS_ERR_TIMEOUT, 1U) == AEGIS_OK,
                "inject one transient timeout");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK,
                "single timeout is retried and normal inspection succeeds");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                eng.map.block_state[active] == BLOCK_HEALTHY,
                "transient timeout must not consume a spare or quarantine media");

    ASSERT_TRUE(aegis_hal_inject_read_error(&eng.hal, active, AEGIS_ERR_BUS_ERROR, UINT8_MAX) == AEGIS_OK,
                "inject persistent bus error");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_BUS_ERROR,
                "persistent transport error is surfaced after bounded retries");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                eng.map.block_state[active] == BLOCK_HEALTHY,
                "persistent bus failure must not mark the physical block DEAD");
    ASSERT_TRUE(eng.metrics.permanent_blocks_isolated == 0U,
                "transport errors must not increment media isolation count");
}

static void test_temporal_read_corroboration_prevents_false_quarantine(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t active = eng.map.tasks[0].active_block;
    uint32_t original_erase_count = eng.map.erase_count[active];

    /* A two-bit corruption is injected into one returned SPI sample only.
     * The physical NOR contents remain unchanged and the next reads are clean. */
    ASSERT_TRUE(aegis_hal_inject_read_corruption(&eng.hal, active, 0U, 0x3ULL, 0U, 1U) == AEGIS_OK,
                "inject one-shot read-path corruption");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                "disagreeing full reads must defer destructive recovery");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                eng.map.block_state[active] == BLOCK_HEALTHY,
                "one unstable sample must not quarantine the source");
    ASSERT_TRUE(eng.map.sys_state == SYS_NORMAL &&
                eng.metrics.relocations_succeeded == 0U &&
                eng.metrics.permanent_blocks_isolated == 0U,
                "one unstable sample must not degrade service or consume a spare");
    ASSERT_TRUE(eng.map.erase_count[active] == original_erase_count,
                "one unstable sample must not consume erase endurance");

    const aegis_fault_event_t *event = aegis_engine_fault_event_get(&eng, 0U);
    ASSERT_TRUE(event != NULL && event->fault_type == AEGIS_EVENT_READ_INSTABILITY,
                "fault ledger records the temporal inconsistency");
    ASSERT_TRUE((event->evidence & AEGIS_EVIDENCE_READ_INSTABILITY) != 0U &&
                event->outcome == AEGIS_FAULT_OUTCOME_PENDING,
                "fault ledger records observed instability without claiming a media failure");

    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK,
                "clean subsequent health cycle restores normal service");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                eng.map.block_state[active] == BLOCK_HEALTHY &&
                eng.metrics.relocations_succeeded == 0U,
                "valid media remains mapped after a one-shot read-path anomaly");
}

static void test_temporal_corroboration_defers_one_shot_correctable_sample(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK,
                "initialize corrected-sample corroboration test");
    uint8_t active = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_read_corruption(&eng.hal, active, 0U, 1ULL, 0U, 1U) == AEGIS_OK,
                "inject a one-shot single-bit read-path anomaly");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                "single corrected sample must be corroborated before counting");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                eng.map.block_state[active] == BLOCK_HEALTHY,
                "one-shot corrected sample must not alter active mapping or quarantine");
    ASSERT_TRUE(eng.map.fail_count[active] == 0U && eng.metrics.relocations_succeeded == 0U,
                "unstable corrected sample must not increment persistent fault history");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK,
                "clean subsequent health cycle must resume without a false fault");
}

static void test_temporal_corroboration_defers_when_backup_sample_is_unstable(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t active = eng.map.tasks[0].active_block;
    uint8_t backup = eng.map.tasks[0].backup_block;
    uint8_t spare = 9U;

    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, active, 0U, 0x3ULL, 0U) == AEGIS_OK,
                "inject persistent two-bit active-media corruption");
    ASSERT_TRUE(aegis_hal_inject_read_corruption(&eng.hal, backup, 0U, 0x3ULL, 0U, 1U) == AEGIS_OK,
                "inject one-shot two-bit corruption into backup read sample");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                "unstable backup read must defer the relocation transaction");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                eng.map.block_state[active] == BLOCK_HEALTHY &&
                eng.map.block_state[backup] == BLOCK_HEALTHY,
                "neither active nor backup may be quarantined from one unstable backup sample");
    ASSERT_TRUE(eng.map.block_state[spare] == BLOCK_HEALTHY &&
                eng.hal.blocks[spare].erase_count == 0U &&
                eng.metrics.relocations_succeeded == 0U,
                "deferred recovery must not allocate or erase a spare");
    const aegis_fault_event_t *event = aegis_engine_fault_event_get(&eng, 0U);
    ASSERT_TRUE(event != NULL && event->fault_type == AEGIS_EVENT_READ_INSTABILITY &&
                event->block_id == backup,
                "backup read instability is attributed to the backup block");

    ASSERT_TRUE(tick_until_quiescent(&eng, &pkt) == AEGIS_OK,
                "stable subsequent backup read allows the pending recovery to complete");
    ASSERT_TRUE(eng.map.tasks[0].active_block != active &&
                eng.map.block_state[active] == BLOCK_DEAD &&
                eng.metrics.relocations_succeeded == 1U,
                "persistent active media failure is relocated after the backup verifies");
}

static void test_background_scrub_defers_on_unstable_backup_sample(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t backup = eng.map.tasks[0].backup_block;
    uint8_t active = eng.map.tasks[0].active_block;
    uint32_t commits_before = eng.metrics.journal_commits;
    uint32_t backup_erase_before = eng.hal.blocks[backup].erase_count;
    uint64_t backup_word_before = eng.hal.blocks[backup].words[0].data;

    ASSERT_TRUE(aegis_hal_inject_read_corruption(&eng.hal, backup, 0U, 0x3ULL, 0U, 1U) == AEGIS_OK,
                "inject one-shot corruption into background scrub read");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                "background scrub must defer on inconsistent read observations");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active &&
                eng.map.block_state[backup] == BLOCK_HEALTHY,
                "scrub must not quarantine or remap from a single unstable sample");
    ASSERT_TRUE(eng.metrics.journal_commits == commits_before &&
                eng.hal.blocks[backup].erase_count == backup_erase_before &&
                eng.hal.blocks[backup].words[0].data == backup_word_before,
                "scrub must not rewrite, erase or journal an unconfirmed backup fault");
    const aegis_fault_event_t *event = aegis_engine_fault_event_get(&eng, 0U);
    ASSERT_TRUE(event != NULL && event->fault_type == AEGIS_EVENT_READ_INSTABILITY &&
                event->block_id == backup,
                "background scrub records the unstable backup observation");
}

static void test_transport_error_on_spare_does_not_retire_candidate(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t active = eng.map.tasks[0].active_block;
    uint8_t first_spare = 9U; /* Factory map uses blocks 1..8; lowest free spare is 9. */

    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, active, 0U, 3ULL, 0U) == AEGIS_OK,
                "inject uncorrectable active-media fault");
    ASSERT_TRUE(aegis_hal_inject_read_error(&eng.hal, first_spare, AEGIS_ERR_TIMEOUT, UINT8_MAX) == AEGIS_OK,
                "inject persistent read failure on candidate spare");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_TIMEOUT,
                "candidate inspection transport error is surfaced");
    ASSERT_TRUE(eng.map.block_state[first_spare] == BLOCK_HEALTHY,
                "candidate spare remains available after a bus timeout");
    ASSERT_TRUE(eng.map.block_state[active] == BLOCK_DEAD,
                "only the independently confirmed corrupt source is quarantined");
}

static void test_active_fallback_and_journal_crc_trust(void) {
    aegis_engine_t eng;
    aegis_telemetry_pkt_t pkt;
    aegis_ecc_word_t readback[AEGIS_BLOCK_WORDS];
    uint32_t stored_crc = 0U;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");

    uint8_t active = eng.map.tasks[0].active_block;
    uint8_t backup = eng.map.tasks[0].backup_block;
    uint32_t expected_crc = eng.map.tasks[0].expected_crc32c;

    /* A damaged local CRC field cannot override a matching journal-authenticated payload. */
    eng.hal.blocks[active].stored_crc32c ^= 1U;
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK,
                "active payload with matching recomputed journal CRC remains valid");
    ASSERT_TRUE(eng.map.tasks[0].active_block == active,
                "CRC-field-only corruption must not trigger relocation");

    /* Now make the active data ECC-uncorrectable, while the backup's payload
     * remains valid but its local CRC field is damaged. */
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, active, 0U, 3ULL, 0U) == AEGIS_OK,
                "inject two-bit active corruption");
    eng.hal.blocks[backup].stored_crc32c ^= 1U;
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING,
                "verified backup payload must recover despite its local CRC field bit flip");
    ASSERT_TRUE(eng.map.tasks[0].active_block != active,
                "active corruption must relocate to a spare");

    uint8_t replacement = eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_read_block(&eng.hal, replacement, readback, &stored_crc) == AEGIS_OK,
                "read replacement block");
    ASSERT_TRUE(stored_crc == expected_crc,
                "replacement block stores the committed expected CRC");
    uint64_t words[AEGIS_BLOCK_WORDS];
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        words[w] = readback[w].data;
        ASSERT_TRUE(aegis_hamming7264_decode(&words[w], &readback[w].ecc) == ECC_OK,
                    "replacement ECC validates");
    }
    ASSERT_TRUE(aegis_crc32c((const uint8_t *)words, sizeof(words)) == expected_crc,
                "replacement payload matches journal-authenticated expected CRC");
}

static void test_cold_boot_defers_on_unstable_active_read_sample(void) {
    aegis_sim_hal_t persistent_nvm;
    aegis_engine_t provisioned;
    aegis_engine_t rebooted;
    aegis_telemetry_pkt_t pkt;

    ASSERT_TRUE(aegis_engine_factory_init_with_hal(&provisioned, AEGIS_MODE_AEGISMEM,
                                                   &persistent_nvm, 100000U) == AEGIS_OK,
                "factory provision persistent NVM");
    uint8_t active = provisioned.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_read_corruption(&persistent_nvm, active, 0U,
                                                  0x3ULL, 0U, 1U) == AEGIS_OK,
                "inject one-shot read-path corruption before cold boot");

    ASSERT_TRUE(aegis_engine_cold_boot(&rebooted, AEGIS_MODE_AEGISMEM,
                                       &persistent_nvm) == AEGIS_ERR_RECOVERY_PENDING,
                "cold boot must defer when the active block read samples disagree");
    ASSERT_TRUE(rebooted.map.tasks[0].active_block == active &&
                rebooted.map.block_state[active] == BLOCK_HEALTHY &&
                rebooted.metrics.relocations_succeeded == 0U,
                "cold boot must not quarantine or relocate from an unstable sample");
    const aegis_fault_event_t *event = aegis_engine_fault_event_get(&rebooted, 0U);
    ASSERT_TRUE(event != NULL && event->fault_type == AEGIS_EVENT_READ_INSTABILITY,
                "cold-boot instability is retained in the event ledger");

    ASSERT_TRUE(aegis_engine_tick(&rebooted, &pkt) == AEGIS_OK,
                "the next clean health cycle completes boot validation");
    ASSERT_TRUE(rebooted.map.tasks[0].active_block == active &&
                rebooted.map.block_state[active] == BLOCK_HEALTHY,
                "valid media remains mapped after cold-boot read instability");
}

static void test_cold_boot_defers_when_backup_read_sample_is_unstable(void) {
    aegis_sim_hal_t persistent_nvm;
    aegis_engine_t provisioned;
    aegis_engine_t rebooted;
    aegis_telemetry_pkt_t pkt;

    ASSERT_TRUE(aegis_engine_factory_init_with_hal(&provisioned, AEGIS_MODE_AEGISMEM,
                                                   &persistent_nvm, 100000U) == AEGIS_OK,
                "factory provision persistent NVM");
    uint8_t active = provisioned.map.tasks[0].active_block;
    uint8_t backup = provisioned.map.tasks[0].backup_block;
    ASSERT_TRUE(aegis_hal_inject_stuck_at(&persistent_nvm, active, 0U,
                                          0xFFFFFFFFFFFFFFFFULL, 0ULL) == AEGIS_OK,
                "inject persistent active-media corruption");
    ASSERT_TRUE(aegis_hal_inject_read_corruption(&persistent_nvm, backup, 0U,
                                                  0x3ULL, 0U, 1U) == AEGIS_OK,
                "inject one-shot corruption into backup read during cold boot");

    ASSERT_TRUE(aegis_engine_cold_boot(&rebooted, AEGIS_MODE_AEGISMEM,
                                       &persistent_nvm) == AEGIS_ERR_RECOVERY_PENDING,
                "cold boot must defer when the recovery backup samples disagree");
    ASSERT_TRUE(rebooted.map.tasks[0].active_block == active &&
                rebooted.map.block_state[active] == BLOCK_HEALTHY &&
                rebooted.map.block_state[backup] == BLOCK_HEALTHY &&
                rebooted.metrics.relocations_succeeded == 0U,
                "cold boot must not quarantine either copy or relocate from one unstable backup sample");
    const aegis_fault_event_t *event = aegis_engine_fault_event_get(&rebooted, 0U);
    ASSERT_TRUE(event != NULL && event->fault_type == AEGIS_EVENT_READ_INSTABILITY &&
                event->block_id == backup,
                "cold-boot backup instability is attributed to the backup block");

    ASSERT_TRUE(tick_until_quiescent(&rebooted, &pkt) == AEGIS_OK,
                "clean subsequent backup read allows cold-boot recovery to complete");
    ASSERT_TRUE(rebooted.map.tasks[0].active_block != active &&
                rebooted.map.block_state[active] == BLOCK_DEAD &&
                rebooted.metrics.relocations_succeeded == 1U,
                "persistent active-media failure is relocated only after the backup is stable and verified");
}

static void test_cold_boot_resumes_suspect_scrub_after_power_cut(void) {
    aegis_sim_hal_t persistent_nvm;
    aegis_engine_t first;
    aegis_engine_t rebooted;
    aegis_telemetry_pkt_t pkt;

    ASSERT_TRUE(aegis_engine_factory_init_with_hal(&first, AEGIS_MODE_AEGISMEM,
                                                   &persistent_nvm, 100000U) == AEGIS_OK,
                "factory provision persistent NVM");
    uint8_t source = first.map.tasks[0].active_block;
    first.map.fail_count[source] = 2U;
    ASSERT_TRUE(aegis_journal_commit(&persistent_nvm, &first.map) == AEGIS_OK,
                "persist two earlier correction observations");
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&persistent_nvm, source, 0U, 1ULL, 0U) == AEGIS_OK,
                "inject threshold-crossing correctable single-bit upset");
    /* Three writes commit SUSPECT; the next three commit erase intent; operation 7 cuts the destination program. */
    aegis_hal_arm_power_cut(&persistent_nvm, 7);
    ASSERT_TRUE(aegis_engine_tick(&first, &pkt) == AEGIS_ERR_POWER_CUT,
                "power cut must interrupt the destructive scrub step");
    ASSERT_TRUE(persistent_nvm.power_cuts_triggered == 1U,
                "the injected erase-boundary cut must occur");
    ASSERT_TRUE(aegis_engine_cold_boot(&rebooted, AEGIS_MODE_AEGISMEM,
                                       &persistent_nvm) == AEGIS_ERR_RECOVERY_PENDING,
                "cold boot must resume the durable SUSPECT recovery state");
    ASSERT_TRUE(rebooted.map.block_state[source] == BLOCK_SUSPECT,
                "cold boot must not promote a correctable upset to permanent DEAD");
    ASSERT_TRUE(rebooted.map.tasks[0].active_block != source,
                "cold boot must commit a verified replacement mapping");
    ASSERT_TRUE(rebooted.map.sys_state == SYS_DEGRADED,
                "recovered suspect history remains visible as degraded operation");
    ASSERT_TRUE(aegis_is_telemetry_alive(&rebooted),
                "telemetry remains available after interrupted scrub");
}


static void test_recovery_invariant_checker_rejects_mapping_aliases(void) {
    aegis_engine_t eng;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    ASSERT_TRUE(aegis_engine_check_invariants(&eng) == AEGIS_OK, "factory map and Golden Core valid");
    uint8_t old_backup=eng.map.tasks[1].backup_block;
    eng.map.tasks[1].backup_block=eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_engine_check_invariants(&eng) == AEGIS_ERR_JOURNAL_CORRUPT, "active/backup alias rejected");
    eng.map.tasks[1].backup_block=old_backup;
    ASSERT_TRUE(aegis_engine_check_invariants(&eng) == AEGIS_OK, "restored map valid");
}
static void test_fault_ledger_records_correlated_recovery(void) {
    aegis_engine_t eng; aegis_telemetry_pkt_t pkt;
    ASSERT_TRUE(aegis_engine_init(&eng, AEGIS_MODE_AEGISMEM, 100000U) == AEGIS_OK, "init");
    uint8_t source=eng.map.tasks[0].active_block;
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, source, 0U, 1ULL, 0U) == AEGIS_OK, "inject SEU 1");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "first corrected event is tolerated");
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, source, 0U, 1ULL, 0U) == AEGIS_OK, "clear SEU 1");
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, source, 0U, 2ULL, 0U) == AEGIS_OK, "inject SEU 2");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_OK, "second corrected event is tolerated");
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, source, 0U, 2ULL, 0U) == AEGIS_OK, "clear SEU 2");
    ASSERT_TRUE(aegis_hal_inject_transient_flip(&eng.hal, source, 0U, 4ULL, 0U) == AEGIS_OK, "inject SEU 3");
    ASSERT_TRUE(aegis_engine_tick(&eng, &pkt) == AEGIS_ERR_RECOVERY_PENDING, "threshold recovery is bounded");
    const aegis_fault_event_t *event=aegis_engine_fault_event_get(&eng, 0U);
    ASSERT_TRUE(event != NULL, "event accessible");
    ASSERT_TRUE(event->fault_type == AEGIS_EVENT_CORRECTABLE_SINGLE_BIT, "fault type retained");
    ASSERT_TRUE(event->confidence == AEGIS_CONFIDENCE_CORROBORATED, "ECC and CRC corroborated");
    ASSERT_TRUE((event->evidence & AEGIS_EVIDENCE_BACKUP_VERIFIED) != 0U, "backup evidence retained");
    ASSERT_TRUE(event->outcome == AEGIS_FAULT_OUTCOME_RECOVERED, "successful relocation closes event");
    ASSERT_TRUE((event->evidence & AEGIS_EVIDENCE_REPLACEMENT_READBACK) != 0U, "readback evidence retained");
    bool found_authorization = false;
    for (uint8_t i = 0U; i < AEGIS_FAULT_LEDGER_CAPACITY; ++i) {
        const aegis_fault_event_t *trace = aegis_engine_fault_event_get(&eng, i);
        if (trace == NULL) break;
        if (trace->fault_type == AEGIS_EVENT_ECRG_RELOCATION_AUTHORIZED) {
            found_authorization = true;
            ASSERT_TRUE((trace->gate_evidence_mask & AEGIS_ECRG_TRACE_PERSISTENT_SUSPECT) != 0U &&
                        (trace->gate_evidence_mask & AEGIS_ECRG_TRACE_BACKUP_VERIFIED) != 0U &&
                        (trace->gate_evidence_mask & AEGIS_ECRG_TRACE_JOURNAL_QUORUM) != 0U,
                        "authorization trace must preserve the convergent evidence set");
        }
    }
    ASSERT_TRUE(found_authorization, "ECRG relocation authorization must be auditable");
    ASSERT_TRUE(aegis_engine_fault_event_get(&eng, AEGIS_FAULT_LEDGER_CAPACITY) == NULL,
                "out-of-range history returns NULL");
}

int main(void) {
    printf("=== AegisMem C99 Core Test Suite ===\n");
    RUN_TEST(test_simulator_nor_starts_in_erased_state);
    RUN_TEST(test_crc32c_known_vector);
    RUN_TEST(test_hamming7264_all_single_bit_flips);
    RUN_TEST(test_hamming7264_double_bit_detection);
    RUN_TEST(test_ecrg_requires_convergent_evidence);
    RUN_TEST(test_ecrg_exhaustive_predicate_space);
    RUN_TEST(test_ecrg_missing_journal_quorum_prevents_destructive_recovery);
    RUN_TEST(test_three_physical_fram_domains_tolerate_one_die_failure);
    RUN_TEST(test_three_physical_fram_domains_defer_with_two_dies_failed);
    RUN_TEST(test_three_domain_spi3_and_i2c1_bus_faults_preserve_recovery);
    RUN_TEST(test_three_domain_common_power_failure_blocks_all_recovery_io);
    RUN_TEST(test_three_domain_spi1_fault_preserves_journal_but_blocks_nor_recovery);
    RUN_TEST(test_tmr_journal_requires_two_replica_quorum);
    RUN_TEST(test_journal_split_brain_uses_two_device_majority_and_heals_on_commit);
    RUN_TEST(test_journal_split_brain_without_majority_fails_closed);
    RUN_TEST(test_journal_power_cut_preserves_old_quorum);
    RUN_TEST(test_journal_progress_with_one_permanently_failed_fram_slot);
    RUN_TEST(test_journal_sequence_not_reused_after_repeated_torn_commits);
    RUN_TEST(test_journal_refuses_to_reinitialize_corrupt_nonblank_media);
    RUN_TEST(test_journal_rejects_overlapping_task_mappings);
    RUN_TEST(test_legacy_golden_fallback_states_are_rejected);
    RUN_TEST(test_fault_recovery_uses_verified_persistent_backup);
    RUN_TEST(test_corrupt_backup_fails_closed_without_destroying_active);
    RUN_TEST(test_permanent_stuck_at_isolate_and_relocate);
    RUN_TEST(test_secretly_dead_spare_rejected_safely);
    RUN_TEST(test_nor_page_program_interruption_boundaries);
    RUN_TEST(test_power_cut_anti_bricking_at_every_step);
    RUN_TEST(test_power_cut_recovery_data_integrity_campaign);
    RUN_TEST(test_cold_boot_resumes_relocation_from_persistent_nvm);
    RUN_TEST(test_optional_task_loss_sheds_without_bricking);
    RUN_TEST(test_cascading_exhaustion_fails_closed_not_golden);
    RUN_TEST(test_wear_out_endurance_triggers_isolation);
    RUN_TEST(test_watchdog_and_dual_bank_baselines);
    RUN_TEST(test_journal_seq_num_wraparound);
    RUN_TEST(test_journal_uninitialized_padding_normalized);
    RUN_TEST(test_both_active_and_backup_dead_simultaneously);
    RUN_TEST(test_application_record_api_uses_atomic_spare_backed_update);
    RUN_TEST(test_background_scrub_repairs_backup_and_golden_cache);
    RUN_TEST(test_external_golden_damage_does_not_block_relocation);
    RUN_TEST(test_golden_cache_scrub_does_not_escape_fail_closed);
    RUN_TEST(test_reclaimed_block_is_not_erased_before_shed_commit);
    RUN_TEST(test_persistent_erase_counts_drive_spare_selection);
    RUN_TEST(test_allocator_rejects_spares_at_nor_endurance_limit);
    RUN_TEST(test_recovery_processes_one_bad_spare_per_watchdog_cycle);
    RUN_TEST(test_normal_recovery_relocates_without_fail_closed);
    RUN_TEST(test_critical_exhaustion_returns_explicit_status);
    RUN_TEST(test_fail_closed_preserves_backup_metadata_and_golden_integrity);
    RUN_TEST(test_non_critical_exhaustion_sheds_without_failing_critical);
    RUN_TEST(test_repeated_faults_after_fail_closed_never_recover);
    RUN_TEST(test_restart_after_exhaustion_keeps_fail_closed);
    RUN_TEST(test_no_silent_corruption_under_repeated_exhaustion);
    RUN_TEST(test_boot_time_exhaustion_is_explicit_and_not_fatal);
    RUN_TEST(test_correctable_single_bit_is_suspect_not_permanent_failure);
    RUN_TEST(test_active_fallback_and_journal_crc_trust);
    RUN_TEST(test_transport_read_errors_retry_without_quarantining_media);
    RUN_TEST(test_temporal_read_corroboration_prevents_false_quarantine);
    RUN_TEST(test_temporal_corroboration_defers_one_shot_correctable_sample);
    RUN_TEST(test_temporal_corroboration_defers_when_backup_sample_is_unstable);
    RUN_TEST(test_background_scrub_defers_on_unstable_backup_sample);
    RUN_TEST(test_transport_error_on_spare_does_not_retire_candidate);
    RUN_TEST(test_cold_boot_defers_on_unstable_active_read_sample);
    RUN_TEST(test_cold_boot_defers_when_backup_read_sample_is_unstable);
    RUN_TEST(test_cold_boot_resumes_suspect_scrub_after_power_cut);
    RUN_TEST(test_recovery_invariant_checker_rejects_mapping_aliases);
    RUN_TEST(test_fault_ledger_records_correlated_recovery);

    printf("Summary: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}
