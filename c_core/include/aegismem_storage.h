#ifndef AEGISMEM_STORAGE_H
#define AEGISMEM_STORAGE_H

/*
 * Package A: Backend-neutral storage operations table.
 *
 * Layer boundaries:
 *   - Engine policy   (c_core/src/aegismem_engine.c) : detects, quarantines, relocates, degrades.
 *   - Journal codec   (c_core/src/aegismem_journal.c): versioned LE serialization, 2-of-3 quorum.
 *   - Storage backend (this interface)               : simulator HAL OR physical W25Q16RV/MB85RS64T.
 *   - MCU HAL         (firmware/include/stm32l432_hal_if.h): clocks, SysTick, GPIO, SPI, UART, ADC.
 *   - Device drivers  (w25q16jv.c, mb85rs64v.c)      : JEDEC/RDID, WEL, page/sector rules, timeouts.
 *
 * Progress checkpoints are optional and are called only after a verified storage
 * milestone. A hardware adapter may use them to service a progress-gated supervisor;
 * they are never called from byte-polling loops or before verification completes.
 */

#include "aegismem_types.h"

#define AEGIS_JOURNAL_FORMAT_VERSION  3U
#define AEGIS_JOURNAL_WIRE_BYTES      192U
/* Selected Winbond W25Q16RV minimum P/E endurance from the datasheet. */
#define AEGIS_NOR_MIN_ENDURANCE_CYCLES 100000U
#define AEGIS_JOURNAL_COMMIT_MARKER   0x54494D43U /* "CMIT" little-endian */

typedef struct aegis_storage_ops {
    /* Block storage (NOR or simulated block array) */
    aegis_err_t (*read_block)(void *ctx, uint8_t block_id,
                              aegis_ecc_word_t *out_words, uint32_t *out_crc);
    aegis_err_t (*erase_block)(void *ctx, uint8_t block_id);
    aegis_err_t (*write_block)(void *ctx, uint8_t block_id,
                               const aegis_ecc_word_t *in_words, uint32_t in_crc);

    /* Journal storage (FRAM or simulated FRAM slots) operating on serialized wire bytes */
    aegis_err_t (*journal_read)(void *ctx, uint8_t slot, uint8_t *out_bytes, size_t len);
    aegis_err_t (*journal_write)(void *ctx, uint8_t slot, const uint8_t *in_bytes, size_t len);

    /* Optional metadata/hooks (NULL-safe). Allocation policy uses persisted fault-map erase counters. */
    aegis_err_t (*journal_slot_is_blank)(void *ctx, uint8_t slot, bool *out_is_blank);
    uint32_t    (*get_erase_count)(const void *ctx, uint8_t block_id); /* legacy backend diagnostic hook */
    uint64_t    (*get_time_us)(const void *ctx);
    void        (*add_time_us)(void *ctx, uint64_t delta_us);
    void        (*reset_runtime)(void *ctx);
    void        (*progress_checkpoint)(void *ctx);
    aegis_err_t (*restore_golden_block)(void *ctx, const uint64_t *plain_words,
                                        uint32_t expected_crc32c);
} aegis_storage_ops_t;

typedef struct {
    const aegis_storage_ops_t *ops;
    void                      *ctx;
} aegis_storage_t;

#endif /* AEGISMEM_STORAGE_H */
