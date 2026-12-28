#ifndef AEGIS_BOOT_STATE_H
#define AEGIS_BOOT_STATE_H

/*
 * Priority 4: Power-loss-safe A/B boot-state & rollback policy machine.
 *
 * Separation of concerns:
 *   - Golden Core (.golden_core) : 80-byte CRC-checked integrity anchor (NOT an executable bootloader).
 *   - This module (aegismem_boot): dual-slot boot metadata, version/rollback policy, trial-boot
 *                                  attempt counter, image confirmation, and recovery-entry decision.
 *   - Recovery engine (c_core/)  : application-data fault detection, quarantine, and relocation.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define AEGIS_BOOT_MAGIC          0x424F4F54U /* "BOOT" */
#define AEGIS_BOOT_VERSION        1U
#define AEGIS_BOOT_MAX_ATTEMPTS   3U
#define AEGIS_BOOT_WIRE_BYTES     32U

typedef enum {
    BOOT_SLOT_A = 0,
    BOOT_SLOT_B = 1
} aegis_boot_slot_t;

typedef enum {
    BOOT_DECISION_RUN_SLOT_A = 0,
    BOOT_DECISION_RUN_SLOT_B = 1,
    BOOT_DECISION_ROLLBACK_A = 2,
    BOOT_DECISION_ROLLBACK_B = 3,
    BOOT_DECISION_ENTER_RECOVERY = 4
} aegis_boot_decision_t;

typedef struct {
    uint32_t magic;
    uint16_t format_version;
    uint16_t seq_num;
    uint8_t  active_slot;       /* BOOT_SLOT_A or BOOT_SLOT_B */
    uint8_t  confirmed;         /* 1 = confirmed healthy, 0 = trial boot */
    uint8_t  attempts_used;     /* incremented on each unconfirmed boot */
    uint8_t  rollback_allowed;  /* 1 = fallback slot is valid */
    uint32_t slot_a_version;
    uint32_t slot_b_version;
    uint32_t slot_a_crc32c;
    uint32_t slot_b_crc32c;
    uint32_t header_crc32c;
} aegis_boot_meta_t;

void aegis_boot_meta_init(aegis_boot_meta_t *meta, uint32_t ver_a, uint32_t crc_a);
bool aegis_boot_encode_wire(const aegis_boot_meta_t *meta, uint8_t out_wire[AEGIS_BOOT_WIRE_BYTES]);
bool aegis_boot_decode_wire(const uint8_t in_wire[AEGIS_BOOT_WIRE_BYTES], aegis_boot_meta_t *out_meta);
bool aegis_boot_select_newest(const uint8_t slot0[AEGIS_BOOT_WIRE_BYTES],
                              const uint8_t slot1[AEGIS_BOOT_WIRE_BYTES],
                              aegis_boot_meta_t *out_meta);

bool aegis_boot_stage_update(aegis_boot_meta_t *meta, uint32_t new_version, uint32_t new_crc32c);
aegis_boot_decision_t aegis_boot_step(aegis_boot_meta_t *meta, bool active_img_crc_ok, bool fallback_img_crc_ok);
void aegis_boot_confirm(aegis_boot_meta_t *meta);

#endif /* AEGIS_BOOT_STATE_H */
