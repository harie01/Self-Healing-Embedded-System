#ifndef AEGIS_PHYS_HAL_H
#define AEGIS_PHYS_HAL_H

/*
 * Package A / D / E: Physical storage backend bridging W25Q16RVCNJM (W25Q16RV SPI NOR) and
 * MB85RS64TPNF-G-AME2 (MB85RS64T SPI FRAM) into the backend-neutral aegis_storage_t interface.
 *
 * Physical layout inside W25Q16RV (2 MiB, 512 x 4 KiB sectors):
 *   - Sector 0..15: 1 logical block per dedicated 4 KiB sector.
 *   - Record wire format: 292 bytes (256B data + 32B SECDED + 4B CRC32C) written
 *     across two consecutive 256-byte pages (256 B + 36 B).
 *   - Block 0 (Golden Core) is guarded against erase/program unless explicitly unlocked.
 *
 * Physical layout inside MB85RS64T (8 KiB):
 *   - 6 alternating journal slots x 192-byte fixed-endian wire records = 1,152 bytes
 *     at offsets 0x0000..0x02FF (no raw C struct casts).
 */

#include "w25q16jv.h"
#include "mb85rs64v.h"
#include "aegismem_types.h"
#include "aegismem_storage.h"

#define PHYS_NOR_BASE_SECTOR         0U
#define PHYS_NOR_SECTOR_STRIDE       1U
#define PHYS_FRAM_JOURNAL_BASE_ADDR  0x0000U
#define PHYS_FRAM_SLOT_STRIDE        AEGIS_JOURNAL_WIRE_BYTES /* 192 B */

typedef struct {
    w25q16_t    *nor;
    mb85rs64v_t *fram;
    bool         golden_write_unlocked;
} aegis_phys_hal_t;

void        aegis_phys_hal_init(aegis_phys_hal_t *phal, w25q16_t *nor, mb85rs64v_t *fram);
void        aegis_phys_hal_bind_storage(aegis_phys_hal_t *phal, aegis_storage_t *out_storage);

aegis_err_t aegis_phys_hal_read_block(aegis_phys_hal_t *phal, uint8_t block_id,
                                      aegis_ecc_word_t *out_words, uint32_t *out_crc);
aegis_err_t aegis_phys_hal_erase_block(aegis_phys_hal_t *phal, uint8_t block_id);
aegis_err_t aegis_phys_hal_write_block(aegis_phys_hal_t *phal, uint8_t block_id,
                                       const aegis_ecc_word_t *in_words, uint32_t in_crc);
aegis_err_t aegis_phys_hal_journal_read(aegis_phys_hal_t *phal, uint8_t slot,
                                        uint8_t *out_bytes, size_t len);
aegis_err_t aegis_phys_hal_journal_write(aegis_phys_hal_t *phal, uint8_t slot,
                                         const uint8_t *in_bytes, size_t len);

#endif /* AEGIS_PHYS_HAL_H */
