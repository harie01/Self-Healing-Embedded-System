#ifndef AEGISMEM_PHYS_LAYOUT_H
#define AEGISMEM_PHYS_LAYOUT_H

/*
 * E-02: Page-aware W25Q16JV physical NOR + MB85RS64V FRAM layout model.
 * Preserves the existing c_core logical API while enforcing physical flash rules:
 *   - 256-byte page boundary check (no wrap-around writes)
 *   - 4 KiB sector erase alignment
 *   - NOR 1 -> 0 bit-programming constraint (must erase before 0 -> 1)
 *   - Protected Golden Core sector (sector 0) rejecting writes when locked
 *   - Operation-level power-cut countdown triggering torn writes/erases
 */

#include "aegismem_types.h"

#define AEGIS_PHYS_PAGE_SIZE      256U
#define AEGIS_PHYS_SECTOR_SIZE    4096U
#define AEGIS_PHYS_NUM_SECTORS    16U    /* 16 x 4 KiB = 64 KiB modeled window */
#define AEGIS_PHYS_NOR_BYTES      (AEGIS_PHYS_NUM_SECTORS * AEGIS_PHYS_SECTOR_SIZE)
#define AEGIS_PHYS_FRAM_BYTES     8192U
#define AEGIS_PHYS_FRAM_STRIDE    192U    /* current six-slot journal wire record */

typedef enum {
    PHYS_OK = 0,
    PHYS_ERR_RANGE = -1,
    PHYS_ERR_PAGE_BOUNDARY = -2,
    PHYS_ERR_SECTOR_ALIGN = -3,
    PHYS_ERR_ZERO_TO_ONE = -4,
    PHYS_ERR_GOLDEN_PROTECTED = -5,
    PHYS_ERR_POWER_CUT = -6,
    PHYS_ERR_CRC_MISMATCH = -7
} aegis_phys_err_t;

typedef struct {
    uint8_t  nor[AEGIS_PHYS_NOR_BYTES];
    uint8_t  fram[AEGIS_PHYS_FRAM_BYTES];
    bool     golden_locked;
    int32_t  power_cut_countdown; /* >0 decrements per mutation; 0 triggers torn op */
    uint32_t power_cuts_triggered;
    uint32_t sector_erases;
    uint32_t page_programs;
    uint32_t watchdog_kicks;
    void (*watchdog_cb)(void *ctx);
    void *watchdog_ctx;
} aegis_phys_nvm_t;

void aegis_phys_nvm_init(aegis_phys_nvm_t *nvm);
void aegis_phys_nvm_set_watchdog_cb(aegis_phys_nvm_t *nvm, void (*cb)(void *ctx), void *ctx);
void aegis_phys_nvm_arm_power_cut(aegis_phys_nvm_t *nvm, int32_t ops_until_cut);

aegis_phys_err_t aegis_phys_nor_read(const aegis_phys_nvm_t *nvm, uint32_t addr, uint8_t *out, size_t len);
aegis_phys_err_t aegis_phys_nor_erase_sector(aegis_phys_nvm_t *nvm, uint32_t sector_addr);
aegis_phys_err_t aegis_phys_nor_program_page(aegis_phys_nvm_t *nvm, uint32_t addr, const uint8_t *data, size_t len);

/* High-level record (292 B) helpers spanning 2 consecutive pages in 1 sector */
aegis_phys_err_t aegis_phys_write_record(aegis_phys_nvm_t *nvm, uint8_t sector_id,
                                         const uint8_t payload[AEGIS_BLOCK_PAYLOAD_BYTES],
                                         uint32_t *out_crc32c);
aegis_phys_err_t aegis_phys_verify_record(const aegis_phys_nvm_t *nvm, uint8_t sector_id,
                                          uint8_t out_payload[AEGIS_BLOCK_PAYLOAD_BYTES],
                                          uint32_t *out_crc32c);
aegis_phys_err_t aegis_phys_relocate_record(aegis_phys_nvm_t *nvm, uint8_t src_sector, uint8_t dst_sector);

aegis_phys_err_t aegis_phys_fram_read(const aegis_phys_nvm_t *nvm, uint16_t addr, uint8_t *out, size_t len);
aegis_phys_err_t aegis_phys_fram_write(aegis_phys_nvm_t *nvm, uint16_t addr, const uint8_t *data, size_t len);

#endif /* AEGISMEM_PHYS_LAYOUT_H */
