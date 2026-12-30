#ifndef AEGIS_PHYS_HAL_H
#define AEGIS_PHYS_HAL_H

/*
 * Package A / D / E: Physical storage backend bridging W25Q16RVCNJM (W25Q16RV SPI NOR) and
 * MB85RS64TPNF-G-AME2 (MB85RS64T SPI FRAM) into the backend-neutral aegis_storage_t interface.
 *
 * Physical layout inside W25Q16RV (2 MiB, 512 x 4 KiB sectors):
 *   - Logical blocks are spaced 16 sectors (64 KiB) apart. Each block occupies
 *     one 4 KiB sector in a distinct 64 KiB erase region, reducing local erase-
 *     region common-mode exposure. All copies still share one NOR die and SPI bus.
 *   - Record wire format: 292 bytes (256B data + 32B SECDED + 4B CRC32C) written
 *     across two consecutive 256-byte pages (256 B + 36 B).
 *   - Block 0 (Golden Core) is guarded against erase/program unless explicitly unlocked.
 *
 * Physical layout inside MB85RS64T (8 KiB):
 *   - 6 alternating journal slots x 192-byte fixed-endian wire records = 1,152 bytes
 *     at offsets 0x0000..0x047F (no raw C struct casts).
 *   - Two 80-byte copy-on-write wear-counter records at 0x0500 and 0x0550;
 *     each NOR erase increments and verifies the inactive FRAM copy before erase.
 */

#include "w25q16rv.h"
#include "mb85rs64v.h"
#include "aegismem_types.h"
#include "aegismem_storage.h"

#define PHYS_NOR_BASE_SECTOR         0U
#define PHYS_NOR_SECTOR_STRIDE       16U
#define PHYS_FRAM_JOURNAL_BASE_ADDR  0x0000U
#define PHYS_FRAM_SLOT_STRIDE        AEGIS_JOURNAL_WIRE_BYTES /* 192 B */

#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
typedef struct {
    bool enabled;
    uint8_t block_id;
    uint8_t word_index;
    uint64_t data_xor_mask;
    uint32_t data_reads_remaining;
    aegis_err_t transport_error;
    uint32_t transport_reads_remaining;
} aegis_phys_fault_injection_t;
#endif

typedef struct {
    w25q16_t    *nor;
    mb85rs64v_t *fram;
    bool         golden_write_unlocked;
    void       (*progress_callback)(void *ctx);
    void        *progress_callback_ctx;
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
    aegis_phys_fault_injection_t fault_injection;
#endif
} aegis_phys_hal_t;

void        aegis_phys_hal_init(aegis_phys_hal_t *phal, w25q16_t *nor, mb85rs64v_t *fram);
void        aegis_phys_hal_bind_storage(aegis_phys_hal_t *phal, aegis_storage_t *out_storage);
void        aegis_phys_hal_set_progress_callback(aegis_phys_hal_t *phal,
                                                  void (*callback)(void *ctx),
                                                  void *callback_ctx);
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
void        aegis_phys_hal_fault_clear(aegis_phys_hal_t *phal);
aegis_err_t aegis_phys_hal_fault_inject_data_xor(aegis_phys_hal_t *phal, uint8_t block_id,
                                                  uint8_t word_index, uint64_t xor_mask,
                                                  uint32_t reads_remaining);
aegis_err_t aegis_phys_hal_fault_inject_transport(aegis_phys_hal_t *phal, uint8_t block_id,
                                                   aegis_err_t error, uint32_t reads_remaining);
#endif

aegis_err_t aegis_phys_hal_read_block(aegis_phys_hal_t *phal, uint8_t block_id,
                                      aegis_ecc_word_t *out_words, uint32_t *out_crc);
aegis_err_t aegis_phys_hal_erase_block(aegis_phys_hal_t *phal, uint8_t block_id);
aegis_err_t aegis_phys_hal_write_block(aegis_phys_hal_t *phal, uint8_t block_id,
                                       const aegis_ecc_word_t *in_words, uint32_t in_crc);
aegis_err_t aegis_phys_hal_journal_read(aegis_phys_hal_t *phal, uint8_t slot,
                                        uint8_t *out_bytes, size_t len);
aegis_err_t aegis_phys_hal_journal_write(aegis_phys_hal_t *phal, uint8_t slot,
                                         const uint8_t *in_bytes, size_t len);
/* Destructive factory-image-only reset of all six FRAM journal slots to 0xFF. */
aegis_err_t aegis_phys_hal_factory_reset_journal(aegis_phys_hal_t *phal);
aegis_err_t aegis_phys_hal_factory_prepare_spares(aegis_phys_hal_t *phal);

#endif /* AEGIS_PHYS_HAL_H */
