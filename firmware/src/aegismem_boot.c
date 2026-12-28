#include "aegismem_boot.h"
#include "aegismem_ecc.h"
#include <string.h>

static void put_le16(uint8_t *d, uint16_t v) {
    d[0] = (uint8_t)(v & 0xFFU);
    d[1] = (uint8_t)((v >> 8U) & 0xFFU);
}

static uint16_t get_le16(const uint8_t *s) {
    return (uint16_t)((uint16_t)s[0] | (uint16_t)((uint16_t)s[1] << 8U));
}

static void put_le32(uint8_t *d, uint32_t v) {
    d[0] = (uint8_t)(v & 0xFFU);
    d[1] = (uint8_t)((v >> 8U) & 0xFFU);
    d[2] = (uint8_t)((v >> 16U) & 0xFFU);
    d[3] = (uint8_t)((v >> 24U) & 0xFFU);
}

static uint32_t get_le32(const uint8_t *s) {
    return ((uint32_t)s[0]) | ((uint32_t)s[1] << 8U) | ((uint32_t)s[2] << 16U) | ((uint32_t)s[3] << 24U);
}

void aegis_boot_meta_init(aegis_boot_meta_t *meta, uint32_t ver_a, uint32_t crc_a) {
    if (!meta) {
        return;
    }
    memset(meta, 0, sizeof(*meta));
    meta->magic = AEGIS_BOOT_MAGIC;
    meta->format_version = AEGIS_BOOT_VERSION;
    meta->seq_num = 1U;
    meta->active_slot = (uint8_t)BOOT_SLOT_A;
    meta->confirmed = 1U;
    meta->attempts_used = 0U;
    meta->rollback_allowed = 0U;
    meta->slot_a_version = ver_a;
    meta->slot_a_crc32c = crc_a;
}

bool aegis_boot_encode_wire(const aegis_boot_meta_t *meta, uint8_t out_wire[AEGIS_BOOT_WIRE_BYTES]) {
    uint32_t crc;
    if (!meta || !out_wire) {
        return false;
    }
    if (meta->magic != AEGIS_BOOT_MAGIC || meta->format_version != AEGIS_BOOT_VERSION ||
        meta->active_slot > (uint8_t)BOOT_SLOT_B) {
        return false;
    }
    memset(out_wire, 0, AEGIS_BOOT_WIRE_BYTES);
    put_le32(&out_wire[0], meta->magic);
    put_le16(&out_wire[4], meta->format_version);
    put_le16(&out_wire[6], meta->seq_num);
    out_wire[8] = meta->active_slot;
    out_wire[9] = meta->confirmed;
    out_wire[10] = meta->attempts_used;
    out_wire[11] = meta->rollback_allowed;
    put_le32(&out_wire[12], meta->slot_a_version);
    put_le32(&out_wire[16], meta->slot_b_version);
    put_le32(&out_wire[20], meta->slot_a_crc32c);
    put_le32(&out_wire[24], meta->slot_b_crc32c);
    crc = aegis_crc32c(out_wire, 28U);
    put_le32(&out_wire[28], crc);
    return true;
}

bool aegis_boot_decode_wire(const uint8_t in_wire[AEGIS_BOOT_WIRE_BYTES], aegis_boot_meta_t *out_meta) {
    uint32_t stored_crc;
    if (!in_wire || !out_meta) {
        return false;
    }
    stored_crc = get_le32(&in_wire[28]);
    if (aegis_crc32c(in_wire, 28U) != stored_crc) {
        return false;
    }
    if (get_le32(&in_wire[0]) != AEGIS_BOOT_MAGIC ||
        get_le16(&in_wire[4]) != AEGIS_BOOT_VERSION ||
        in_wire[8] > (uint8_t)BOOT_SLOT_B ||
        in_wire[9] > 1U || in_wire[11] > 1U) {
        return false;
    }
    out_meta->magic = AEGIS_BOOT_MAGIC;
    out_meta->format_version = AEGIS_BOOT_VERSION;
    out_meta->seq_num = get_le16(&in_wire[6]);
    out_meta->active_slot = in_wire[8];
    out_meta->confirmed = in_wire[9];
    out_meta->attempts_used = in_wire[10];
    out_meta->rollback_allowed = in_wire[11];
    out_meta->slot_a_version = get_le32(&in_wire[12]);
    out_meta->slot_b_version = get_le32(&in_wire[16]);
    out_meta->slot_a_crc32c = get_le32(&in_wire[20]);
    out_meta->slot_b_crc32c = get_le32(&in_wire[24]);
    out_meta->header_crc32c = stored_crc;
    return true;
}

bool aegis_boot_select_newest(const uint8_t slot0[AEGIS_BOOT_WIRE_BYTES],
                              const uint8_t slot1[AEGIS_BOOT_WIRE_BYTES],
                              aegis_boot_meta_t *out_meta) {
    aegis_boot_meta_t m0, m1;
    bool v0 = aegis_boot_decode_wire(slot0, &m0);
    bool v1 = aegis_boot_decode_wire(slot1, &m1);
    if (!v0 && !v1) {
        return false;
    }
    if (v0 && !v1) {
        *out_meta = m0;
        return true;
    }
    if (!v0 && v1) {
        *out_meta = m1;
        return true;
    }
    *out_meta = ((int16_t)(m1.seq_num - m0.seq_num) > 0) ? m1 : m0;
    return true;
}

bool aegis_boot_stage_update(aegis_boot_meta_t *meta, uint32_t new_version, uint32_t new_crc32c) {
    uint32_t current_ver;
    if (!meta) {
        return false;
    }
    current_ver = (meta->active_slot == (uint8_t)BOOT_SLOT_A) ? meta->slot_a_version : meta->slot_b_version;
    /* Strict anti-rollback: reject downgrades or same-version staged updates */
    if (new_version <= current_ver) {
        return false;
    }
    if (meta->active_slot == (uint8_t)BOOT_SLOT_A) {
        meta->slot_b_version = new_version;
        meta->slot_b_crc32c = new_crc32c;
        meta->active_slot = (uint8_t)BOOT_SLOT_B;
    } else {
        meta->slot_a_version = new_version;
        meta->slot_a_crc32c = new_crc32c;
        meta->active_slot = (uint8_t)BOOT_SLOT_A;
    }
    meta->confirmed = 0U;
    meta->attempts_used = 0U;
    meta->rollback_allowed = 1U;
    meta->seq_num++;
    return true;
}

aegis_boot_decision_t aegis_boot_step(aegis_boot_meta_t *meta, bool active_img_crc_ok, bool fallback_img_crc_ok) {
    if (!meta) {
        return BOOT_DECISION_ENTER_RECOVERY;
    }
    if (!active_img_crc_ok || (!meta->confirmed && meta->attempts_used >= AEGIS_BOOT_MAX_ATTEMPTS)) {
        if (meta->rollback_allowed && fallback_img_crc_ok) {
            bool was_a = (meta->active_slot == (uint8_t)BOOT_SLOT_A);
            meta->active_slot = (uint8_t)(was_a ? BOOT_SLOT_B : BOOT_SLOT_A);
            meta->confirmed = 1U;
            meta->attempts_used = 0U;
            meta->rollback_allowed = 0U;
            meta->seq_num++;
            return was_a ? BOOT_DECISION_ROLLBACK_B : BOOT_DECISION_ROLLBACK_A;
        }
        return BOOT_DECISION_ENTER_RECOVERY;
    }
    if (!meta->confirmed) {
        meta->attempts_used++;
        meta->seq_num++;
    }
    return (meta->active_slot == (uint8_t)BOOT_SLOT_A) ? BOOT_DECISION_RUN_SLOT_A : BOOT_DECISION_RUN_SLOT_B;
}

void aegis_boot_confirm(aegis_boot_meta_t *meta) {
    if (!meta) {
        return;
    }
    meta->confirmed = 1U;
    meta->attempts_used = 0U;
    meta->seq_num++;
}
