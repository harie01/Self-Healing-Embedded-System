#ifndef AEGISMEM_TYPES_H
#define AEGISMEM_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define AEGIS_NUM_BLOCKS          16U
#define AEGIS_INVALID_BLOCK       0xFFU
#define AEGIS_GOLDEN_BLOCK_ID     0U
#define AEGIS_BLOCK_WORDS         32U   /* 32 x 64-bit words = 256-byte data payload */
#define AEGIS_BLOCK_PAYLOAD_BYTES (AEGIS_BLOCK_WORDS * 8U)
#define AEGIS_BLOCK_ECC_BYTES     (AEGIS_BLOCK_WORDS)
#define AEGIS_BLOCK_CRC_BYTES     4U
#define AEGIS_BLOCK_RECORD_BYTES  (AEGIS_BLOCK_PAYLOAD_BYTES + AEGIS_BLOCK_ECC_BYTES + AEGIS_BLOCK_CRC_BYTES) /* 292 B */
#define AEGIS_MAX_TASKS           4U
#define AEGIS_TMR_COPIES          3U
#define AEGIS_JOURNAL_SLOTS_PER_REPLICA 2U
#define AEGIS_FRAM_SLOTS           (AEGIS_TMR_COPIES * AEGIS_JOURNAL_SLOTS_PER_REPLICA)
#define AEGIS_FAULT_MAP_MAGIC     0x41454753U /* "AEGS" */
#define AEGIS_TELEMETRY_MAGIC     0xA55AU
#define AEGIS_TELEMETRY_PKT_SIZE  20U   /* Compact <= 32 byte binary delta-telemetry packet */

typedef enum {
    AEGIS_OK = 0,
    AEGIS_ERR_INVALID_ARG = -1,
    AEGIS_ERR_CRC_MISMATCH = -2,
    AEGIS_ERR_ECC_DOUBLE_BIT = -3,
    AEGIS_ERR_STUCK_AT_FAULT = -4,
    AEGIS_ERR_POWER_CUT = -5,
    AEGIS_ERR_NO_SPARE = -6,
    AEGIS_ERR_JOURNAL_CORRUPT = -7,
    AEGIS_ERR_WRITE_VERIFY_FAIL = -8,
    AEGIS_ERR_WEAR_OUT = -9,
    AEGIS_ERR_TIMEOUT = -10,
    AEGIS_ERR_BUS_ERROR = -11,
    AEGIS_ERR_RECOVERY_PENDING = -12, /* durable progress; next health cycle continues */
    AEGIS_ERR_CRITICAL_CRASH = -13, /* immutable Golden Core integrity lost */
    AEGIS_ERR_STACK_BUDGET = -14, /* target stack watermark exceeded configured budget */
    AEGIS_ERR_DEVICE_PROFILE = -15 /* detected memory/supervisor profile does not match the approved BOM */
} aegis_err_t;

typedef enum {
    ECC_OK = 0,
    ECC_CORRECTED_SINGLE = 1,
    ECC_UNCORRECTABLE_DOUBLE = 2
} aegis_ecc_status_t;

typedef enum {
    BLOCK_HEALTHY = 0,
    BLOCK_SUSPECT = 1,
    BLOCK_DEAD = 2,
    BLOCK_GOLDEN = 3
} aegis_block_state_t;

typedef enum {
    TASK_PRIO_CRITICAL = 1,
    TASK_PRIO_IMPORTANT = 2,
    TASK_PRIO_OPTIONAL = 3
} aegis_task_prio_t;

typedef enum {
    TASK_NORMAL = 0,
    TASK_RELOCATED = 1,
    TASK_SHED = 2,
    TASK_RESERVED_LEGACY_3 = 3, /* rejected legacy value; Golden Core is never application data */
    TASK_CRASHED = 4,
    TASK_FAILED_CLOSED = 5 /* critical application data with no verified spare: never serves data */
} aegis_task_mode_t;

typedef enum {
    SYS_NORMAL = 0,
    SYS_FAULT_DETECTED = 1,
    SYS_ISOLATING = 2,
    SYS_RELOCATING = 3,
    SYS_DEGRADED = 4,
    SYS_RESERVED_LEGACY_5 = 5, /* rejected legacy value; no application Golden fallback exists */
    SYS_CRASHED = 6,
    SYS_FAIL_CLOSED = 7 /* application data fail-closed; diagnostics alive, data invalid */
} aegis_sys_state_t;

typedef enum {
    AEGIS_MODE_WATCHDOG = 0,
    AEGIS_MODE_DUAL_BANK = 1,
    AEGIS_MODE_AEGISMEM = 2
} aegis_engine_mode_t;

typedef enum {
    FAULT_NONE = 0,
    FAULT_TRANSIENT_SINGLE_SEU = 1,
    FAULT_TRANSIENT_MULTI_SEU = 2,
    FAULT_PERMANENT_STUCK_AT = 3,
    FAULT_POWER_LOSS = 4,
    FAULT_WEAR_OUT = 5,
    FAULT_METADATA_CORRUPT = 6,
    FAULT_STORAGE_INTEGRITY = 7
} aegis_fault_type_t;

typedef struct {
    uint64_t data;
    uint8_t  ecc; /* bits [6:0] = Hamming(71,64) parity p1..p7, bit 7 = overall parity p0 */
} aegis_ecc_word_t;

typedef struct {
    uint8_t  task_id;
    uint8_t  priority;
    uint8_t  active_block;
    uint8_t  backup_block;
    uint8_t  mode;
    uint8_t  _pad[3];
    uint32_t expected_crc32c;
    uint32_t version;
} aegis_reloc_entry_t;

typedef struct {
    uint32_t magic;
    uint32_t seq_num;
    uint8_t  phase; /* 1 = COMMITTED */
    uint8_t  sys_state;
    uint8_t  _pad[2];
    uint8_t  block_state[AEGIS_NUM_BLOCKS];
    uint8_t  fail_count[AEGIS_NUM_BLOCKS];
    uint32_t erase_count[AEGIS_NUM_BLOCKS]; /* persistent conservative 32-bit erase-intent counters */
    aegis_reloc_entry_t tasks[AEGIS_MAX_TASKS];
    uint32_t record_crc32c;
} aegis_fault_map_t;

/* Compact 20-byte serialized binary delta-telemetry packet */
typedef struct {
    uint8_t bytes[AEGIS_TELEMETRY_PKT_SIZE];
} aegis_telemetry_pkt_t;

typedef struct {
    uint32_t total_ticks;
    uint32_t telemetry_ok_ticks;
    uint32_t crash_loops;
    uint32_t secded_single_corrections;
    uint32_t secded_double_detections;
    uint32_t crc_mismatches;
    uint32_t transient_repairs;
    uint32_t permanent_blocks_isolated;
    uint32_t relocations_succeeded;
    uint32_t relocations_failed_bad_spare;
    uint32_t tasks_shed;
    uint32_t golden_core_entries;
    uint32_t journal_commits;
    uint32_t journal_auto_heals; /* Deprecated ABI field: always zero; boot-time journal repair is disabled. */
    uint32_t power_cuts_survived;
    uint32_t brick_events;
    uint64_t total_detect_time_us;
    uint64_t total_recover_time_us;
    uint64_t last_detect_time_us;
    uint64_t last_recover_time_us;
    uint32_t detect_events;
    uint32_t recover_events;
} aegis_metrics_t;

#endif /* AEGISMEM_TYPES_H */
