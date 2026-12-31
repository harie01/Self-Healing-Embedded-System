#ifndef AEGISMEM_HAL_H
#define AEGISMEM_HAL_H

#include "aegismem_types.h"
#include "aegismem_storage.h"

/* Target-profile timing estimates (microseconds), not measured silicon timings.
 * NUCLEO-L432KC firmware currently uses 4 MHz MSI and 2 MHz SPI1.
 * NOR values separate typical and datasheet-maximum internal operation times. The host NOR simulator
 * initialises payload, ECC and CRC storage to the physical erased state (all 1s), not zero-filled RAM.
 * Recalibrate from logic-analyzer and GPIO timing captures before reliability claims.
 */
#define AEGIS_TIMING_TARGET_SYSCLK_HZ       4000000U
#define AEGIS_TIMING_SPI_CLOCK_HZ           2000000U
#define AEGIS_TIMING_SPI_READ_BLOCK_US      1200U    /* 292B record + 4B command/address at 2 MHz */
#define AEGIS_TIMING_NOR_PAGE0_PROGRAM_US  1300U    /* WREN + 4B header + 256B + typical tPP */
#define AEGIS_TIMING_NOR_ECC_PROGRAM_US     420U    /* WREN + 4B header + 32B ECC + typical tPP */
#define AEGIS_TIMING_NOR_CRC_PROGRAM_US     300U    /* WREN + 4B header + 4B CRC + typical tPP */
#define AEGIS_TIMING_NOR_BLOCK_PROGRAM_US  2020U    /* Sum of all 3 physical page-program commands */
#define AEGIS_TIMING_NOR_BLOCK_PROGRAM_MAX_US 7260U /* 3 commands, each with 3ms max tPP */
#define AEGIS_TIMING_NOR_SECTOR_ERASE_US    30000U   /* W25Q16RV_DTR Rev B tSE typical, 4 KiB */
#define AEGIS_TIMING_NOR_SECTOR_ERASE_MAX_US 240000U /* W25Q16RV_DTR Rev B tSE max, 4 KiB */
#define AEGIS_TIMING_FRAM_WRITE_US          784U    /* WREN + 3B header + 192B at 1 MHz */
#define AEGIS_TIMING_FRAM_READ_US           780U    /* 3B header + 192B readback at 1 MHz */
#define AEGIS_TIMING_SECDED_WORD_US         40U      /* First-order 4 MHz estimate, not measured */
#define AEGIS_TIMING_CRC32C_BLOCK_US        500U     /* First-order 4 MHz estimate, not measured */

/* Logical record is 292 bytes (256B payload + 32B SECDED + 4B CRC), larger than a 256B W25Q page. */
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
    aegis_err_t read_error;
    uint8_t  read_error_attempts_remaining; /* UINT8_MAX means persistent */
    /* One-shot read-path corruption, distinct from persistent media stuck-at masks. */
    uint8_t  read_corrupt_attempts_remaining;
    uint8_t  read_corrupt_word_idx;
    uint64_t read_corrupt_data_mask;
    uint8_t  read_corrupt_ecc_mask;
} aegis_sim_block_t;

typedef struct {
    uint8_t  raw[AEGIS_JOURNAL_WIRE_BYTES];
    bool     initialized;
} aegis_sim_fram_slot_t;

typedef enum {
    AEGIS_SIM_FRAM_SINGLE_DIE = 0U, /* Rev B2-J: all six logical slots share one FRAM package/SPI1 */
    AEGIS_SIM_FRAM_THREE_DOMAINS = 1U /* Candidate topology: one replica per SPI3/SPI1/I2C1 device */
} aegis_sim_fram_topology_t;

typedef enum {
    AEGIS_SIM_BUS_SPI3 = 0U,
    AEGIS_SIM_BUS_SPI1 = 1U,
    AEGIS_SIM_BUS_I2C1 = 2U,
    AEGIS_SIM_BUS_COUNT = 3U
} aegis_sim_bus_t;

typedef struct {
    aegis_sim_block_t     blocks[AEGIS_NUM_BLOCKS];
    aegis_sim_fram_slot_t fram_slots[AEGIS_FRAM_SLOTS];
    bool                  fram_slot_write_fail[AEGIS_FRAM_SLOTS];
    aegis_sim_fram_topology_t fram_topology;
    bool                  fram_device_failed[AEGIS_TMR_COPIES];
    bool                  fram_bus_failed[AEGIS_SIM_BUS_COUNT];
    bool                  nor_bus_failed; /* NOR shares SPI1 with candidate FRAM domain 1. */
    bool                  common_power_failed;
    bool                  golden_write_unlocked; /* Explicitly scoped Golden block repair permission. */
    /* Power-cut fault injection: >0 decrements on each write/erase; at 0 triggers torn write */
    int32_t               power_cut_countdown;
    uint32_t              power_cuts_triggered; /* Current runtime; reset on simulated reboot. */
    uint32_t              power_cuts_total;     /* Monotonic across simulated reboots. */
    bool                  power_cut_survive_reset;
    uint64_t              sim_time_us;
} aegis_sim_hal_t;

void aegis_hal_init(aegis_sim_hal_t *hal, uint32_t default_endurance);
/* Switch the simulation to the proposed three-physical-FRAM, three-bus topology. */
aegis_err_t aegis_hal_configure_three_fram_domains(aegis_sim_hal_t *hal);
aegis_err_t aegis_hal_inject_fram_device_failure(aegis_sim_hal_t *hal, uint8_t device, bool enabled);
aegis_err_t aegis_hal_inject_fram_bus_failure(aegis_sim_hal_t *hal, aegis_sim_bus_t bus, bool enabled);
aegis_err_t aegis_hal_inject_common_power_failure(aegis_sim_hal_t *hal, bool enabled);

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
aegis_err_t aegis_hal_inject_read_error(aegis_sim_hal_t *hal, uint8_t block_id,
                                        aegis_err_t error, uint8_t attempts);
aegis_err_t aegis_hal_inject_read_corruption(aegis_sim_hal_t *hal, uint8_t block_id,
                                               uint8_t word_idx, uint64_t data_mask,
                                               uint8_t ecc_mask, uint8_t attempts);
aegis_err_t aegis_hal_inject_transient_flip(aegis_sim_hal_t *hal, uint8_t block_id, uint8_t word_idx,
                                            uint64_t data_flip_mask, uint8_t ecc_flip_mask);
aegis_err_t aegis_hal_inject_fram_corrupt(aegis_sim_hal_t *hal, uint8_t slot, size_t byte_offset, uint8_t xor_mask);
aegis_err_t aegis_hal_inject_fram_write_failure(aegis_sim_hal_t *hal, uint8_t slot, bool enabled);
void        aegis_hal_arm_power_cut(aegis_sim_hal_t *hal, int32_t ops_until_cut);
/* Arm a cut that survives the next simulated reset and fires during boot recovery. */
void        aegis_hal_arm_power_cut_after_reset(aegis_sim_hal_t *hal, int32_t ops_until_cut);

/* Bind the simulator HAL to the backend-neutral storage interface (Package A). */
void        aegis_sim_hal_bind_storage(aegis_sim_hal_t *hal, aegis_storage_t *out_storage);

#endif /* AEGISMEM_HAL_H */
