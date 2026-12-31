#ifndef AEGISMEM_ENGINE_H
#define AEGISMEM_ENGINE_H

#include "aegismem_types.h"
#include "aegismem_storage.h"
#ifndef AEGIS_TARGET_NO_SIM
#include "aegismem_hal.h"
#endif

#define AEGIS_FAULT_LEDGER_CAPACITY 8U
#define AEGIS_RECORD_BYTES (AEGIS_BLOCK_WORDS * 8U)
enum { AEGIS_EVIDENCE_ECC_CORRECTED=0x01U, AEGIS_EVIDENCE_BLOCK_CRC_MATCH=0x02U, AEGIS_EVIDENCE_TASK_CRC_MATCH=0x04U, AEGIS_EVIDENCE_BACKUP_VERIFIED=0x08U, AEGIS_EVIDENCE_REPLACEMENT_READBACK=0x10U, AEGIS_EVIDENCE_PERSISTED_SUSPECT=0x20U, AEGIS_EVIDENCE_READ_INSTABILITY=0x40U, AEGIS_EVIDENCE_ECRG_GATE=0x80U };
typedef enum { AEGIS_CONFIDENCE_OBSERVED=1U, AEGIS_CONFIDENCE_CORROBORATED=2U } aegis_fault_confidence_t;

/* Evidence-Convergent Recovery Gate (ECRG): fail-closed authorization policy. */
typedef enum {
    AEGIS_ECRG_DEFER = 0U,                  /* evidence incomplete or storage/journal path unhealthy */
    AEGIS_ECRG_REJECT = 1U,                 /* contradictory/insufficient basis for destructive recovery */
    AEGIS_ECRG_AUTHORIZE_RELOCATION = 2U,   /* authorize quarantine/remap from a verified source */
    AEGIS_ECRG_AUTHORIZE_BACKUP_REPAIR = 3U /* authorize backup refresh from independently verified active data */
} aegis_ecrg_decision_t;
typedef struct {
    bool stable_fault;          /* identical raw samples across temporal corroboration */
    bool secded_uncorrectable;  /* independent ECC classifier */
    bool task_crc_mismatch;     /* independent payload-integrity classifier */
    bool persistent_suspect;    /* corrected faults persisted to the configured threshold */
    bool persisted_quarantine;  /* previously committed suspect/dead state */
    bool backup_verified;       /* backup independently read and ECC/CRC validated */
    bool active_payload_verified; /* active payload passed ECC correction and task CRC */
    bool backup_integrity_fault;  /* backup failed ECC/CRC or stable-read validation */
    bool backup_repair_requested; /* action is backup refresh, not active-block retirement */
    bool transport_healthy;     /* no timeout/bus error during evidence collection */
    bool journal_quorum;        /* read-only 2-of-3 metadata quorum preflight */
} aegis_ecrg_evidence_t;
aegis_ecrg_decision_t aegis_ecrg_evaluate(const aegis_ecrg_evidence_t *evidence);
typedef enum {
    AEGIS_EVENT_CORRECTABLE_SINGLE_BIT = 1U,
    AEGIS_EVENT_STORAGE_INTEGRITY = 2U,
    AEGIS_EVENT_SUSPECT_RECOVERY_RESUMED = 3U,
    AEGIS_EVENT_BACKUP_INVALID = 4U,
    AEGIS_EVENT_READ_INSTABILITY = 5U,
    AEGIS_EVENT_ECRG_DEFERRED = 6U,
    AEGIS_EVENT_ECRG_REJECTED = 7U,
    AEGIS_EVENT_ECRG_RELOCATION_AUTHORIZED = 8U,
    AEGIS_EVENT_ECRG_BACKUP_REPAIR_AUTHORIZED = 9U
} aegis_fault_event_type_t;

enum {
    AEGIS_ECRG_TRACE_STABLE = 1U << 0,
    AEGIS_ECRG_TRACE_SECDED_UNCORRECTABLE = 1U << 1,
    AEGIS_ECRG_TRACE_TASK_CRC_MISMATCH = 1U << 2,
    AEGIS_ECRG_TRACE_PERSISTENT_SUSPECT = 1U << 3,
    AEGIS_ECRG_TRACE_PERSISTED_QUARANTINE = 1U << 4,
    AEGIS_ECRG_TRACE_BACKUP_VERIFIED = 1U << 5,
    AEGIS_ECRG_TRACE_ACTIVE_VERIFIED = 1U << 6,
    AEGIS_ECRG_TRACE_BACKUP_FAULT = 1U << 7,
    AEGIS_ECRG_TRACE_TRANSPORT_HEALTHY = 1U << 8,
    AEGIS_ECRG_TRACE_JOURNAL_QUORUM = 1U << 9
};
typedef enum { AEGIS_FAULT_OUTCOME_PENDING=0U, AEGIS_FAULT_OUTCOME_RECOVERED=1U, AEGIS_FAULT_OUTCOME_FAILED=2U } aegis_fault_outcome_t;
typedef struct {
    uint32_t sequence;
    uint32_t timestamp_ms;
    uint8_t fault_type, task_id, block_id, evidence, confidence, outcome;
    uint16_t gate_evidence_mask; /* packed ECRG predicates; zero for non-ECRG events */
} aegis_fault_event_t;
typedef struct {
    aegis_engine_mode_t mode;
    aegis_storage_t     storage; /* Backend-neutral storage interface (Package A) */
    aegis_fault_map_t   map;
    aegis_metrics_t     metrics;
    uint8_t             last_fault_block;
    uint8_t             last_fault_type;
    uint16_t            telemetry_seq;
    uint8_t             background_scrub_cursor;
    uint32_t            golden_ref_crc;
#ifndef AEGIS_TARGET_NO_SIM
    aegis_fault_event_t fault_ledger[AEGIS_FAULT_LEDGER_CAPACITY];
    uint32_t            fault_ledger_sequence;
    uint8_t             fault_ledger_head;
    uint8_t             fault_ledger_count;
#endif
#ifndef AEGIS_TARGET_NO_SIM
    aegis_sim_hal_t     hal; /* Embedded storage for legacy host single-instance API only. */
    aegis_sim_hal_t    *hal_ref;
    uint64_t            task_ref_images[AEGIS_MAX_TASKS][AEGIS_BLOCK_WORDS];
    uint32_t            task_ref_crc[AEGIS_MAX_TASKS];
    uint64_t            golden_ref_image[AEGIS_BLOCK_WORDS];
#endif
} aegis_engine_t;

/* Backend-neutral target & host APIs (Package A) */
aegis_err_t aegis_engine_cold_boot_storage(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                           const aegis_storage_t *storage, uint32_t golden_ref_crc);
aegis_err_t aegis_engine_factory_init_storage(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                              const aegis_storage_t *storage);
aegis_err_t aegis_engine_boot_recover(aegis_engine_t *eng);
/* Fixed-size application record API. Writes use a verified spare-backed two-copy commit. */
aegis_err_t aegis_engine_read_record(aegis_engine_t *eng, uint8_t task_id,
                                     uint8_t out_record[AEGIS_RECORD_BYTES]);
aegis_err_t aegis_engine_write_record(aegis_engine_t *eng, uint8_t task_id,
                                      const uint8_t record[AEGIS_RECORD_BYTES]);
uint32_t aegis_engine_default_golden_crc(void);
aegis_err_t aegis_engine_check_invariants(const aegis_engine_t *eng);
const aegis_fault_event_t *aegis_engine_fault_event_get(const aegis_engine_t *eng, uint8_t newest_index);
aegis_err_t aegis_engine_tick(aegis_engine_t *eng, aegis_telemetry_pkt_t *out_pkt);

#ifndef AEGIS_TARGET_NO_SIM
/* Legacy simulator APIs preserved verbatim for existing host tests & experiments */
aegis_err_t aegis_engine_init(aegis_engine_t *eng, aegis_engine_mode_t mode, uint32_t block_endurance);
aegis_err_t aegis_engine_factory_init_with_hal(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                               aegis_sim_hal_t *persistent_hal, uint32_t block_endurance);
aegis_err_t aegis_engine_cold_boot(aegis_engine_t *eng, aegis_engine_mode_t mode,
                                   aegis_sim_hal_t *persistent_hal);
#endif

/* Encode & verify compact 20-byte binary delta-telemetry packet */
aegis_err_t aegis_encode_telemetry(aegis_engine_t *eng, aegis_telemetry_pkt_t *out_pkt);
bool        aegis_verify_telemetry(const aegis_telemetry_pkt_t *pkt);

/* Helper queries */
uint8_t aegis_count_blocks_in_state(const aegis_engine_t *eng, aegis_block_state_t state);
bool    aegis_is_telemetry_alive(const aegis_engine_t *eng);

#endif /* AEGISMEM_ENGINE_H */
