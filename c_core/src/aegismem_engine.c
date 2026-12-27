#include "aegismem_engine.h"
#include "aegismem_ecc.h"
#include "aegismem_journal.h"
#include <string.h>

#define ENGINE_HAL(eng) (((eng)->hal_ref != NULL) ? (eng)->hal_ref : &(eng)->hal)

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

static bool is_block_assigned_to_running_task(const aegis_fault_map_t *map, uint8_t block_id) {
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        const aegis_reloc_entry_t *task = &map->tasks[t];
        /* A backup is reserved even when its task is shed or relocated. */
        if (task->backup_block == block_id) {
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
                                          const uint64_t *plain, uint32_t expected_crc) {
    aegis_ecc_word_t encoded[AEGIS_BLOCK_WORDS];
    aegis_ecc_word_t readback[AEGIS_BLOCK_WORDS];
    uint32_t rb_crc = 0U;

    encode_block_words(plain, encoded);

    aegis_err_t err = aegis_hal_erase_block(ENGINE_HAL(eng), block_id);
    if (err == AEGIS_ERR_POWER_CUT) {
        return AEGIS_ERR_POWER_CUT;
    }
    if (err == AEGIS_ERR_WEAR_OUT) {
        return AEGIS_ERR_WEAR_OUT;
    }
    if (err != AEGIS_OK) {
        return err;
    }

    err = aegis_hal_write_block(ENGINE_HAL(eng), block_id, encoded, expected_crc);
    if (err == AEGIS_ERR_POWER_CUT) {
        return AEGIS_ERR_POWER_CUT;
    }
    if (err != AEGIS_OK) {
        return err;
    }

    err = aegis_hal_read_block(ENGINE_HAL(eng), block_id, readback, &rb_crc);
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
    return AEGIS_OK;
}

/*
 * Read recovery data from the persistent backup block. Controller RAM reference
 * arrays are intentionally not used as recovery authority.
 */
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

    aegis_err_t err = aegis_hal_read_block(ENGINE_HAL(eng), task->backup_block,
                                           encoded, &stored_crc);
    if (err != AEGIS_OK) {
        return err;
    }

    for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
        uint64_t data = encoded[w].data;
        uint8_t ecc = encoded[w].ecc;
        aegis_ecc_status_t status = aegis_hamming7264_decode(&data, &ecc);
        if (status == ECC_UNCORRECTABLE_DOUBLE) {
            return AEGIS_ERR_ECC_DOUBLE_BIT;
        }
        out_words[w] = data;
    }

    if (stored_crc != task->expected_crc32c ||
        compute_words_crc32c(out_words, AEGIS_BLOCK_WORDS) != task->expected_crc32c) {
        return AEGIS_ERR_CRC_MISMATCH;
    }
    return AEGIS_OK;
}

static int find_best_free_spare(const aegis_engine_t *eng) {
    int best_block = -1;
    uint32_t lowest_erase = 0xFFFFFFFFU;

    for (uint8_t b = 1U; b < AEGIS_NUM_BLOCKS; ++b) {
        if (eng->map.block_state[b] == BLOCK_HEALTHY &&
            !is_block_assigned_to_running_task(&eng->map, b)) {
            uint32_t ec = ENGINE_HAL(eng)->blocks[b].erase_count;
            if (ec < lowest_erase) {
                lowest_erase = ec;
                best_block = (int)b;
            }
        }
    }
    return best_block;
}

/* Reclaim a healthy block from the lowest-priority running non-critical task */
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
    eng->map.tasks[victim_task].mode = TASK_SHED;
    eng->metrics.tasks_shed++;
    if (eng->map.sys_state == SYS_NORMAL) {
        eng->map.sys_state = SYS_DEGRADED;
    }
    return (int)freed_block;
}

static aegis_err_t engine_factory_init_internal(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                                aegis_sim_hal_t *persistent_hal, uint32_t block_endurance) {
    if (eng == NULL || !valid_engine_mode(mode)) {
        return AEGIS_ERR_INVALID_ARG;
    }
    memset(eng, 0, sizeof(*eng));
    eng->mode = mode;
    eng->hal_ref = (persistent_hal != NULL) ? persistent_hal : &eng->hal;
    aegis_hal_init(ENGINE_HAL(eng), block_endurance);

    /* Initialize Golden Core in Block 0 */
    generate_deterministic_image(0x1000U, eng->golden_ref_image);
    eng->golden_ref_crc = compute_words_crc32c(eng->golden_ref_image, AEGIS_BLOCK_WORDS);
    aegis_err_t gerr = write_and_verify_block(eng, AEGIS_GOLDEN_BLOCK_ID, eng->golden_ref_image, eng->golden_ref_crc);
    if (gerr != AEGIS_OK) {
        return gerr;
    }

    /* Initialize Fault Map */
    eng->map.magic = AEGIS_FAULT_MAP_MAGIC;
    eng->map.seq_num = 0U;
    eng->map.phase = 1U;
    eng->map.sys_state = SYS_NORMAL;
    eng->map.block_state[AEGIS_GOLDEN_BLOCK_ID] = BLOCK_GOLDEN;
    for (uint8_t b = 1U; b < AEGIS_NUM_BLOCKS; ++b) {
        eng->map.block_state[b] = BLOCK_HEALTHY;
        eng->map.fail_count[b] = 0U;
    }

    const uint8_t prios[AEGIS_MAX_TASKS] = {
        TASK_PRIO_CRITICAL,  /* Task 0: TELEMETRY_CORE */
        TASK_PRIO_CRITICAL,  /* Task 1: THERMAL_CTRL */
        TASK_PRIO_IMPORTANT, /* Task 2: SENSOR_FUSION */
        TASK_PRIO_OPTIONAL   /* Task 3: DIAGNOSTICS */
    };

    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        generate_deterministic_image(0x2000U + (uint32_t)t * 17U, eng->task_ref_images[t]);
        eng->task_ref_crc[t] = compute_words_crc32c(eng->task_ref_images[t], AEGIS_BLOCK_WORDS);

        uint8_t act_blk = (uint8_t)(1U + t);
        uint8_t bak_blk = (uint8_t)(5U + t);

        eng->map.tasks[t].task_id = t;
        eng->map.tasks[t].priority = prios[t];
        eng->map.tasks[t].active_block = act_blk;
        eng->map.tasks[t].backup_block = bak_blk;
        eng->map.tasks[t].mode = TASK_NORMAL;
        eng->map.tasks[t].expected_crc32c = eng->task_ref_crc[t];
        eng->map.tasks[t].version = 1U;

        aegis_err_t aerr = write_and_verify_block(eng, act_blk, eng->task_ref_images[t], eng->task_ref_crc[t]);
        if (aerr != AEGIS_OK) {
            return aerr;
        }
        aegis_err_t berr = write_and_verify_block(eng, bak_blk, eng->task_ref_images[t], eng->task_ref_crc[t]);
        if (berr != AEGIS_OK) {
            return berr;
        }
    }

    /* Reset simulated clock after factory provisioning */
    ENGINE_HAL(eng)->sim_time_us = 0U;

    aegis_err_t err = aegis_journal_commit(ENGINE_HAL(eng), &eng->map);
    if (err == AEGIS_OK) {
        eng->metrics.journal_commits++;
    }
    return err;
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

aegis_err_t aegis_engine_boot_recover(aegis_engine_t *eng) {
    if (eng == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    uint32_t healed = 0U;
    aegis_err_t err = aegis_journal_load(ENGINE_HAL(eng), &eng->map, &healed);
    if (err != AEGIS_OK) {
        eng->metrics.brick_events++;
        eng->map.sys_state = SYS_CRASHED;
        return err;
    }
    eng->metrics.journal_auto_heals += healed;
    return AEGIS_OK;
}

/* Check a block using raw CRC (Watchdog / Dual-Bank) or SECDED + CRC (AegisMem) */
static aegis_err_t inspect_task_block(aegis_engine_t *eng, uint8_t task_idx, uint8_t block_id,
                                      bool use_secded, bool *had_single_bit_fix) {
    aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
    uint64_t plain[AEGIS_BLOCK_WORDS];
    uint32_t stored_crc = 0U;
    *had_single_bit_fix = false;

    aegis_err_t err = aegis_hal_read_block(ENGINE_HAL(eng), block_id, words, &stored_crc);
    if (err != AEGIS_OK) {
        return err;
    }

    if (use_secded) {
        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
            ENGINE_HAL(eng)->sim_time_us += AEGIS_TIMING_SECDED_WORD_US;
            aegis_ecc_status_t st = aegis_hamming7264_decode(&words[w].data, &words[w].ecc);
            if (st == ECC_CORRECTED_SINGLE) {
                eng->metrics.secded_single_corrections++;
                *had_single_bit_fix = true;
            } else if (st == ECC_UNCORRECTABLE_DOUBLE) {
                eng->metrics.secded_double_detections++;
                return AEGIS_ERR_ECC_DOUBLE_BIT;
            }
            plain[w] = words[w].data;
        }
    } else {
        for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
            plain[w] = words[w].data;
        }
    }

    ENGINE_HAL(eng)->sim_time_us += AEGIS_TIMING_CRC32C_BLOCK_US;
    uint32_t calc_crc = compute_words_crc32c(plain, AEGIS_BLOCK_WORDS);
    if (calc_crc != eng->map.tasks[task_idx].expected_crc32c || stored_crc != eng->map.tasks[task_idx].expected_crc32c) {
        eng->metrics.crc_mismatches++;
        return AEGIS_ERR_CRC_MISMATCH;
    }
    return AEGIS_OK;
}

/* Persist degradation for non-critical tasks; only critical loss bricks the node. */
static aegis_err_t handle_unrecoverable_task(aegis_engine_t *eng, uint8_t task_idx,
                                              aegis_err_t cause) {
    aegis_reloc_entry_t *task = &eng->map.tasks[task_idx];
    if (task->priority > TASK_PRIO_CRITICAL) {
        task->mode = TASK_SHED;
        eng->metrics.tasks_shed++;
        if (eng->map.sys_state == SYS_NORMAL) {
            eng->map.sys_state = SYS_DEGRADED;
        }
        aegis_err_t jerr = aegis_journal_commit(ENGINE_HAL(eng), &eng->map);
        if (jerr == AEGIS_ERR_POWER_CUT) {
            eng->metrics.power_cuts_survived++;
        }
        if (jerr != AEGIS_OK) {
            return jerr;
        }
        eng->metrics.journal_commits++;
        return AEGIS_OK;
    }

    task->mode = TASK_CRASHED;
    eng->map.sys_state = SYS_CRASHED;
    eng->metrics.brick_events++;
    return cause;
}

static aegis_err_t relocate_task_aegismem(aegis_engine_t *eng, uint8_t task_idx) {
    aegis_reloc_entry_t *task = &eng->map.tasks[task_idx];
    uint64_t recovery_image[AEGIS_BLOCK_WORDS];
    aegis_err_t backup_err = read_verified_task_backup(eng, task_idx, recovery_image);
    if (backup_err != AEGIS_OK) {
        return handle_unrecoverable_task(eng, task_idx, backup_err);
    }
    uint32_t recovery_crc = task->expected_crc32c;

    while (true) {
        int spare = find_best_free_spare(eng);
        if (spare < 0) {
            /* No free spare: try shedding lower-priority task if this task is higher priority */
            if (task->priority == TASK_PRIO_CRITICAL) {
                int reclaimed = shed_lowest_priority_task(eng, task->priority);
                if (reclaimed >= 0) {
                    spare = reclaimed;
                }
            }
        }

        if (spare < 0) {
            /* Still no spare available */
            if (task->priority > TASK_PRIO_CRITICAL) {
                task->mode = TASK_SHED;
                eng->metrics.tasks_shed++;
                if (eng->map.sys_state == SYS_NORMAL) {
                    eng->map.sys_state = SYS_DEGRADED;
                }
                aegis_err_t jerr = aegis_journal_commit(ENGINE_HAL(eng), &eng->map);
                if (jerr == AEGIS_ERR_POWER_CUT) {
                    eng->metrics.power_cuts_survived++;
                }
                if (jerr != AEGIS_OK) {
                    return jerr;
                }
                eng->metrics.journal_commits++;
                return AEGIS_OK;
            }
            /* Critical task has no healthy block anywhere -> Deterministic Golden-Core Safe Mode */
            task->mode = TASK_GOLDEN_FALLBACK;
            task->active_block = AEGIS_GOLDEN_BLOCK_ID;
            if (eng->map.sys_state != SYS_GOLDEN_CORE_SAFE_MODE) {
                eng->map.sys_state = SYS_GOLDEN_CORE_SAFE_MODE;
                eng->metrics.golden_core_entries++;
            }
            aegis_err_t jerr = aegis_journal_commit(ENGINE_HAL(eng), &eng->map);
            if (jerr == AEGIS_ERR_POWER_CUT) {
                eng->metrics.power_cuts_survived++;
            }
            if (jerr != AEGIS_OK) {
                return jerr;
            }
            eng->metrics.journal_commits++;
            return AEGIS_OK;
        }

        uint8_t cand = (uint8_t)spare;
        /* Atomic Write -> Verify -> Switch: never switch active_block until candidate is 100% verified */
        aegis_err_t werr = write_and_verify_block(eng, cand, recovery_image, recovery_crc);
        if (werr == AEGIS_ERR_POWER_CUT) {
            eng->metrics.power_cuts_survived++;
            return AEGIS_ERR_POWER_CUT;
        }
        if (werr != AEGIS_OK) {
            /* Candidate spare is secretly dead or worn out! Isolate it and try next spare */
            eng->map.block_state[cand] = BLOCK_DEAD;
            saturate_inc_u8(&eng->map.fail_count[cand]);
            eng->metrics.permanent_blocks_isolated++;
            eng->metrics.relocations_failed_bad_spare++;
            aegis_err_t jerr = aegis_journal_commit(ENGINE_HAL(eng), &eng->map);
            if (jerr == AEGIS_ERR_POWER_CUT) {
                eng->metrics.power_cuts_survived++;
            }
            if (jerr != AEGIS_OK) {
                return jerr;
            }
            eng->metrics.journal_commits++;
            continue;
        }

        /* Verification passed! Atomically switch active_block and commit TMR journal */
        task->active_block = cand;
        task->mode = TASK_RELOCATED;
        task->version++;
        aegis_err_t jerr = aegis_journal_commit(ENGINE_HAL(eng), &eng->map);
        if (jerr == AEGIS_ERR_POWER_CUT) {
            eng->metrics.power_cuts_survived++;
        }
        if (jerr != AEGIS_OK) {
            return jerr;
        }
        eng->metrics.journal_commits++;
        eng->metrics.relocations_succeeded++;
        return AEGIS_OK;
    }
}

aegis_err_t aegis_engine_cold_boot(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                   aegis_sim_hal_t *persistent_hal) {
    if (eng == NULL || persistent_hal == NULL || persistent_hal == &eng->hal ||
        !valid_engine_mode(mode)) {
        return AEGIS_ERR_INVALID_ARG;
    }

    /* Model loss of controller SRAM and HAL runtime state while preserving NVM arrays. */
    memset(eng, 0, sizeof(*eng));
    persistent_hal->power_cut_countdown = -1;
    persistent_hal->power_cuts_triggered = 0U;
    persistent_hal->sim_time_us = 0U;
    eng->mode = mode;
    eng->hal_ref = persistent_hal;
    generate_deterministic_image(0x1000U, eng->golden_ref_image);
    eng->golden_ref_crc = compute_words_crc32c(eng->golden_ref_image, AEGIS_BLOCK_WORDS);

    aegis_err_t err = aegis_engine_boot_recover(eng);
    if (err != AEGIS_OK || mode != AEGIS_MODE_AEGISMEM) {
        return err;
    }

    /* Resume any transaction interrupted after the old active block was quarantined. */
    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        aegis_reloc_entry_t *task = &eng->map.tasks[t];
        if (task->mode == TASK_SHED || task->mode == TASK_GOLDEN_FALLBACK ||
            task->mode == TASK_CRASHED) {
            continue;
        }
        if (task->active_block == AEGIS_GOLDEN_BLOCK_ID ||
            task->active_block >= AEGIS_NUM_BLOCKS ||
            task->backup_block >= AEGIS_NUM_BLOCKS ||
            task->active_block == task->backup_block) {
            eng->map.sys_state = SYS_CRASHED;
            eng->metrics.brick_events++;
            return AEGIS_ERR_JOURNAL_CORRUPT;
        }

        uint8_t failed_block = task->active_block;
        bool already_quarantined = (eng->map.block_state[failed_block] == BLOCK_DEAD);
        bool needs_recovery = (eng->map.block_state[failed_block] != BLOCK_HEALTHY);
        if (!needs_recovery) {
            bool had_single_bit_fix = false;
            err = inspect_task_block(eng, t, failed_block, true, &had_single_bit_fix);
            needs_recovery = (err != AEGIS_OK) || had_single_bit_fix;
        }
        if (!needs_recovery) {
            continue;
        }

        /* Quarantine is a one-time durable transition; retries must be idempotent. */
        if (!already_quarantined) {
            eng->map.block_state[failed_block] = BLOCK_DEAD;
            saturate_inc_u8(&eng->map.fail_count[failed_block]);
            eng->metrics.permanent_blocks_isolated++;
            err = aegis_journal_commit(ENGINE_HAL(eng), &eng->map);
            if (err != AEGIS_OK) {
                return err;
            }
            eng->metrics.journal_commits++;
        }

        err = relocate_task_aegismem(eng, t);
        if (err != AEGIS_OK) {
            return err;
        }
    }
    return AEGIS_OK;
}

aegis_err_t aegis_engine_tick(aegis_engine_t *eng, aegis_telemetry_pkt_t *out_pkt) {
    if (eng == NULL) {
        return AEGIS_ERR_INVALID_ARG;
    }
    eng->metrics.total_ticks++;

    bool critical_crashed = false;

    for (uint8_t t = 0U; t < AEGIS_MAX_TASKS; ++t) {
        aegis_reloc_entry_t *task = &eng->map.tasks[t];
        if (task->mode == TASK_SHED || task->mode == TASK_GOLDEN_FALLBACK) {
            continue;
        }

        uint64_t t_start = ENGINE_HAL(eng)->sim_time_us;
        bool had_secded_fix = false;
        bool use_secded = (eng->mode == AEGIS_MODE_AEGISMEM);

        aegis_err_t ierr = inspect_task_block(eng, t, task->active_block, use_secded, &had_secded_fix);

        if (ierr == AEGIS_OK && !had_secded_fix) {
            continue; /* Healthy */
        }

        uint64_t t_detected = ENGINE_HAL(eng)->sim_time_us;
        uint64_t detect_us = t_detected - t_start;
        eng->metrics.last_detect_time_us = detect_us;
        eng->metrics.total_detect_time_us += detect_us;
        eng->metrics.detect_events++;
        eng->last_fault_block = task->active_block;

        if (eng->mode == AEGIS_MODE_WATCHDOG) {
            /* Standard Watchdog: reboots straight back into the same broken block! */
            eng->metrics.crash_loops++;
            eng->last_fault_type = FAULT_PERMANENT_STUCK_AT;
            if (task->priority == TASK_PRIO_CRITICAL) {
                critical_crashed = true;
            }
            continue;
        }

        if (eng->mode == AEGIS_MODE_DUAL_BANK) {
            /* Static Dual-Bank A/B: can only fail over once to static backup_block */
            if (task->active_block != task->backup_block) {
                bool dummy = false;
                aegis_err_t berr = inspect_task_block(eng, t, task->backup_block, false, &dummy);
                if (berr == AEGIS_OK) {
                    task->active_block = task->backup_block;
                    task->mode = TASK_RELOCATED;
                    eng->metrics.relocations_succeeded++;
                    uint64_t rec_us = ENGINE_HAL(eng)->sim_time_us - t_detected;
                    eng->metrics.last_recover_time_us = rec_us;
                    eng->metrics.total_recover_time_us += rec_us;
                    eng->metrics.recover_events++;
                    continue;
                }
            }
            /* Backup already used or also dead -> crash */
            task->mode = TASK_CRASHED;
            eng->metrics.crash_loops++;
            if (task->priority == TASK_PRIO_CRITICAL) {
                critical_crashed = true;
            }
            continue;
        }

        /*
         * Recovery is deliberately non-destructive: do not probe the live block
         * with checkerboard writes and do not rewrite it in place. Verify the
         * persistent backup, quarantine the suspect block, then relocate from
         * that verified NVM copy. This trades extra wear for a recoverable
         * source across interruption during diagnosis and repair.
         */
        uint64_t verified_backup[AEGIS_BLOCK_WORDS];
        aegis_err_t backup_err = read_verified_task_backup(eng, t, verified_backup);
        if (backup_err != AEGIS_OK) {
            aegis_err_t handled = handle_unrecoverable_task(eng, t, backup_err);
            if (handled != AEGIS_OK) {
                return handled;
            }
            continue;
        }

        eng->last_fault_type = FAULT_STORAGE_INTEGRITY;
        eng->map.block_state[task->active_block] = BLOCK_DEAD;
        saturate_inc_u8(&eng->map.fail_count[task->active_block]);
        eng->metrics.permanent_blocks_isolated++;

        aegis_err_t jerr = aegis_journal_commit(ENGINE_HAL(eng), &eng->map);
        if (jerr == AEGIS_ERR_POWER_CUT) {
            eng->metrics.power_cuts_survived++;
        }
        if (jerr != AEGIS_OK) {
            return jerr;
        }
        eng->metrics.journal_commits++;

        aegis_err_t rel_err = relocate_task_aegismem(eng, t);
        if (rel_err != AEGIS_OK) {
            return rel_err;
        }
        if (task->mode == TASK_SHED) {
            continue;
        }

        uint64_t rec_us = ENGINE_HAL(eng)->sim_time_us - t_detected;
        eng->metrics.last_recover_time_us = rec_us;
        eng->metrics.total_recover_time_us += rec_us;
        eng->metrics.recover_events++;
    }

    if (critical_crashed) {
        eng->map.sys_state = SYS_CRASHED;
    } else if (eng->mode == AEGIS_MODE_AEGISMEM && eng->map.sys_state == SYS_GOLDEN_CORE_SAFE_MODE) {
        /* Actively verify & SECDED-scrub Golden Core (Block 0); never fake telemetry if Block 0 itself fails */
        aegis_ecc_word_t gwords[AEGIS_BLOCK_WORDS];
        uint64_t gplain[AEGIS_BLOCK_WORDS];
        uint32_t gstored_crc = 0U;
        bool g_had_fix = false;
        bool g_corrupt = false;

        aegis_err_t gerr = aegis_hal_read_block(ENGINE_HAL(eng), AEGIS_GOLDEN_BLOCK_ID, gwords, &gstored_crc);
        if (gerr != AEGIS_OK) {
            g_corrupt = true;
        } else {
            for (uint8_t w = 0U; w < AEGIS_BLOCK_WORDS; ++w) {
                ENGINE_HAL(eng)->sim_time_us += AEGIS_TIMING_SECDED_WORD_US;
                aegis_ecc_status_t st = aegis_hamming7264_decode(&gwords[w].data, &gwords[w].ecc);
                if (st == ECC_CORRECTED_SINGLE) {
                    eng->metrics.secded_single_corrections++;
                    g_had_fix = true;
                } else if (st == ECC_UNCORRECTABLE_DOUBLE) {
                    eng->metrics.secded_double_detections++;
                    g_corrupt = true;
                    break;
                }
                gplain[w] = gwords[w].data;
            }
            if (!g_corrupt) {
                ENGINE_HAL(eng)->sim_time_us += AEGIS_TIMING_CRC32C_BLOCK_US;
                uint32_t gcalc = compute_words_crc32c(gplain, AEGIS_BLOCK_WORDS);
                if (gcalc != eng->golden_ref_crc || gstored_crc != eng->golden_ref_crc) {
                    eng->metrics.crc_mismatches++;
                    g_corrupt = true;
                }
            }
        }

        /*
         * Golden Core is a read-only execution/recovery anchor. SECDED corrects
         * a single-bit error in the read buffer; never erase/program the anchor
         * from volatile RAM as an attempted scrub.
         */
        (void)g_had_fix;

        if (g_corrupt) {
            eng->map.sys_state = SYS_CRASHED;
        }
    }

    if (aegis_is_telemetry_alive(eng)) {
        eng->metrics.telemetry_ok_ticks++;
        if (out_pkt != NULL) {
            (void)aegis_encode_telemetry(eng, out_pkt);
        }
    }

    return AEGIS_OK;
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
    if (eng->map.sys_state == SYS_GOLDEN_CORE_SAFE_MODE) {
        return true; /* Golden Core keeps compact emergency telemetry alive */
    }
    return (eng->map.tasks[0].mode == TASK_NORMAL ||
            eng->map.tasks[0].mode == TASK_RELOCATED ||
            eng->map.tasks[0].mode == TASK_GOLDEN_FALLBACK);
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
