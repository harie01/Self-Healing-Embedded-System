#ifndef AEGISMEM_HAL_H
#define AEGISMEM_HAL_H

#include "aegismem_types.h"

/* Datasheet-grounded timing parameters (microseconds) for simulated latency accounting */
#define AEGIS_TIMING_SPI_READ_BLOCK_US     180U    /* 256B + ECC @ 20 MHz SPI + overhead */
#define AEGIS_TIMING_NOR_PAGE_PROG_US      400U    /* Winbond W25Q16JV tPP = 0.4 ms typ */
#define AEGIS_TIMING_NOR_SECTOR_ERASE_US   45000U  /* Winbond W25Q16JV tSE = 45 ms typ (4KB sector) */
#define AEGIS_TIMING_FRAM_COMMIT_US        120U    /* Fujitsu MB85RS64V @ 20 MHz, zero wait */
#define AEGIS_TIMING_SECDED_WORD_US        2U      /* Cortex-M4 @ 80 MHz */
#define AEGIS_TIMING_CRC32C_BLOCK_US       25U     /* Cortex-M4 @ 80 MHz */
#define AEGIS_TIMING_PROBE_US              800U    /* 0xAA/0x55 stuck-at verification */

typedef struct {
    aegis_ecc_word_t words[AEGIS_BLOCK_WORDS];
    uint32_t stored_crc32c;
    uint32_t erase_count;
    uint32_t max_erase_cycles;
    /* Hardware fault injection masks per word */
    uint64_t stuck0_data_mask[AEGIS_BLOCK_WORDS]; /* bit=1 means bit is permanently stuck at 0 */
    uint64_t stuck1_data_mask[AEGIS_BLOCK_WORDS]; /* bit=1 means bit is permanently stuck at 1 */
    uint8_t  stuck0_ecc_mask[AEGIS_BLOCK_WORDS];
    uint8_t  stuck1_ecc_mask[AEGIS_BLOCK_WORDS];
    bool     read_locked_fail;
} aegis_sim_block_t;

typedef struct {
    uint8_t  raw[sizeof(aegis_fault_map_t)];
    bool     initialized;
} aegis_sim_fram_slot_t;

typedef struct {
    aegis_sim_block_t     blocks[AEGIS_NUM_BLOCKS];
    aegis_sim_fram_slot_t fram_slots[AEGIS_FRAM_SLOTS];
    /* Power-cut fault injection: >0 decrements on each write/erase; at 0 triggers torn write */
    int32_t               power_cut_countdown;
    uint32_t              power_cuts_triggered;
    uint64_t              sim_time_us;
} aegis_sim_hal_t;

void aegis_hal_init(aegis_sim_hal_t *hal, uint32_t default_endurance);

/* Block storage operations */
aegis_err_t aegis_hal_read_block(aegis_sim_hal_t *hal, uint8_t block_id,
                                 aegis_ecc_word_t *out_words, uint32_t *out_crc);
aegis_err_t aegis_hal_erase_block(aegis_sim_hal_t *hal, uint8_t block_id);
aegis_err_t aegis_hal_write_block(aegis_sim_hal_t *hal, uint8_t block_id,
                                  const aegis_ecc_word_t *in_words, uint32_t in_crc);

/* FRAM TMR Journal operations */
aegis_err_t aegis_hal_fram_read(aegis_sim_hal_t *hal, uint8_t slot, aegis_fault_map_t *out_map);
aegis_err_t aegis_hal_fram_write(aegis_sim_hal_t *hal, uint8_t slot, const aegis_fault_map_t *in_map);

/* Fault injection API (for simulation & testing) */
aegis_err_t aegis_hal_inject_stuck_at(aegis_sim_hal_t *hal, uint8_t block_id, uint8_t word_idx,
                                      uint64_t stuck0_mask, uint64_t stuck1_mask);
aegis_err_t aegis_hal_inject_transient_flip(aegis_sim_hal_t *hal, uint8_t block_id, uint8_t word_idx,
                                            uint64_t data_flip_mask, uint8_t ecc_flip_mask);
aegis_err_t aegis_hal_inject_fram_corrupt(aegis_sim_hal_t *hal, uint8_t slot, size_t byte_offset, uint8_t xor_mask);
void        aegis_hal_arm_power_cut(aegis_sim_hal_t *hal, int32_t ops_until_cut);

#endif /* AEGISMEM_HAL_H */
