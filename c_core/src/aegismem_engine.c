#include "aegismem_engine.h"
#include "aegismem_ecc.h"
#include "aegismem_journal.h"
#include <string.h>


#if defined(AEGIS_TARGET_NO_SIM)
static aegis_fault_event_t g_target_fault_ledger[AEGIS_FAULT_LEDGER_CAPACITY];
static uint32_t g_target_fault_ledger_sequence;
static uint8_t g_target_fault_ledger_head;
static uint8_t g_target_fault_ledger_count;
#define LEDGER_EVENTS(eng) g_target_fault_ledger
#define LEDGER_SEQUENCE(eng) g_target_fault_ledger_sequence
#define LEDGER_HEAD(eng) g_target_fault_ledger_head
#define LEDGER_COUNT(eng) g_target_fault_ledger_count
#else
#define LEDGER_EVENTS(eng) ((eng)->fault_ledger)
#define LEDGER_SEQUENCE(eng) ((eng)->fault_ledger_sequence)
#define LEDGER_HEAD(eng) ((eng)->fault_ledger_head)
#define LEDGER_COUNT(eng) ((eng)->fault_ledger_count)
#endif

aegis_ecrg_decision_t aegis_ecrg_evaluate(const aegis_ecrg_evidence_t *evidence) {
    if (evidence == NULL) return AEGIS_ECRG_REJECT;
    /* Transport faults make all downstream observations suspect: retry, never mutate. */
    if (!evidence->transport_healthy || !evidence->journal_quorum || !evidence->stable_fault) {
        return AEGIS_ECRG_DEFER;
    }
    /* Backup refresh is a separate, less destructive action. Never source it
     * from the suspect backup itself: require a stable, ECC/CRC-verified active
     * payload and a healthy metadata quorum before touching the backup block. */
    if (evidence->backup_repair_requested) {
        if (evidence->backup_integrity_fault && evidence->active_payload_verified) {
            return AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR;
        }
        return AEGIS_ECRG_REJECT;
    }
    /* At least one independent fault classifier must support active-block retirement. */
    if (!evidence->secded_uncorrectable && !evidence->task_crc_mismatch &&
        !evidence->persistent_suspect && !evidence->persisted_quarantine &&
        !(evidence->backup_integrity_fault && evidence->active_payload_verified)) {
        return AEGIS_ECRG_REJECT;
    }
    /* Never remap/quarantine without a separately verified recovery source. */
    if (!evidence->backup_verified && !evidence->active_payload_verified) {
        return AEGIS_ECRG_REJECT;
    }
    return AEGIS_ECRG_AUTHORIZE_RELOCATION;
}

static uint64_t storage_time_us(const aegis_engine_t *eng);
static aegis_err_t verify_golden_block_storage(aegis_engine_t *eng);
static aegis_err_t confirm_stable_integrity_failure(aegis_engine_t *eng,
                                                     uint8_t block_id,
                                                     const aegis_ecc_word_t *first,
                                                     uint32_t first_crc,
                                                     aegis_err_t integrity_error);

static void ledger_reset(aegis_engine_t *eng) {
#if defined(AEGIS_TARGET_NO_SIM)
    (void)eng;
    memset(g_target_fault_ledger, 0, sizeof(g_target_fault_ledger));
    g_target_fault_ledger_sequence = 0U;
    g_target_fault_ledger_head = 0U;
    g_target_fault_ledger_count = 0U;
#else
    memset(eng->fault_ledger, 0, sizeof(eng->fault_ledger));
    eng->fault_ledger_sequence = 0U;
    eng->fault_ledger_head = 0U;
    eng->fault_ledger_count = 0U;
#endif
}

static void ledger_append(aegis_engine_t *eng, uint8_t task_id, uint8_t block_id,
                          uint8_t fault_type, uint8_t evidence, uint8_t confidence) {
    aegis_fault_event_t *event = &LEDGER_EVENTS(eng)[LEDGER_HEAD(eng)];
    memset(event, 0, sizeof(*event));
    if (LEDGER_SEQUENCE(eng) < UINT32_MAX) LEDGER_SEQUENCE(eng)++;
    event->sequence = LEDGER_SEQUENCE(eng);
    event->timestamp_ms = (uint32_t)(storage_time_us(eng) / 1000ULL);
    event->fault_type = fault_type;
    event->task_id = task_id;
    event->block_id = block_id;
    event->evidence = evidence;
    event->confidence = confidence;
    event->outcome = AEGIS_FAULT_OUTCOME_PENDING;
    LEDGER_HEAD(eng) = (uint8_t)((LEDGER_HEAD(eng) + 1U) % AEGIS_FAULT_LEDGER_CAPACITY);
    if (LEDGER_COUNT(eng) < AEGIS_FAULT_LEDGER_CAPACITY) LEDGER_COUNT(eng)++;
}

static void ledger_append_ecrg(aegis_engine_t *eng, uint8_t task_id, uint8_t block_id,
                               aegis_ecrg_decision_t decision,
                               const aegis_ecrg_evidence_t *evidence) {
    uint8_t event_type;
    uint16_t mask = 0U;
    if (evidence == NULL) return;
    switch (decision) {
        case AEGIS_ECRG_DEFER: event_type = AEGIS_EVENT_ECRG_DEFERRED; break;
        case AEGIS_ECRG_REJECT: event_type = AEGIS_EVENT_ECRG_REJECTED; break;
        case AEGIS_ECRG_AUTHORIZE_RELOCATION:
            event_type = AEGIS_EVENT_ECRG_RELOCATION_AUTHORIZED; break;
        case AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR:
            event_type = AEGIS_EVENT_ECRG_BACKUP_REPAIR_AUTHORIZED; break;
        default: event_type = AEGIS_EVENT_ECRG_REJECTED; break;
    }
    if (evidence->stable_fault) mask |= AEGIS_ECRG_TRACE_STABLE;
    if (evidence->secded_uncorrectable) mask |= AEGIS_ECRG_TRACE_SECDED_UNCORRECTABLE;
    if (evidence->task_crc_mismatch) mask |= AEGIS_ECRG_TRACE_TASK_CRC_MISMATCH;
    if (evidence->persistent_suspect) mask |= AEGIS_ECRG_TRACE_PERSISTENT_SUSPECT;
    if (evidence->persisted_quarantine) mask |= AEGIS_ECRG_TRACE_PERSISTED_QUARANTINE;
    if (evidence->backup_verified) mask |= AEGIS_ECRG_TRACE_BACKUP_VERIFIED;
    if (evidence->active_payload_verified) mask |= AEGIS_ECRG_TRACE_ACTIVE_VERIFIED;
    if (evidence->backup_integrity_fault) mask |= AEGIS_ECRG_TRACE_BACKUP_FAULT;
    if (evidence->transport_healthy) mask |= AEGIS_ECRG_TRACE_TRANSPORT_HEALTHY;
    if (evidence->journal_quorum) mask |= AEGIS_ECRG_TRACE_JOURNAL_QUORUM;
    ledger_append(eng, task_id, block_id, event_type, AEGIS_EVIDENCE_ECRG_GATE,
                  (evidence->stable_fault ? AEGIS_CONFIDENCE_CORROBORATED : AEGIS_CONFIDENCE_OBSERVED));
    uint8_t index = (uint8_t)((LEDGER_HEAD(eng) + AEGIS_FAULT_LEDGER_CAPACITY - 1U) %
                              AEGIS_FAULT_LEDGER_CAPACITY);
    LEDGER_EVENTS(eng)[index].gate_evidence_mask = mask;
}

static void ledger_set_latest_outcome(aegis_engine_t *eng, uint8_t outcome, uint8_t evidence) {
#if defined(AEGIS_TARGET_NO_SIM)
    (void)eng;
#endif
    if (LEDGER_COUNT(eng) == 0U) return;
    uint8_t index = (uint8_t)((LEDGER_HEAD(eng) + AEGIS_FAULT_LEDGER_CAPACITY - 1U) % AEGIS_FAULT_LEDGER_CAPACITY);
    LEDGER_EVENTS(eng)[index].outcome = outcome;
    LEDGER_EVENTS(eng)[index].evidence = (uint8_t)(LEDGER_EVENTS(eng)[index].evidence | evidence);
}

static void ledger_record_read_instability(aegis_engine_t *eng, uint8_t task_id,
                                           uint8_t block_id) {
    ledger_append(eng, task_id, block_id, AEGIS_EVENT_READ_INSTABILITY,
                  AEGIS_EVIDENCE_READ_INSTABILITY, AEGIS_CONFIDENCE_OBSERVED);
    ledger_set_latest_outcome(eng, AEGIS_FAULT_OUTCOME_PENDING,
                              AEGIS_EVIDENCE_READ_INSTABILITY);
}

const aegis_fault_event_t *aegis_engine_fault_event_get(const aegis_engine_t *eng, uint8_t newest_index) {
    if (eng == NULL || newest_index >= LEDGER_COUNT(eng) || newest_index >= AEGIS_FAULT_LEDGER_CAPACITY) return NULL;
    uint8_t index = (uint8_t)((LEDGER_HEAD(eng) + AEGIS_FAULT_LEDGER_CAPACITY - 1U - newest_index) % AEGIS_FAULT_LEDGER_CAPACITY);
    return &LEDGER_EVENTS(eng)[index];
}

/* Validate metadata ownership and re-read the immutable Golden Core before destructive NOR operations. */
aegis_err_t aegis_engine_check_invariants(const aegis_engine_t *eng) {
    if (eng == NULL || eng->storage.ops == NULL || eng->storage.ops->read_block == NULL) return AEGIS_ERR_INVALID_ARG;
    const aegis_fault_map_t *map = &eng->map;
    if (map->magic != AEGIS_FAULT_MAP_MAGIC || map->phase != 1U || map->sys_state > SYS_FAIL_CLOSED || map->sys_state == SYS_RESERVED_LEGACY_5 ||
        map->block_state[AEGIS_GOLDEN_BLOCK_ID] != BLOCK_GOLDEN) return AEGIS_ERR_JOURNAL_CORRUPT;
    for (uint8_t b=0U; b<AEGIS_NUM_BLOCKS; ++b) {
        if (map->block_state[b] > BLOCK_GOLDEN || (b != AEGIS_GOLDEN_BLOCK_ID && map->block_state[b] == BLOCK_GOLDEN))
            return AEGIS_ERR_JOURNAL_CORRUPT;
    }
    for (uint8_t t=0U; t<AEGIS_MAX_TASKS; ++t) {
        const aegis_reloc_entry_t *task=&map->tasks[t];
        if (task->task_id != t || task->priority < TASK_PRIO_CRITICAL || task->priority > TASK_PRIO_OPTIONAL ||
            task->mode > TASK_FAILED_CLOSED || task->mode == TASK_RESERVED_LEGACY_3 ||
            task->active_block >= AEGIS_NUM_BLOCKS || task->active_block == AEGIS_GOLDEN_BLOCK_ID)
            return AEGIS_ERR_JOURNAL_CORRUPT;
        if (task->mode == TASK_SHED) {
            if (task->backup_block != AEGIS_INVALID_BLOCK) return AEGIS_ERR_JOURNAL_CORRUPT;
            continue; /* active location retained for diagnosis; backup is returned to spare pool */
        }
        if (task->backup_block >= AEGIS_NUM_BLOCKS || task->backup_block == AEGIS_GOLDEN_BLOCK_ID ||
            task->active_block == task->backup_block || map->block_state[task->backup_block] != BLOCK_HEALTHY)
            return AEGIS_ERR_JOURNAL_CORRUPT;
        for (uint8_t p=(uint8_t)(t+1U); p<AEGIS_MAX_TASKS; ++p) {
            const aegis_reloc_entry_t *peer=&map->tasks[p];
            if (peer->mode != TASK_SHED && task->backup_block == peer->backup_block)
                return AEGIS_ERR_JOURNAL_CORRUPT;
            if (peer->mode != TASK_SHED && task->active_block == peer->active_block)
                return AEGIS_ERR_JOURNAL_CORRUPT;
        }
        for (uint8_t owner=0U; owner<AEGIS_MAX_TASKS; ++owner) {
            if (map->tasks[owner].mode != TASK_SHED &&
                task->active_block == map->tasks[owner].backup_block)
                return AEGIS_ERR_JOURNAL_CORRUPT;
        }
    }
    /* The immutable reference is generated from MCU-resident code. External NOR
     * block 0 is only a repairable cache and must never gate destructive recovery. */
    if (eng->golden_ref_crc != aegis_engine_default_golden_crc()) {
        return AEGIS_ERR_CRC_MISMATCH;
    }
    return AEGIS_OK;
}

static uint64_t storage_time_us(const aegis_engine_t *eng) {
    if (eng->storage.ops != NULL && eng->storage.ops->get_time_us != NULL) {
        return eng->storage.ops->get_time_us(eng->storage.ctx);
    }
    return 0ULL;
}

static void storage_add_time_us(aegis_engine_t *eng, uint64_t delta_us) {
    if (eng->storage.ops != NULL && eng->storage.ops->add_time_us != NULL) {
        eng->storage.ops->add_time_us(eng->storage.ctx, delta_us);
    }
}

static void storage_progress_checkpoint(aegis_engine_t *eng) {
    if (eng->storage.ops != NULL && eng->storage.ops->progress_checkpoint != NULL) {
        eng->storage.ops->progress_checkpoint(eng->storage.ctx);
    }
}

/* Retry only transport-layer failures. Media-integrity errors are never retried
 * into a false healthy result, and exhausted bus errors are never quarantined
 * as physical NOR defects. */
static aegis_err_t storage_read_block_retry(aegis_engine_t *eng, uint8_t block_id,
                                             aegis_ecc_word_t *out_words, uint32_t *out_crc) {
    aegis_err_t err = AEGIS_ERR_TIMEOUT;
    for (uint8_t attempt = 0U; attempt < 3U; ++attempt) {
        err = eng->storage.ops->read_block(eng->storage.ctx, block_id, out_words, out_crc);
        if (err != AEGIS_ERR_TIMEOUT && err != AEGIS_ERR_BUS_ERROR) return err;
    }
    return err;
}

static uint32_t storage_erase_count(const aegis_engine_t *eng, uint8_t block_id) {
    return (eng != NULL && block_id < AEGIS_NUM_BLOCKS)
        ? eng->map.erase_count[block_id] : UINT32_MAX;
}

static uint32_t storage_persistent_erase_count(const aegis_engine_t *eng,
                                                uint8_t block_id) {
    if (eng == NULL || block_id >= AEGIS_NUM_BLOCKS) return UINT32_MAX;
    if (eng->storage.ops != NULL && eng->storage.ops->get_erase_count != NULL) {
        return eng->storage.ops->get_erase_count(eng->storage.ctx, block_id);
    }
    return eng->map.erase_count[block_id];
}

static bool valid_engine_mode(aegis_engine_mode_t mode) {
    return mode == AEGIS_MODE_WATCHDOG || mode == AEGIS_MODE_DUAL_BANK ||
           mode == AEGIS_MODE_AEGISMEM;
}

static uint32_t compute_words_crc32c(const uint64_t *words, size_t count) {
    uint8_t buf[AEGIS_BLOCK_WORDS * 8U];
    if (count > AEGIS_BLOCK_WORDS) {
        count = AEGIS_BLOCK_WORDS;
    }
    for (size_t i = 0U; i < count; ++i) {
        uint64_t v = words[i];
        for (size_t b = 0U; b < 8U; ++b) {
            buf[i * 8U + b] = (uint8_t)((v >> (b * 8U)) & 0xFFU);
        }
    }
    return aegis_crc32c(buf, count * 8U);
}

static void saturate_inc_u8(uint8_t *v) {
    if (*v < 255U) {
        (*v)++;
    }
}

static void encode_block_words(const uint64_t *plain, aegis_ecc_word_t *out_ecc) {
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        out_ecc[w].data = plain[w];
        out_ecc[w].ecc  = aegis_hamming7264_encode(plain[w]);
    }
}

static void generate_deterministic_image(uint32_t seed, uint64_t *out_words) {
    uint64_t x = (uint64_t)seed * 0x9E3779B97F4A7C15ULL + 0xA5A55A5AF0F00F0FULL;
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        x ^= x >> 12U;
        x ^= x << 25U;
        x ^= x >> 27U;
        out_words[w] = x * 0x2545F4914F6CDD1DULL;
    }
}

uint32_t aegis_engine_default_golden_crc(void) {
    uint64_t image[AEGIS_BLOCK_WORDS];
    generate_deterministic_image(0x1000U, image);
    return compute_words_crc32c(image, AEGIS_BLOCK_WORDS);
}

static bool is_block_assigned_to_running_task(const aegis_fault_map_t *map, uint8_t block_id) {
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        const aegis_reloc_entry_t *task = &map->tasks[t];
        /* A shed task no longer needs its backup; the durable shed map releases it. */
        if (task->mode != TASK_SHED && task->backup_block == block_id) {
            return true;
        }
        if ((task->mode == TASK_NORMAL || task->mode == TASK_RELOCATED) &&
            task->active_block == block_id) {
            return true;
        }
    }
    return false;
}

static aegis_err_t write_and_verify_block(aegis_engine_t *eng, uint8_t block_id,
                                          const uint64_t *plain, uint32_t expected_crc,
                                          bool durable_erase_intent) {
    aegis_ecc_word_t encoded[AEGIS_BLOCK_WORDS];
    aegis_ecc_word_t readback[AEGIS_BLOCK_WORDS];
    uint32_t rb_crc = 0U;

    if (eng->storage.ops == NULL || eng->storage.ops->erase_block == NULL ||
        eng->storage.ops->write_block == NULL || eng->storage.ops->read_block == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }

    encode_block_words(plain, encoded);

    if (durable_erase_intent) {
        aegis_err_t invariant_err = aegis_engine_check_invariants(eng);
        if (invariant_err != AEGIS_OK) return invariant_err;
    }

    /*
     * NOR is erased when every payload/ECC/CRC bit reads as 1. Inspect the
     * destination before scheduling an erase: a factory-erased spare can be
     * programmed directly, avoiding both erase latency and an unnecessary P/E
     * cycle. A read error is never treated as an erased block.
     */
    aegis_err_t err = storage_read_block_retry(eng, block_id, readback, &rb_crc);
    if (err != AEGIS_OK) {
        return err;
    }
    bool needs_erase = (rb_crc != UINT32_MAX);
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS && !needs_erase; ++w) {
        if (readback[w].data != UINT64_MAX || readback[w].ecc != UINT8_MAX) {
            needs_erase = true;
        }
    }

    if (needs_erase) {
        /*
         * Count an erase intent before touching NOR. Runtime relocation persists
         * this increment first, so a reset after/during erase cannot lose wear
         * history. A cut after quorum commit but before erase can over-count by
         * one; conservative over-counting is safer than under-counting wear.
         */
        uint32_t known_erase_count = storage_persistent_erase_count(eng, block_id);
        if (known_erase_count > eng->map.erase_count[block_id]) {
            eng->map.erase_count[block_id] = known_erase_count;
        }
        if (eng->map.erase_count[block_id] < UINT32_MAX) {
            eng->map.erase_count[block_id]++;
        }
        if (durable_erase_intent) {
            aegis_err_t journal_err = aegis_journal_commit_storage(&eng->storage, &eng->map);
            if (journal_err == AEGIS_ERR_POWER_CUT) {
                eng->metrics.power_cuts_survived++;
            }
            if (journal_err != AEGIS_OK) {
                return journal_err; /* Never erase unless the intent has a durable quorum. */
            }
            eng->metrics.journal_commits++;

            /* Verify the durable erase-intent through the normal 2-of-3 quorum
             * decoder. Never mutate NOR unless this exact map is recoverable. */
            aegis_fault_map_t committed_map;
            aegis_err_t quorum_err = aegis_journal_load_storage(&eng->storage, &committed_map, NULL);
            if (quorum_err != AEGIS_OK ||
                committed_map.seq_num != eng->map.seq_num ||
                aegis_journal_compute_crc(&committed_map) != aegis_journal_compute_crc(&eng->map)) {
                return AEGIS_ERR_JOURNAL_CORRUPT;
            }
        }

        err = eng->storage.ops->erase_block(eng->storage.ctx, block_id);
        if (err != AEGIS_OK) {
            return err;
        }
    }

    /* If needs_erase is false, the destination is already in the NOR erased state. */
    err = eng->storage.ops->write_block(eng->storage.ctx, block_id, encoded, expected_crc);
    if (err != AEGIS_OK) {
        return err;
    }

    err = storage_read_block_retry(eng, block_id, readback, &rb_crc);
    if (err != AEGIS_OK) {
        return err;
    }
    if (rb_crc != expected_crc) {
        return AEGIS_ERR_WRITE_VERIFY_FAIL;
    }
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        if (readback[w].data != encoded[w].data || readback[w].ecc != encoded[w].ecc) {
            return AEGIS_ERR_WRITE_VERIFY_FAIL;
        }
    }
    storage_progress_checkpoint(eng);
    return AEGIS_OK;
}

static aegis_err_t read_verified_task_backup(aegis_engine_t *eng, uint8_t task_idx,
                                             uint64_t *out_words) {
    aegis_ecc_word_t encoded[AEGIS_BLOCK_WORDS];
    uint32_t stored_crc = 0U;
    const aegis_reloc_entry_t *task = &eng->map.tasks[task_idx];

    if (task->backup_block >= AEGIS_NUM_BLOCKS ||
        task->backup_block == task->active_block ||
        eng->map.block_state[task->backup_block] == BLOCK_DEAD) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }

    aegis_err_t err = storage_read_block_retry(eng, task->backup_block,
                                                encoded, &stored_crc);
    if (err != AEGIS_OK) return err;

    bool corrected_single = false;
    aegis_err_t integrity_error = AEGIS_OK;
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        uint64_t data = encoded[w].data;
        uint8_t ecc = encoded[w].ecc;
        aegis_ecc_status_t status = aegis_hamming7264_decode(&data, &ecc);
        if (status == ECC_UNCORRECTABLE_DOUBLE) {
            eng->metrics.secded_double_detections++;
            integrity_error = AEGIS_ERR_ECC_DOUBLE_BIT;
            break;
        }
        if (status == ECC_CORRECTED_SINGLE) corrected_single = true;
        out_words[w] = data;
    }

    if (integrity_error == AEGIS_OK &&
        compute_words_crc32c(out_words, AEGIS_BLOCK_WORDS) != task->expected_crc32c) {
        integrity_error = AEGIS_ERR_CRC_MISMATCH;
    }
    if (integrity_error != AEGIS_OK) {
        return confirm_stable_integrity_failure(eng, task->backup_block, encoded,
                                                stored_crc, integrity_error);
    }

    storage_progress_checkpoint(eng);
    if (corrected_single && eng->metrics.secded_single_corrections < UINT32_MAX) {
        eng->metrics.secded_single_corrections++;
    }
    return AEGIS_OK;
}

static int find_best_free_spare(const aegis_engine_t *eng) {
    int best_block = -1;
    uint32_t lowest_erase = 0xFFFFFFFFU;

    for (uint8_t b = 1U; b < AEGIS_NUM_BLOCKS; ++b) {
        if (eng->map.block_state[b] == BLOCK_HEALTHY &&
            !is_block_assigned_to_running_task(&eng->map, b)) {
            uint32_t ec = storage_erase_count(eng, b);
            /* Never allocate a spare at or beyond the selected NOR's minimum P/E limit. */
            if (ec >= AEGIS_NOR_MIN_ENDURANCE_CYCLES) {
                continue;
            }
            if (ec < lowest_erase) {
                lowest_erase = ec;
                best_block = (int)b;
            }
        }
    }
    return best_block;
}

static int shed_lowest_priority_task(aegis_engine_t *eng, uint8_t requesting_prio) {
    int victim_task = -1;
    uint8_t worst_prio = requesting_prio;

    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        if (eng->map.tasks[t].mode == TASK_NORMAL || eng->map.tasks[t].mode == TASK_RELOCATED) {
            if (eng->map.tasks[t].priority > worst_prio) {
                worst_prio = eng->map.tasks[t].priority;
                victim_task = (int)t;
            }
        }
    }
    if (victim_task < 0) {
        return -1;
    }
    uint8_t freed_block = eng->map.tasks[victim_task].active_block;
    eng->map.tasks[victim_task].backup_block = AEGIS_INVALID_BLOCK;
    eng->map.tasks[victim_task].mode = TASK_SHED;
    eng->metrics.tasks_shed++;
    if (eng->map.sys_state == SYS_NORMAL) {
        eng->map.sys_state = SYS_DEGRADED;
    }
    return (int)freed_block;
}

static aegis_err_t engine_provision_on_storage(aegis_engine_t *eng) {
    uint64_t image[AEGIS_BLOCK_WORDS];
    uint32_t crc;

    /* Initialize the map before provisioning; count only physical erases that are actually needed. */
    memset(&eng->map, 0, sizeof(eng->map));
    eng->map.magic = AEGIS_FAULT_MAP_MAGIC;
    eng->map.seq_num = 0U;
    eng->map.phase = 1U;
    eng->map.sys_state = SYS_NORMAL;
    for (uint8_t b = 0U; b < AEGIS_NUM_BLOCKS; ++b) {
        eng->map.block_state[b] = (b == AEGIS_GOLDEN_BLOCK_ID) ? BLOCK_GOLDEN : BLOCK_HEALTHY;
        eng->map.erase_count[b] = storage_persistent_erase_count(eng, b);
        if (eng->map.erase_count[b] == UINT32_MAX) return AEGIS_ERR_JOURNAL_CORRUPT;
    }

    /* Initialize Golden Core in Block 0 */
    generate_deterministic_image(0x1000U, image);
    crc = compute_words_crc32c(image, AEGIS_BLOCK_WORDS);
    eng->golden_ref_crc = crc;
#ifndef AEGIS_TARGET_NO_SIM
    memcpy(eng->golden_ref_image, image, sizeof(image));
#endif
    aegis_err_t gerr = write_and_verify_block(eng, AEGIS_GOLDEN_BLOCK_ID, image, crc, false);
    if (gerr != AEGIS_OK) {
        return gerr;
    }

    const uint8_t prios[AEGIS_MAX_TASKS] = {
        TASK_PRIO_CRITICAL,  /* Task 0: TELEMETRY_CORE */
        TASK_PRIO_CRITICAL,  /* Task 1: THERMAL_CTRL */
        TASK_PRIO_IMPORTANT, /* Task 2: SENSOR_FUSION */
        TASK_PRIO_OPTIONAL   /* Task 3: DIAGNOSTICS */
    };

    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        generate_deterministic_image(0x2000U + (uint32_t)t * 17U, image);
        crc = compute_words_crc32c(image, AEGIS_BLOCK_WORDS);
#ifndef AEGIS_TARGET_NO_SIM
        memcpy(eng->task_ref_images[t], image, sizeof(image));
        eng->task_ref_crc[t] = crc;
#endif
        uint8_t act_blk = (uint8_t)(1U + t);
        uint8_t bak_blk = (uint8_t)(5U + t);

        eng->map.tasks[t].task_id = t;
        eng->map.tasks[t].priority = prios[t];
        eng->map.tasks[t].active_block = act_blk;
        eng->map.tasks[t].backup_block = bak_blk;
        eng->map.tasks[t].mode = TASK_NORMAL;
        eng->map.tasks[t].expected_crc32c = crc;
        eng->map.tasks[t].version = 1U;

        aegis_err_t aerr = write_and_verify_block(eng, act_blk, image, crc, false);
        if (aerr != AEGIS_OK) {
            return aerr;
        }
        aegis_err_t berr = write_and_verify_block(eng, bak_blk, image, crc, false);
        if (berr != AEGIS_OK) {
            return berr;
        }
    }

    if (eng->storage.ops != NULL && eng->storage.ops->reset_runtime != NULL) {
        eng->storage.ops->reset_runtime(eng->storage.ctx);
    }

    aegis_err_t err = aegis_journal_commit_storage(&eng->storage, &eng->map);
    if (err == AEGIS_OK) {
        eng->metrics.journal_commits++;
    }
    return err;
}

aegis_err_t aegis_engine_factory_init_storage(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                              const aegis_storage_t *storage) {
    if (eng == NULL || storage == NULL || storage->ops == NULL || !valid_engine_mode(mode)) {
        return AEGIS_ERR_INVALID_ARG;
    }
    memset(eng, 0, sizeof(*eng));
    ledger_reset(eng);
    eng->mode = mode;
    eng->storage = *storage;
    return engine_provision_on_storage(eng);
}

#ifndef AEGIS_TARGET_NO_SIM
static aegis_err_t engine_factory_init_internal(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                                aegis_sim_hal_t *persistent_hal, uint32_t block_endurance) {
    if (eng == NULL || !valid_engine_mode(mode)) {
        return AEGIS_ERR_INVALID_ARG;
    }
    memset(eng, 0, sizeof(*eng));
    ledger_reset(eng);
    eng->mode = mode;
    eng->hal_ref = (persistent_hal != NULL) ? persistent_hal : &eng->hal;
    aegis_hal_init(eng->hal_ref, block_endurance);
    aegis_sim_hal_bind_storage(eng->hal_ref, &eng->storage);
    return engine_provision_on_storage(eng);
}

aegis_err_t aegis_engine_init(aegis_engine_t *eng, aegis_engine_mode_t mode, uint32_t block_endurance) {
    return engine_factory_init_internal(eng, mode, NULL, block_endurance);
}

aegis_err_t aegis_engine_factory_init_with_hal(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                               aegis_sim_hal_t *persistent_hal, uint32_t block_endurance) {
    if (persistent_hal == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    return engine_factory_init_internal(eng, mode, persistent_hal, block_endurance);
}
#endif

aegis_err_t aegis_engine_boot_recover(aegis_engine_t *eng) {
    if (eng == NULL || eng->storage.ops == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    uint32_t healed = 0U;
    aegis_err_t err = aegis_journal_load_storage(&eng->storage, &eng->map, &healed);
    if (err != AEGIS_OK) {
        eng->metrics.brick_events++;
        eng->map.sys_state = SYS_CRASHED;
        return err;
    }
    eng->metrics.journal_auto_heals += healed;
    return AEGIS_OK;
}

/* A single failed sample is not enough to condemn a NOR region. Confirm that
 * two subsequent full reads reproduce the exact same raw codeword and block CRC.
 * A changing sample is treated as a transient read-path anomaly: no quarantine,
 * spare allocation, erase or mapping mutation is permitted on that observation. */
static aegis_err_t confirm_stable_integrity_failure(aegis_engine_t *eng,
                                                     uint8_t block_id,
                                                     const aegis_ecc_word_t *first,
                                                     uint32_t first_crc,
                                                     aegis_err_t integrity_error) {
    aegis_ecc_word_t confirm[AEGIS_BLOCK_WORDS];
    for (uint8_t sample = 0U; sample < 2U; ++sample) {
        uint32_t confirm_crc = 0U;
        aegis_err_t err = storage_read_block_retry(eng, block_id, confirm, &confirm_crc);
        if (err != AEGIS_OK) return err;
        if (confirm_crc != first_crc) return AEGIS_ERR_RECOVERY_PENDING;
        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
            if (confirm[w].data != first[w].data || confirm[w].ecc != first[w].ecc) {
                return AEGIS_ERR_RECOVERY_PENDING;
            }
        }
    }
    return integrity_error;
}

static aegis_err_t inspect_task_block(aegis_engine_t *eng, uint8_t task_idx, uint8_t block_id,
                                      bool use_secded, bool *had_single_bit_fix, uint64_t *out_plain) {
    aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
    uint64_t plain[AEGIS_BLOCK_WORDS];
    uint32_t stored_crc = 0U;
    *had_single_bit_fix = false;

    aegis_err_t err = storage_read_block_retry(eng, block_id, words, &stored_crc);
    if (err != AEGIS_OK) return err;

    aegis_err_t integrity_error = AEGIS_OK;
    if (use_secded) {
        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
            storage_add_time_us(eng, 2U);
            uint64_t data = words[w].data;
            uint8_t ecc = words[w].ecc;
            aegis_ecc_status_t st = aegis_hamming7264_decode(&data, &ecc);
            if (st == ECC_CORRECTED_SINGLE) {
                eng->metrics.secded_single_corrections++;
                *had_single_bit_fix = true;
            } else if (st == ECC_UNCORRECTABLE_DOUBLE) {
                eng->metrics.secded_double_detections++;
                integrity_error = AEGIS_ERR_ECC_DOUBLE_BIT;
                break;
            }
            plain[w] = data;
        }
    } else {
        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) plain[w] = words[w].data;
    }

    if (integrity_error == AEGIS_OK) {
        storage_add_time_us(eng, 25U);
        uint32_t calc_crc = compute_words_crc32c(plain, AEGIS_BLOCK_WORDS);
        if (calc_crc != eng->map.tasks[task_idx].expected_crc32c) {
            eng->metrics.crc_mismatches++;
            integrity_error = AEGIS_ERR_CRC_MISMATCH;
        }
    }
    if (integrity_error != AEGIS_OK) {
        return confirm_stable_integrity_failure(eng, block_id, words, stored_crc,
                                                integrity_error);
    }

    if (*had_single_bit_fix) {
        /* A corrected ECC event is still a fault observation. Confirm the raw
         * codeword/CRC is stable before counting it toward persistent suspicion. */
        err = confirm_stable_integrity_failure(eng, block_id, words, stored_crc, AEGIS_OK);
        if (err != AEGIS_OK) return err;
    }
    storage_progress_checkpoint(eng);
    if (out_plain != NULL) memcpy(out_plain, plain, sizeof(plain));
    return AEGIS_OK;
}

static void fail_closed_task(aegis_engine_t *eng, uint8_t task_idx);

static aegis_err_t handle_unrecoverable_task(aegis_engine_t *eng, uint8_t task_idx,
                                              aegis_err_t cause) {
    aegis_reloc_entry_t *task = &eng->map.tasks[task_idx];
    aegis_reloc_entry_t prev_task = *task;
    uint8_t prev_sys_state = eng->map.sys_state;
    if (task->priority > TASK_PRIO_CRITICAL) {
        uint32_t prev_shed = eng->metrics.tasks_shed;
        task->backup_block = AEGIS_INVALID_BLOCK;
        task->mode = TASK_SHED;
        eng->metrics.tasks_shed++;
        if (eng->map.sys_state == SYS_NORMAL) {
            eng->map.sys_state = SYS_DEGRADED;
        }
        aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
        if (jerr == AEGIS_ERR_POWER_CUT) {
            eng->metrics.power_cuts_survived++;
        }
        if (jerr != AEGIS_OK) {
            *task = prev_task;
            eng->map.sys_state = prev_sys_state;
            eng->metrics.tasks_shed = prev_shed;
            return jerr;
        }
        eng->metrics.journal_commits++;
        return AEGIS_OK;
    }

    /* No verified source remains, but diagnostics and the service processor can
     * still run. Persist a sticky fail-closed state instead of hard-crashing. */
    fail_closed_task(eng, task_idx);
    aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
    if (jerr == AEGIS_ERR_POWER_CUT) eng->metrics.power_cuts_survived++;
    if (jerr != AEGIS_OK) {
        *task = prev_task;
        eng->map.sys_state = prev_sys_state;
        return jerr;
    }
    eng->metrics.journal_commits++;
    (void)cause; /* retained for caller diagnostics; no fabricated recovery data */
    return AEGIS_ERR_NO_SPARE;
}

/* Fail-closed transition for critical application data with no verified spare left.
 * The task stops serving data. Its persistent metadata (backup mapping, expected CRC, version)
 * and its last known location are preserved for diagnosis. It is never remapped to Golden Core.
 * The state is sticky: only fresh provisioning or cold re-initialisation may clear it. */
static void fail_closed_task(aegis_engine_t *eng, uint8_t task_idx) {
    eng->map.tasks[task_idx].mode = TASK_FAILED_CLOSED;
    if (eng->map.sys_state != SYS_CRASHED) {
        eng->map.sys_state = SYS_FAIL_CLOSED;
    }
}

static aegis_err_t relocate_task_aegismem(aegis_engine_t *eng, uint8_t task_idx,
                                           const uint64_t *verified_recovery_image) {
    aegis_reloc_entry_t *task = &eng->map.tasks[task_idx];
    uint64_t recovery_image[AEGIS_BLOCK_WORDS];
    if (verified_recovery_image != NULL) {
        memcpy(recovery_image, verified_recovery_image, sizeof(recovery_image));
    } else {
        aegis_err_t backup_err = read_verified_task_backup(eng, task_idx, recovery_image);
        if (backup_err == AEGIS_ERR_TIMEOUT || backup_err == AEGIS_ERR_BUS_ERROR) return backup_err;
        if (backup_err != AEGIS_OK) return handle_unrecoverable_task(eng, task_idx, backup_err);
    }
    uint32_t recovery_crc = task->expected_crc32c;

    while (true) {
        int spare = find_best_free_spare(eng);
        if (spare < 0) {
            if (task->priority == TASK_PRIO_CRITICAL) {
                aegis_fault_map_t pre_shed_map = eng->map;
                uint32_t pre_shed_metric = eng->metrics.tasks_shed;
                int reclaimed = shed_lowest_priority_task(eng, task->priority);
                if (reclaimed >= 0) {
                    /*
                     * A reclaimed active block is not a free spare until the shed decision
                     * is durable. Without this commit, a reset during erase/program could
                     * restore the old journal mapping and expose a partially erased block
                     * as an active task's data. Commit the service-degradation decision
                     * before the first destructive operation on the reclaimed block.
                     */
                    aegis_err_t shed_commit = aegis_journal_commit_storage(&eng->storage, &eng->map);
                    if (shed_commit == AEGIS_ERR_POWER_CUT) {
                        eng->metrics.power_cuts_survived++;
                    }
                    if (shed_commit != AEGIS_OK) {
                        eng->map = pre_shed_map;
                        eng->metrics.tasks_shed = pre_shed_metric;
                        return shed_commit;
                    }
                    eng->metrics.journal_commits++;
                    if (storage_erase_count(eng, (uint8_t)reclaimed) < AEGIS_NOR_MIN_ENDURANCE_CYCLES) {
                        spare = reclaimed;
                    } else {
                        /* The task is durably shed, but its block is beyond the selected
                         * NOR's minimum endurance limit. Quarantine it; never bypass the
                         * wear threshold through the emergency-reclaim path. */
                        eng->map.block_state[(uint8_t)reclaimed] = BLOCK_DEAD;
                        saturate_inc_u8(&eng->map.fail_count[(uint8_t)reclaimed]);
                    }
                }
            }
        }

        if (spare < 0) {
            if (task->priority > TASK_PRIO_CRITICAL) {
                aegis_reloc_entry_t previous_task = *task;
                uint8_t previous_sys_state = eng->map.sys_state;
                uint32_t previous_tasks_shed = eng->metrics.tasks_shed;
                task->backup_block = AEGIS_INVALID_BLOCK;
                task->mode = TASK_SHED;
                eng->metrics.tasks_shed++;
                if (eng->map.sys_state == SYS_NORMAL) {
                    eng->map.sys_state = SYS_DEGRADED;
                }
                aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
                if (jerr == AEGIS_ERR_POWER_CUT) {
                    eng->metrics.power_cuts_survived++;
                }
                if (jerr != AEGIS_OK) {
                    *task = previous_task;
                    eng->map.sys_state = previous_sys_state;
                    eng->metrics.tasks_shed = previous_tasks_shed;
                    return jerr;
                }
                eng->metrics.journal_commits++;
                return AEGIS_OK;
            }
            /* No verified spare remains for critical application data: fail closed explicitly.
             * Golden Core is never used as application data. The failure is persisted, so a
             * restart cannot silently undo it. */
            aegis_reloc_entry_t previous_task = *task;
            uint8_t previous_sys_state = eng->map.sys_state;
            fail_closed_task(eng, task_idx);
            aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
            if (jerr == AEGIS_ERR_POWER_CUT) {
                eng->metrics.power_cuts_survived++;
            }
            if (jerr != AEGIS_OK) {
                *task = previous_task;
                eng->map.sys_state = previous_sys_state;
                return jerr;
            }
            eng->metrics.journal_commits++;
            return AEGIS_ERR_NO_SPARE;
        }

        uint8_t cand = (uint8_t)spare;
        aegis_err_t werr = write_and_verify_block(eng, cand, recovery_image, recovery_crc, true);
        if (werr == AEGIS_ERR_POWER_CUT) {
            eng->metrics.power_cuts_survived++;
            return AEGIS_ERR_POWER_CUT;
        }
        if (werr == AEGIS_ERR_TIMEOUT || werr == AEGIS_ERR_BUS_ERROR) return werr;
        if (werr != AEGIS_OK) {
            eng->map.block_state[cand] = BLOCK_DEAD;
            saturate_inc_u8(&eng->map.fail_count[cand]);
            eng->metrics.permanent_blocks_isolated++;
            eng->metrics.relocations_failed_bad_spare++;
            aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
            if (jerr == AEGIS_ERR_POWER_CUT) {
                eng->metrics.power_cuts_survived++;
            }
            if (jerr != AEGIS_OK) {
                return jerr;
            }
            eng->metrics.journal_commits++;
            if (eng->map.sys_state != SYS_FAIL_CLOSED &&
                eng->map.sys_state != SYS_CRASHED) {
                eng->map.sys_state = SYS_RELOCATING;
            }
            /* One failed candidate per health cycle: main can service WDI after
             * this durable quarantine instead of risking a multi-erase timeout. */
            return AEGIS_ERR_RECOVERY_PENDING;
        }

        uint8_t retired_block = task->active_block;
        aegis_reloc_entry_t prev_task = *task;
        task->active_block = cand;
        task->mode = TASK_RELOCATED;
        task->version++;
        aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
        if (jerr == AEGIS_ERR_POWER_CUT) {
            eng->metrics.power_cuts_survived++;
        }
        if (jerr != AEGIS_OK) {
            *task = prev_task;
            return jerr;
        }
        eng->metrics.journal_commits++;
        eng->metrics.relocations_succeeded++;
        if (eng->map.block_state[retired_block] == BLOCK_SUSPECT &&
            eng->metrics.transient_repairs < UINT32_MAX) {
            eng->metrics.transient_repairs++;
        }
        return AEGIS_OK;
    }
}

static aegis_err_t verify_golden_block_storage(aegis_engine_t *eng) {
    aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
    uint64_t plain[AEGIS_BLOCK_WORDS];
    uint64_t reference[AEGIS_BLOCK_WORDS];
    uint32_t stored_crc = 0U;
    bool repair_needed = false;

    if (eng == NULL || eng->storage.ops == NULL || eng->storage.ops->read_block == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    generate_deterministic_image(0x1000U, reference);
    if (compute_words_crc32c(reference, AEGIS_BLOCK_WORDS) != eng->golden_ref_crc ||
        eng->golden_ref_crc != aegis_engine_default_golden_crc()) {
        return AEGIS_ERR_CRC_MISMATCH;
    }

    /* The MCU-resident reference is authoritative. An external block-0 bus fault
     * or media fault can disable this cache, but cannot brick task recovery. */
    aegis_err_t err = storage_read_block_retry(eng, AEGIS_GOLDEN_BLOCK_ID, words, &stored_crc);
    if (err == AEGIS_ERR_TIMEOUT || err == AEGIS_ERR_BUS_ERROR) return AEGIS_OK;
    if (err != AEGIS_OK) {
        repair_needed = true;
    } else {
        for (uint8_t i = 0U; i < AEGIS_BLOCK_WORDS; ++i) {
            storage_add_time_us(eng, 2U);
            aegis_ecc_status_t status = aegis_hamming7264_decode(&words[i].data, &words[i].ecc);
            if (status == ECC_UNCORRECTABLE_DOUBLE) {
                eng->metrics.secded_double_detections++;
                repair_needed = true;
                break;
            }
            if (status == ECC_CORRECTED_SINGLE) {
                eng->metrics.secded_single_corrections++;
                repair_needed = true;
            }
            plain[i] = words[i].data;
        }
        if (!repair_needed) {
            storage_add_time_us(eng, 25U);
            if (stored_crc != eng->golden_ref_crc ||
                compute_words_crc32c(plain, AEGIS_BLOCK_WORDS) != eng->golden_ref_crc) {
                eng->metrics.crc_mismatches++;
                repair_needed = true;
            }
        }
    }

    if (!repair_needed) return AEGIS_OK;
    if (eng->storage.ops->restore_golden_block != NULL) {
        err = eng->storage.ops->restore_golden_block(eng->storage.ctx, reference,
                                                      eng->golden_ref_crc);
        if (err == AEGIS_OK) {
            stored_crc = 0U;
            err = storage_read_block_retry(eng, AEGIS_GOLDEN_BLOCK_ID, words, &stored_crc);
            if (err == AEGIS_OK && stored_crc == eng->golden_ref_crc) {
                bool valid = true;
                for (uint8_t i = 0U; i < AEGIS_BLOCK_WORDS; ++i) {
                    if (aegis_hamming7264_decode(&words[i].data, &words[i].ecc) == ECC_UNCORRECTABLE_DOUBLE) {
                        valid = false;
                        break;
                    }
                    plain[i] = words[i].data;
                }
                if (valid && compute_words_crc32c(plain, AEGIS_BLOCK_WORDS) == eng->golden_ref_crc) {
                    return AEGIS_OK;
                }
            }
        }
    }
    /* Repair is best-effort: block 0 is not a source of truth or a spare. */
    return AEGIS_OK;
}

/* Scrub one backup per service cycle; the active copy remains authoritative.
 * The final cursor slot checks external Golden block 0 as a repairable cache. */
static aegis_err_t scrub_one_background_copy(aegis_engine_t *eng) {
    uint8_t cursor = eng->background_scrub_cursor;
    eng->background_scrub_cursor = (uint8_t)((cursor + 1U) % (AEGIS_MAX_TASKS + 1U));
    if (cursor == AEGIS_MAX_TASKS) return verify_golden_block_storage(eng);

    aegis_reloc_entry_t *task = &eng->map.tasks[cursor];
    if (task->mode != TASK_NORMAL && task->mode != TASK_RELOCATED) return AEGIS_OK;

    uint64_t backup_words[AEGIS_BLOCK_WORDS];
    bool backup_corrected = false;
    aegis_err_t backup_err = inspect_task_block(eng, cursor, task->backup_block,
                                                 true, &backup_corrected, backup_words);
    if (backup_err == AEGIS_ERR_TIMEOUT || backup_err == AEGIS_ERR_BUS_ERROR) return backup_err;
    if (backup_err == AEGIS_ERR_RECOVERY_PENDING) {
        ledger_record_read_instability(eng, cursor, task->backup_block);
        return AEGIS_ERR_RECOVERY_PENDING;
    }
    if (backup_err == AEGIS_OK && !backup_corrected) return AEGIS_OK;

    /* Always refresh from the active block, never from the damaged backup. */
    uint64_t active_words[AEGIS_BLOCK_WORDS];
    bool active_corrected = false;
    aegis_err_t active_err = inspect_task_block(eng, cursor, task->active_block,
                                                 true, &active_corrected, active_words);
    if (active_err == AEGIS_ERR_TIMEOUT || active_err == AEGIS_ERR_BUS_ERROR) return active_err;
    if (active_err == AEGIS_ERR_RECOVERY_PENDING) {
        ledger_record_read_instability(eng, cursor, task->active_block);
        return AEGIS_ERR_RECOVERY_PENDING;
    }
    if (active_err != AEGIS_OK) return AEGIS_ERR_RECOVERY_PENDING;

    aegis_err_t journal_preflight = aegis_journal_validate_quorum_storage(&eng->storage);
    aegis_ecrg_evidence_t evidence = {0};
    evidence.stable_fault = true; /* both inspect operations completed stable reads */
    evidence.backup_verified = false;
    evidence.active_payload_verified = true;
    evidence.backup_integrity_fault = true;
    evidence.backup_repair_requested = true;
    evidence.transport_healthy = (journal_preflight != AEGIS_ERR_TIMEOUT &&
                                  journal_preflight != AEGIS_ERR_BUS_ERROR);
    evidence.journal_quorum = (journal_preflight == AEGIS_OK);
    aegis_ecrg_decision_t decision = aegis_ecrg_evaluate(&evidence);
    ledger_append_ecrg(eng, cursor, task->backup_block, decision, &evidence);
    if (decision == AEGIS_ECRG_DEFER) return AEGIS_ERR_RECOVERY_PENDING;
    if (decision != AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR) return AEGIS_ERR_JOURNAL_CORRUPT;

    return write_and_verify_block(eng, task->backup_block, active_words,
                                  task->expected_crc32c, true);
}

aegis_err_t aegis_engine_cold_boot_storage(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                           const aegis_storage_t *storage, uint32_t golden_ref_crc) {
    if (eng == NULL || storage == NULL || storage->ops == NULL || !valid_engine_mode(mode)) {
        return AEGIS_ERR_INVALID_ARG;
    }

    memset(eng, 0, sizeof(*eng));
    ledger_reset(eng);
    eng->mode = mode;
    eng->storage = *storage;
    eng->golden_ref_crc = golden_ref_crc;
    if (golden_ref_crc != aegis_engine_default_golden_crc()) {
        return AEGIS_ERR_CRC_MISMATCH;
    }

    if (eng->storage.ops->reset_runtime != NULL) {
        eng->storage.ops->reset_runtime(eng->storage.ctx);
    }

    aegis_err_t err = aegis_engine_boot_recover(eng);
    if (err != AEGIS_OK || mode != AEGIS_MODE_AEGISMEM) {
        return err;
    }

    /* Verify the reserved golden data block before accepting normal operation. */
    err = verify_golden_block_storage(eng);
    if (err != AEGIS_OK) {
        eng->map.sys_state = SYS_CRASHED;
        eng->metrics.brick_events++;
        return err;
    }

    /* Boot validates the recovery copy before quarantining the active block.
     * A correctable active image can also be used as a fallback when the backup
     * is damaged, provided its decoded payload matches the journal CRC. */
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        aegis_reloc_entry_t *task = &eng->map.tasks[t];
        if (task->mode == TASK_SHED || task->mode == TASK_CRASHED || task->mode == TASK_FAILED_CLOSED) continue;
        if (task->active_block == AEGIS_GOLDEN_BLOCK_ID ||
            task->active_block >= AEGIS_NUM_BLOCKS ||
            task->backup_block >= AEGIS_NUM_BLOCKS ||
            task->active_block == task->backup_block) {
            eng->map.sys_state = SYS_FAIL_CLOSED;
            return AEGIS_ERR_JOURNAL_CORRUPT;
        }

        uint8_t failed_block = task->active_block;
        uint8_t prior_state = eng->map.block_state[failed_block];
        bool already_quarantined = (prior_state == BLOCK_DEAD || prior_state == BLOCK_SUSPECT);
        bool active_corrected = false;
        uint64_t active_words[AEGIS_BLOCK_WORDS];
        aegis_err_t active_err = inspect_task_block(eng, t, failed_block, true,
                                                     &active_corrected, active_words);
        if (active_err == AEGIS_ERR_TIMEOUT || active_err == AEGIS_ERR_BUS_ERROR) return active_err;
        if (active_err == AEGIS_ERR_RECOVERY_PENDING) {
            ledger_record_read_instability(eng, t, failed_block);
            return AEGIS_ERR_RECOVERY_PENDING;
        }
        bool active_verified = (active_err == AEGIS_OK);
        bool transient_corrected = active_verified && active_corrected;

        if (!already_quarantined && active_verified && !transient_corrected) continue;

        if (!already_quarantined && transient_corrected) {
            saturate_inc_u8(&eng->map.fail_count[failed_block]);
            if (eng->map.fail_count[failed_block] < 3U) {
                uint64_t backup_words[AEGIS_BLOCK_WORDS];
                aegis_err_t backup_err = read_verified_task_backup(eng, t, backup_words);
                if (backup_err == AEGIS_ERR_TIMEOUT || backup_err == AEGIS_ERR_BUS_ERROR) return backup_err;
                if (backup_err == AEGIS_ERR_RECOVERY_PENDING) {
                    ledger_record_read_instability(eng, t, task->backup_block);
                    return AEGIS_ERR_RECOVERY_PENDING;
                }
                if (backup_err != AEGIS_OK) {
                    /* ECRG authorizes backup refresh only from the independently
                     * verified active payload, after stable TRC and journal quorum. */
                    aegis_err_t preflight = aegis_journal_validate_quorum_storage(&eng->storage);
                    aegis_ecrg_evidence_t repair_evidence = {0};
                    repair_evidence.stable_fault = true;
                    repair_evidence.active_payload_verified = true;
                    repair_evidence.backup_integrity_fault = true;
                    repair_evidence.backup_repair_requested = true;
                    repair_evidence.transport_healthy = (preflight != AEGIS_ERR_TIMEOUT &&
                                                         preflight != AEGIS_ERR_BUS_ERROR);
                    repair_evidence.journal_quorum = (preflight == AEGIS_OK);
                    aegis_ecrg_decision_t repair_decision = aegis_ecrg_evaluate(&repair_evidence);
                    ledger_append_ecrg(eng, t, task->backup_block, repair_decision, &repair_evidence);
                    if (repair_decision == AEGIS_ECRG_DEFER) return AEGIS_ERR_RECOVERY_PENDING;
                    if (repair_decision != AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR) {
                        return handle_unrecoverable_task(eng, t, backup_err);
                    }
                    backup_err = write_and_verify_block(eng, task->backup_block, active_words,
                                                         task->expected_crc32c, true);
                    if (backup_err == AEGIS_ERR_TIMEOUT || backup_err == AEGIS_ERR_BUS_ERROR) return backup_err;
                    if (backup_err != AEGIS_OK) {
                        /* A damaged backup that cannot be rebuilt requires relocation
                         * from the verified active payload, even before threshold 3. */
                        already_quarantined = false;
                    } else {
                        aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
                        if (jerr != AEGIS_OK) return jerr;
                        eng->metrics.journal_commits++;
                        continue;
                    }
                } else {
                    aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
                    if (jerr != AEGIS_OK) return jerr;
                    eng->metrics.journal_commits++;
                    continue;
                }
            }
        }

        /* Validate backup before changing the active block's persistent state. */
        uint64_t verified_backup[AEGIS_BLOCK_WORDS];
        aegis_err_t backup_err = read_verified_task_backup(eng, t, verified_backup);
        if (backup_err == AEGIS_ERR_TIMEOUT || backup_err == AEGIS_ERR_BUS_ERROR) return backup_err;
        if (backup_err == AEGIS_ERR_RECOVERY_PENDING) {
            ledger_record_read_instability(eng, t, task->backup_block);
            return AEGIS_ERR_RECOVERY_PENDING;
        }
        if (backup_err != AEGIS_OK) {
            if (active_verified) {
                memcpy(verified_backup, active_words, sizeof(verified_backup));
            } else {
                eng->last_fault_type = FAULT_STORAGE_INTEGRITY;
                ledger_append(eng, t, failed_block, (uint8_t)AEGIS_EVENT_BACKUP_INVALID, 0U,
                              AEGIS_CONFIDENCE_OBSERVED);
                return handle_unrecoverable_task(eng, t, backup_err);
            }
        }

        aegis_err_t journal_preflight = aegis_journal_validate_quorum_storage(&eng->storage);
        aegis_ecrg_evidence_t boot_evidence = {0};
        boot_evidence.stable_fault = (already_quarantined || transient_corrected ||
                                      active_err == AEGIS_ERR_ECC_DOUBLE_BIT ||
                                      active_err == AEGIS_ERR_CRC_MISMATCH);
        boot_evidence.secded_uncorrectable = (active_err == AEGIS_ERR_ECC_DOUBLE_BIT);
        boot_evidence.task_crc_mismatch = (active_err == AEGIS_ERR_CRC_MISMATCH);
        boot_evidence.persistent_suspect = (transient_corrected &&
                                             eng->map.fail_count[failed_block] >= 3U);
        boot_evidence.persisted_quarantine = already_quarantined;
        boot_evidence.backup_verified = (backup_err == AEGIS_OK);
        boot_evidence.active_payload_verified = active_verified;
        boot_evidence.backup_integrity_fault = (backup_err != AEGIS_OK);
        boot_evidence.transport_healthy = (journal_preflight != AEGIS_ERR_TIMEOUT &&
                                           journal_preflight != AEGIS_ERR_BUS_ERROR);
        boot_evidence.journal_quorum = (journal_preflight == AEGIS_OK);
        aegis_ecrg_decision_t boot_decision = aegis_ecrg_evaluate(&boot_evidence);
        ledger_append_ecrg(eng, t, failed_block, boot_decision, &boot_evidence);
        if (boot_decision == AEGIS_ECRG_DEFER) return AEGIS_ERR_RECOVERY_PENDING;
        if (boot_decision != AEGIS_ECRG_AUTHORIZE_RELOCATION) {
            return handle_unrecoverable_task(eng, t, backup_err != AEGIS_OK ? backup_err : active_err);
        }

        bool state_changed = false;
        if (!already_quarantined) {
            if (transient_corrected) {
                eng->map.block_state[failed_block] = BLOCK_SUSPECT;
                if (eng->map.fail_count[failed_block] < 3U) eng->map.fail_count[failed_block] = 3U;
            } else {
                eng->map.block_state[failed_block] = BLOCK_DEAD;
                saturate_inc_u8(&eng->map.fail_count[failed_block]);
                eng->metrics.permanent_blocks_isolated++;
            }
            state_changed = true;
        }
        if (eng->map.sys_state != SYS_RELOCATING) {
            eng->map.sys_state = SYS_RELOCATING;
            state_changed = true;
        }
        if (state_changed) {
            err = aegis_journal_commit_storage(&eng->storage, &eng->map);
            if (err == AEGIS_ERR_POWER_CUT) eng->metrics.power_cuts_survived++;
            if (err != AEGIS_OK) return err;
            eng->metrics.journal_commits++;
        }

        err = relocate_task_aegismem(eng, t, verified_backup);
        if (err == AEGIS_ERR_RECOVERY_PENDING || err == AEGIS_ERR_NO_SPARE) return err;
        if (err != AEGIS_OK) return err;
        eng->map.sys_state = SYS_DEGRADED;
        err = aegis_journal_commit_storage(&eng->storage, &eng->map);
        if (err != AEGIS_OK) return err;
        eng->metrics.journal_commits++;
        return AEGIS_ERR_RECOVERY_PENDING;
    }
    return AEGIS_OK;
}

#ifndef AEGIS_TARGET_NO_SIM
aegis_err_t aegis_engine_cold_boot(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                   aegis_sim_hal_t *persistent_hal) {
    uint64_t gimg[AEGIS_BLOCK_WORDS];
    aegis_storage_t st;
    if (eng == NULL || persistent_hal == NULL || persistent_hal == &eng->hal ||
        !valid_engine_mode(mode)) {
        return AEGIS_ERR_INVALID_ARG;
    }
    generate_deterministic_image(0x1000U, gimg);
    aegis_sim_hal_bind_storage(persistent_hal, &st);
    aegis_err_t err = aegis_engine_cold_boot_storage(eng, mode, &st, compute_words_crc32c(gimg, AEGIS_BLOCK_WORDS));
    eng->hal_ref = persistent_hal;
    memcpy(eng->golden_ref_image, gimg, sizeof(gimg));
    return err;
}
#endif

aegis_err_t aegis_engine_tick(aegis_engine_t *eng, aegis_telemetry_pkt_t *out_pkt) {
    if (eng == NULL || eng->storage.ops == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    eng->metrics.total_ticks++;

    bool critical_crashed = false;
    aegis_err_t tick_err = AEGIS_OK;

    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        aegis_reloc_entry_t *task = &eng->map.tasks[t];
        if (task->mode == TASK_SHED || task->mode == TASK_FAILED_CLOSED) {
            continue;
        }

        uint64_t t_start = storage_time_us(eng);
        bool had_secded_fix = false;
        uint64_t corrected_active[AEGIS_BLOCK_WORDS];
        bool use_secded = (eng->mode == AEGIS_MODE_AEGISMEM);
        uint8_t active_state = eng->map.block_state[task->active_block];
        bool already_quarantined = (active_state == BLOCK_DEAD || active_state == BLOCK_SUSPECT);

        aegis_err_t ierr = already_quarantined
                               ? AEGIS_ERR_STUCK_AT_FAULT
                               : inspect_task_block(eng, t, task->active_block, use_secded, &had_secded_fix, corrected_active);
        if (ierr == AEGIS_ERR_TIMEOUT || ierr == AEGIS_ERR_BUS_ERROR) return ierr;
        if (ierr == AEGIS_ERR_RECOVERY_PENDING) {
            /* Read samples disagreed: preserve the mapping and retry next health cycle. */
            ledger_record_read_instability(eng, t, task->active_block);
            tick_err = AEGIS_ERR_RECOVERY_PENDING;
            continue;
        }
        bool transient_corrected = (ierr == AEGIS_OK && had_secded_fix);

        if (ierr == AEGIS_OK && !had_secded_fix) {
            continue;
        }

        uint64_t t_detected = storage_time_us(eng);
        if (!already_quarantined) {
            uint64_t detect_us = t_detected - t_start;
            eng->metrics.last_detect_time_us = detect_us;
            eng->metrics.total_detect_time_us += detect_us;
            eng->metrics.detect_events++;
            eng->last_fault_block = task->active_block;
        }

        if (eng->mode == AEGIS_MODE_WATCHDOG) {
            eng->metrics.crash_loops++;
            eng->last_fault_type = FAULT_PERMANENT_STUCK_AT;
            if (task->priority == TASK_PRIO_CRITICAL) {
                critical_crashed = true;
            }
            continue;
        }

        if (eng->mode == AEGIS_MODE_DUAL_BANK) {
            if (task->active_block != task->backup_block) {
                bool dummy = false;
                aegis_err_t berr = inspect_task_block(eng, t, task->backup_block, false, &dummy, NULL);
                if (berr == AEGIS_ERR_RECOVERY_PENDING) {
                    ledger_record_read_instability(eng, t, task->backup_block);
                    tick_err = AEGIS_ERR_RECOVERY_PENDING;
                    continue;
                }
                if (berr == AEGIS_OK) {
                    task->active_block = task->backup_block;
                    task->mode = TASK_RELOCATED;
                    eng->metrics.relocations_succeeded++;
                    uint64_t rec_us = storage_time_us(eng) - t_detected;
                    eng->metrics.last_recover_time_us = rec_us;
                    eng->metrics.total_recover_time_us += rec_us;
                    eng->metrics.recover_events++;
                    continue;
                }
            }
            task->mode = TASK_CRASHED;
            eng->metrics.crash_loops++;
            if (task->priority == TASK_PRIO_CRITICAL) {
                critical_crashed = true;
            }
            continue;
        }

        uint64_t verified_backup[AEGIS_BLOCK_WORDS];
        aegis_err_t backup_err = read_verified_task_backup(eng, t, verified_backup);
        if (backup_err == AEGIS_ERR_TIMEOUT || backup_err == AEGIS_ERR_BUS_ERROR) return backup_err;
        if (backup_err == AEGIS_ERR_RECOVERY_PENDING) {
            ledger_record_read_instability(eng, t, task->backup_block);
            tick_err = AEGIS_ERR_RECOVERY_PENDING;
            continue;
        }
        bool backup_payload_verified = (backup_err == AEGIS_OK);
        bool backup_integrity_fault = (backup_err != AEGIS_OK);
        if (backup_err != AEGIS_OK && ierr == AEGIS_OK && had_secded_fix) {
            /* The corrected active payload is a valid recovery source, but this
             * does not retroactively make the physical backup healthy. */
            memcpy(verified_backup, corrected_active, sizeof(verified_backup));
            backup_err = AEGIS_OK;
        }
        if (backup_err != AEGIS_OK) {
            eng->last_fault_type = FAULT_STORAGE_INTEGRITY;
            ledger_append(eng, t, task->active_block, (uint8_t)AEGIS_EVENT_BACKUP_INVALID, 0U,
                          AEGIS_CONFIDENCE_OBSERVED);
            ledger_set_latest_outcome(eng, AEGIS_FAULT_OUTCOME_FAILED, 0U);
            aegis_err_t handled = handle_unrecoverable_task(eng, t, backup_err);
            if (handled != AEGIS_OK) {
                return handled;
            }
            continue;
        }

        /* Correctable single-bit events accumulate without destructive action. */
        bool persistent_suspect = false;
        if (transient_corrected && !already_quarantined) {
            uint8_t next_fail_count = eng->map.fail_count[task->active_block];
            if (next_fail_count < UINT8_MAX) next_fail_count++;
            if (next_fail_count < 3U) {
                saturate_inc_u8(&eng->map.fail_count[task->active_block]);
                ledger_append(eng, t, task->active_block, AEGIS_EVENT_CORRECTABLE_SINGLE_BIT,
                              AEGIS_EVIDENCE_ECC_CORRECTED, AEGIS_CONFIDENCE_OBSERVED);
                tick_err = AEGIS_OK;
                continue;
            }
            persistent_suspect = true;
        }
        /* ECRG is the sole authorization point before quarantine or relocation.
         * Journal preflight is read-only; commit below rechecks quorum before publishing.
         * B2-M maps the three journal slots to distinct FRAM dies and SPI3/SPI1/I2C1 paths. The MCU and supply remain common-mode risks; other board profiles may map logical slots differently. */
        aegis_ecrg_evidence_t ecrg_evidence = {0};
        ecrg_evidence.stable_fault = (!transient_corrected || persistent_suspect || already_quarantined);
        ecrg_evidence.secded_uncorrectable = (ierr == AEGIS_ERR_ECC_DOUBLE_BIT);
        ecrg_evidence.task_crc_mismatch = (ierr == AEGIS_ERR_CRC_MISMATCH);
        ecrg_evidence.persistent_suspect = persistent_suspect;
        ecrg_evidence.persisted_quarantine = already_quarantined;
        ecrg_evidence.backup_verified = backup_payload_verified;
        ecrg_evidence.active_payload_verified = (ierr == AEGIS_OK);
        ecrg_evidence.backup_integrity_fault = backup_integrity_fault;
        aegis_err_t journal_preflight = aegis_journal_validate_quorum_storage(&eng->storage);
        ecrg_evidence.transport_healthy =
            (journal_preflight != AEGIS_ERR_TIMEOUT && journal_preflight != AEGIS_ERR_BUS_ERROR);
        ecrg_evidence.journal_quorum = (journal_preflight == AEGIS_OK);
        aegis_ecrg_decision_t ecrg_decision = aegis_ecrg_evaluate(&ecrg_evidence);
        ledger_append_ecrg(eng, t, task->active_block, ecrg_decision, &ecrg_evidence);
        if (ecrg_decision != AEGIS_ECRG_AUTHORIZE_RELOCATION) {
            if (ecrg_decision == AEGIS_ECRG_DEFER) {
                tick_err = AEGIS_ERR_RECOVERY_PENDING;
                continue; /* incomplete evidence: retry without mutating the map */
            }
            /* A contradictory/insufficient evidence set is not a retryable
             * transport anomaly. Stop serving the affected task fail-closed. */
            ledger_set_latest_outcome(eng, AEGIS_FAULT_OUTCOME_FAILED, 0U);
            return handle_unrecoverable_task(eng, t, AEGIS_ERR_JOURNAL_CORRUPT);
        }

        eng->last_fault_type = (transient_corrected || active_state == BLOCK_SUSPECT)
                                   ? FAULT_TRANSIENT_SINGLE_SEU : FAULT_STORAGE_INTEGRITY;
        uint8_t evidence = AEGIS_EVIDENCE_BACKUP_VERIFIED;
        uint8_t confidence = AEGIS_CONFIDENCE_OBSERVED;
        if (transient_corrected) {
            evidence = (uint8_t)(evidence | AEGIS_EVIDENCE_ECC_CORRECTED |
                                 AEGIS_EVIDENCE_BLOCK_CRC_MATCH | AEGIS_EVIDENCE_TASK_CRC_MATCH);
            confidence = AEGIS_CONFIDENCE_CORROBORATED;
        } else if (active_state == BLOCK_SUSPECT) {
            evidence = (uint8_t)(evidence | AEGIS_EVIDENCE_PERSISTED_SUSPECT);
            confidence = AEGIS_CONFIDENCE_CORROBORATED;
        }
        uint8_t diagnostic_fault_type = (uint8_t)(transient_corrected
            ? AEGIS_EVENT_CORRECTABLE_SINGLE_BIT
            : ((active_state == BLOCK_SUSPECT) ? AEGIS_EVENT_SUSPECT_RECOVERY_RESUMED
                                               : AEGIS_EVENT_STORAGE_INTEGRITY));
        ledger_append(eng, t, task->active_block, diagnostic_fault_type, evidence, confidence);
        if (transient_corrected && !already_quarantined) {
            eng->map.fail_count[task->active_block] = 3U;
            eng->map.block_state[task->active_block] = BLOCK_SUSPECT;
            eng->map.sys_state = SYS_RELOCATING;
            aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
            if (jerr == AEGIS_ERR_POWER_CUT) {
                eng->metrics.power_cuts_survived++;
            }
            if (jerr != AEGIS_OK) {
                return jerr;
            }
            eng->metrics.journal_commits++;
            already_quarantined = true;
        } else if (!already_quarantined) {
            eng->map.block_state[task->active_block] = BLOCK_DEAD;
            saturate_inc_u8(&eng->map.fail_count[task->active_block]);
            eng->metrics.permanent_blocks_isolated++;
            if (eng->map.sys_state == SYS_NORMAL) {
                eng->map.sys_state = SYS_RELOCATING;
            }
            aegis_err_t jerr = aegis_journal_commit_storage(&eng->storage, &eng->map);
            if (jerr == AEGIS_ERR_POWER_CUT) {
                eng->metrics.power_cuts_survived++;
            }
            if (jerr != AEGIS_OK) {
                return jerr;
            }
            eng->metrics.journal_commits++;
        }

        aegis_err_t rel_err = relocate_task_aegismem(eng, t, verified_backup);
        if (rel_err == AEGIS_ERR_RECOVERY_PENDING) {
            tick_err = rel_err;
            break; /* one spare candidate per watchdog window */
        }
        if (rel_err == AEGIS_ERR_NO_SPARE) {
            ledger_set_latest_outcome(eng, AEGIS_FAULT_OUTCOME_FAILED, 0U);
            tick_err = rel_err;
            break; /* return to main loop before another task can consume watchdog time */
        }
        if (rel_err != AEGIS_OK) {
            if (rel_err != AEGIS_ERR_POWER_CUT && rel_err != AEGIS_ERR_RECOVERY_PENDING)
                ledger_set_latest_outcome(eng, AEGIS_FAULT_OUTCOME_FAILED, 0U);
            return rel_err;
        }
        if (task->mode == TASK_SHED) {
            ledger_set_latest_outcome(eng, AEGIS_FAULT_OUTCOME_FAILED, 0U);
        } else {
            ledger_set_latest_outcome(eng, AEGIS_FAULT_OUTCOME_RECOVERED, AEGIS_EVIDENCE_REPLACEMENT_READBACK);
        }
        if (task->mode == TASK_SHED) {
            tick_err = AEGIS_ERR_RECOVERY_PENDING;
            break; /* durable degradation decision; service WDI before more work */
        }

        uint64_t rec_us = storage_time_us(eng) - t_detected;
        eng->metrics.last_recover_time_us = rec_us;
        eng->metrics.total_recover_time_us += rec_us;
        eng->metrics.recover_events++;
        tick_err = AEGIS_ERR_RECOVERY_PENDING;
        break; /* one relocation transaction per health cycle */
    }

    if (eng->map.sys_state == SYS_FAIL_CLOSED && tick_err == AEGIS_OK) {
        tick_err = AEGIS_ERR_NO_SPARE;
    }

    if (critical_crashed) {
        eng->map.sys_state = SYS_CRASHED;
        tick_err = AEGIS_ERR_CRITICAL_CRASH;
    }

    if (eng->map.sys_state != SYS_CRASHED &&
        eng->map.sys_state != SYS_FAIL_CLOSED) {
        bool any_dead = false;
        bool active_dead = false;
        bool any_shed = false;
        for (uint8_t b = 0U; b < AEGIS_NUM_BLOCKS; ++b) {
            if (eng->map.block_state[b] == BLOCK_DEAD ||
                eng->map.block_state[b] == BLOCK_SUSPECT) {
                any_dead = true; /* SUSPECT is isolated from allocation and means degraded service. */
            }
        }
        for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
            const aegis_reloc_entry_t *entry = &eng->map.tasks[t];
            if (entry->mode == TASK_SHED || entry->mode == TASK_FAILED_CLOSED) {
                any_shed = true;
            } else if (entry->active_block < AEGIS_NUM_BLOCKS &&
                       eng->map.block_state[entry->active_block] == BLOCK_DEAD) {
                active_dead = true;
            }
        }
        aegis_sys_state_t derived_state = active_dead ? SYS_RELOCATING :
                                           ((any_dead || any_shed) ? SYS_DEGRADED : SYS_NORMAL);
        if (derived_state != eng->map.sys_state) {
            eng->map.sys_state = (uint8_t)derived_state;
            aegis_err_t state_commit = aegis_journal_commit_storage(&eng->storage, &eng->map);
            if (state_commit == AEGIS_ERR_POWER_CUT) {
                eng->metrics.power_cuts_survived++;
            }
            if (state_commit != AEGIS_OK) {
                return state_commit;
            }
            eng->metrics.journal_commits++;
        }
    }

    if (eng->mode == AEGIS_MODE_AEGISMEM && eng->map.sys_state == SYS_FAIL_CLOSED) {
        /* The external Golden sector is only a repairable reference cache. Continue
         * checking it for diagnostics in fail-closed mode, but never let cache failure
         * change the critical task's explicit fail-closed state or stop telemetry. */
        (void)verify_golden_block_storage(eng);
    }

    if (aegis_is_telemetry_alive(eng)) {
        eng->metrics.telemetry_ok_ticks++;
        if (out_pkt != NULL) {
            (void)aegis_encode_telemetry(eng, out_pkt);
        }
    }

    /* While critical data is fail-closed every tick reports it explicitly, so the failure can
     * never be mistaken for a successful recovery by a caller that only checks the return code. */
    if (tick_err == AEGIS_OK && eng->mode == AEGIS_MODE_AEGISMEM &&
        eng->map.sys_state != SYS_CRASHED && eng->map.sys_state != SYS_FAIL_CLOSED) {
        aegis_err_t scrub_err = scrub_one_background_copy(eng);
        if (scrub_err != AEGIS_OK) return scrub_err;
    }

    if (eng->map.sys_state == SYS_FAIL_CLOSED && tick_err == AEGIS_OK) {
        tick_err = AEGIS_ERR_NO_SPARE;
    }
    return tick_err;
}

uint8_t aegis_count_blocks_in_state(const aegis_engine_t *eng, aegis_block_state_t state) {
    if (eng == NULL) {
        return 0U;
    }
    uint8_t cnt = 0U;
    for (uint8_t b = 0U; b < AEGIS_NUM_BLOCKS; ++b) {
        if (eng->map.block_state[b] == (uint8_t)state) {
            cnt++;
        }
    }
    return cnt;
}

bool aegis_is_telemetry_alive(const aegis_engine_t *eng) {
    if (eng == NULL) {
        return false;
    }
    if (eng->map.sys_state == SYS_CRASHED) {
        return false;
    }
    if (eng->map.sys_state == SYS_FAIL_CLOSED) {
        /* Diagnostics stay up with an explicit state. Data validity is reported separately. */
        return true;
    }
    return (eng->map.tasks[0].mode == TASK_NORMAL ||
            eng->map.tasks[0].mode == TASK_RELOCATED);
}

static void record_bytes_to_words(const uint8_t record[AEGIS_RECORD_BYTES],
                                   uint64_t words[AEGIS_BLOCK_WORDS]) {
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        uint64_t value = 0U;
        for (uint8_t b = 0U; b < 8U; ++b) {
            value |= (uint64_t)record[(size_t)w * 8U + b] << (8U * b);
        }
        words[w] = value;
    }
}

static void record_words_to_bytes(const uint64_t words[AEGIS_BLOCK_WORDS],
                                  uint8_t record[AEGIS_RECORD_BYTES]) {
    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        for (uint8_t b = 0U; b < 8U; ++b) {
            record[(size_t)w * 8U + b] = (uint8_t)(words[w] >> (8U * b));
        }
    }
}

aegis_err_t aegis_engine_read_record(aegis_engine_t *eng, uint8_t task_id,
                                     uint8_t out_record[AEGIS_RECORD_BYTES]) {
    if (eng == NULL || out_record == NULL || eng->storage.ops == NULL ||
        task_id >= AEGIS_MAX_TASKS) return AEGIS_ERR_INVALID_ARG;
    const aegis_reloc_entry_t *task = &eng->map.tasks[task_id];
    if (task->mode == TASK_SHED || task->mode == TASK_CRASHED ||
        task->mode == TASK_FAILED_CLOSED) {
        return AEGIS_ERR_NO_SPARE;
    }
    uint64_t words[AEGIS_BLOCK_WORDS];
    bool corrected = false;
    aegis_err_t err = inspect_task_block(eng, task_id, task->active_block, true,
                                         &corrected, words);
    if (err != AEGIS_OK) return err;
    record_words_to_bytes(words, out_record);
    return AEGIS_OK;
}

aegis_err_t aegis_engine_write_record(aegis_engine_t *eng, uint8_t task_id,
                                      const uint8_t record[AEGIS_RECORD_BYTES]) {
    if (eng == NULL || record == NULL || eng->storage.ops == NULL ||
        task_id >= AEGIS_MAX_TASKS) return AEGIS_ERR_INVALID_ARG;
    aegis_reloc_entry_t *task = &eng->map.tasks[task_id];
    if ((task->mode != TASK_NORMAL && task->mode != TASK_RELOCATED) ||
        eng->map.sys_state == SYS_FAIL_CLOSED || eng->map.sys_state == SYS_CRASHED) {
        return AEGIS_ERR_NO_SPARE;
    }
    if (task->active_block >= AEGIS_NUM_BLOCKS || task->backup_block >= AEGIS_NUM_BLOCKS ||
        task->active_block == task->backup_block || task->version == UINT32_MAX) {
        return AEGIS_ERR_JOURNAL_CORRUPT;
    }

    /* A spare provides a transactional third copy. Program and verify both new
     * copies before the journal publishes the new active/backup mapping. */
    int spare = find_best_free_spare(eng);
    if (spare < 0) return AEGIS_ERR_NO_SPARE;
    uint64_t words[AEGIS_BLOCK_WORDS];
    record_bytes_to_words(record, words);
    uint32_t new_crc = compute_words_crc32c(words, AEGIS_BLOCK_WORDS);

    aegis_err_t err = write_and_verify_block(eng, (uint8_t)spare, words, new_crc, true);
    if (err != AEGIS_OK) return err;
    err = write_and_verify_block(eng, task->backup_block, words, new_crc, true);
    if (err != AEGIS_OK) return err;

    uint8_t old_active = task->active_block;
    uint8_t old_backup = task->backup_block;
    uint32_t old_crc = task->expected_crc32c;
    uint32_t old_version = task->version;
    task->active_block = (uint8_t)spare;
    task->backup_block = old_backup;
    task->expected_crc32c = new_crc;
    task->version++;

    err = aegis_journal_commit_storage(&eng->storage, &eng->map);
    if (err != AEGIS_OK) {
        /* A power-cut result requires reboot/replay. For ordinary commit errors,
         * restore the old in-RAM mapping; the old active block remains intact. */
        if (err != AEGIS_ERR_POWER_CUT) {
            task->active_block = old_active;
            task->backup_block = old_backup;
            task->expected_crc32c = old_crc;
            task->version = old_version;
        }
        return err;
    }
    eng->metrics.journal_commits++;
    return AEGIS_OK;
}

aegis_err_t aegis_encode_telemetry(aegis_engine_t *eng, aegis_telemetry_pkt_t *out_pkt) {
    if (eng == NULL || out_pkt == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    uint8_t *p = out_pkt->bytes;
    memset(p, 0, AEGIS_TELEMETRY_PKT_SIZE);

    eng->telemetry_seq++;

    uint8_t active_mask = 0U;
    uint8_t shed_mask = 0U;
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        if (eng->map.tasks[t].mode == TASK_NORMAL || eng->map.tasks[t].mode == TASK_RELOCATED) {
            active_mask |= (uint8_t)(1U << t);
        } else if (eng->map.tasks[t].mode == TASK_SHED) {
            shed_mask |= (uint8_t)(1U << t);
        }
    }

    p[0]  = (uint8_t)(AEGIS_TELEMETRY_MAGIC & 0xFFU);
    p[1]  = (uint8_t)((AEGIS_TELEMETRY_MAGIC >> 8U) & 0xFFU);
    p[2]  = (uint8_t)(eng->telemetry_seq & 0xFFU);
    p[3]  = (uint8_t)((eng->telemetry_seq >> 8U) & 0xFFU);
    p[4]  = eng->map.sys_state;
    p[5]  = aegis_count_blocks_in_state(eng, BLOCK_HEALTHY);
    p[6]  = aegis_count_blocks_in_state(eng, BLOCK_DEAD);
    p[7]  = active_mask;
    p[8]  = shed_mask;
    p[9]  = eng->last_fault_block;
    p[10] = eng->last_fault_type;
    p[11] = (uint8_t)(eng->metrics.secded_single_corrections & 0xFFU);
    p[12] = (uint8_t)(eng->metrics.relocations_succeeded & 0xFFU);
    p[13] = (uint8_t)(eng->metrics.power_cuts_survived & 0xFFU);
    p[14] = (uint8_t)(eng->map.seq_num & 0xFFU);
    p[15] = (uint8_t)((eng->map.seq_num >> 8U) & 0xFFU);

    uint32_t crc = aegis_crc32c(p, 16U);
    p[16] = (uint8_t)(crc & 0xFFU);
    p[17] = (uint8_t)((crc >> 8U) & 0xFFU);
    p[18] = (uint8_t)((crc >> 16U) & 0xFFU);
    p[19] = (uint8_t)((crc >> 24U) & 0xFFU);
    return AEGIS_OK;
}

bool aegis_verify_telemetry(const aegis_telemetry_pkt_t *pkt) {
    if (pkt == NULL) {
        return false;
    }
    const uint8_t *p = pkt->bytes;
    uint16_t magic = (uint16_t)((uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8U));
    if (magic != AEGIS_TELEMETRY_MAGIC) {
        return false;
    }
    uint32_t stored = (uint32_t)p[16]
                    | ((uint32_t)p[17] << 8U)
                    | ((uint32_t)p[18] << 16U)
                    | ((uint32_t)p[19] << 24U);
    return aegis_crc32c(p, 16U) == stored;
}
