#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "aegismem_phys_layout.h"
#include "aegismem_storage.h"

static void dummy_wdi(void *ctx) {
    uint32_t *count = (uint32_t *)ctx;
    (*count)++;
}

static void test_fram_stride_matches_current_journal_geometry(void) {
    assert(AEGIS_PHYS_FRAM_STRIDE == AEGIS_JOURNAL_WIRE_BYTES);
    assert((size_t)AEGIS_PHYS_FRAM_STRIDE * AEGIS_FRAM_SLOTS <= AEGIS_PHYS_FRAM_BYTES);
    printf("  [PASS] test_fram_stride_matches_current_journal_geometry\n");
}

static void test_page_and_sector_rules(void) {
    aegis_phys_nvm_t nvm;
    uint8_t buf[16];
    uint8_t ff_buf[16];

    aegis_phys_nvm_init(&nvm);
    memset(buf, 0xAA, sizeof(buf));
    memset(ff_buf, 0xFF, sizeof(ff_buf));

    /* Cross-page program must be rejected */
    assert(aegis_phys_nor_program_page(&nvm, 4096U + 250U, buf, 16U) == PHYS_ERR_PAGE_BOUNDARY);

    /* Unaligned sector erase must be rejected */
    assert(aegis_phys_nor_erase_sector(&nvm, 4096U + 256U) == PHYS_ERR_SECTOR_ALIGN);

    /* Golden Core (sector 0) locked by default */
    assert(aegis_phys_nor_erase_sector(&nvm, 0U) == PHYS_ERR_GOLDEN_PROTECTED);
    assert(aegis_phys_nor_program_page(&nvm, 0U, buf, 16U) == PHYS_ERR_GOLDEN_PROTECTED);

    /* NOR 1 -> 0 succeeds; subsequent 0 -> 1 without erase must fail */
    assert(aegis_phys_nor_program_page(&nvm, 4096U, buf, 16U) == PHYS_OK);
    assert(aegis_phys_nor_program_page(&nvm, 4096U, ff_buf, 16U) == PHYS_ERR_ZERO_TO_ONE);

    /* Erase restores all 1s and permits programming again */
    assert(aegis_phys_nor_erase_sector(&nvm, 4096U) == PHYS_OK);
    assert(aegis_phys_nor_program_page(&nvm, 4096U, ff_buf, 16U) == PHYS_OK);

    printf("  [PASS] test_page_and_sector_rules\n");
}

static void test_golden_provision_and_watchdog(void) {
    aegis_phys_nvm_t nvm;
    uint8_t payload[AEGIS_BLOCK_PAYLOAD_BYTES];
    uint8_t readback[AEGIS_BLOCK_PAYLOAD_BYTES];
    uint32_t crc_w = 0U, crc_r = 0U;
    uint32_t wdi_calls = 0U;
    size_t i;

    aegis_phys_nvm_init(&nvm);
    aegis_phys_nvm_set_watchdog_cb(&nvm, dummy_wdi, &wdi_calls);
    for (i = 0U; i < sizeof(payload); i++) {
        payload[i] = (uint8_t)(i ^ 0x5AU);
    }

    nvm.golden_locked = false;
    assert(aegis_phys_write_record(&nvm, 0U, payload, &crc_w) == PHYS_OK);
    nvm.golden_locked = true;
    assert(wdi_calls == 1U);

    assert(aegis_phys_verify_record(&nvm, 0U, readback, &crc_r) == PHYS_OK);
    assert(crc_w == crc_r);
    assert(memcmp(payload, readback, sizeof(payload)) == 0);

    /* Locked again: overwrite fails */
    assert(aegis_phys_write_record(&nvm, 0U, payload, &crc_w) == PHYS_ERR_GOLDEN_PROTECTED);

    printf("  [PASS] test_golden_provision_and_watchdog\n");
}

static void test_relocation_power_cut_preserves_source(void) {
    uint8_t payload[AEGIS_BLOCK_PAYLOAD_BYTES];
    uint8_t readback[AEGIS_BLOCK_PAYLOAD_BYTES];
    uint32_t crc_orig = 0U, crc_chk = 0U;
    int32_t cut;
    size_t i;

    for (i = 0U; i < sizeof(payload); i++) {
        payload[i] = (uint8_t)(i * 3U + 7U);
    }

    /* Inject power cut at every step (erase, page0 write, page1 CRC write) */
    for (cut = 1; cut <= 3; cut++) {
        aegis_phys_nvm_t nvm;
        aegis_phys_nvm_init(&nvm);
        assert(aegis_phys_write_record(&nvm, 2U, payload, &crc_orig) == PHYS_OK);

        aegis_phys_nvm_arm_power_cut(&nvm, cut);
        assert(aegis_phys_relocate_record(&nvm, 2U, 3U) == PHYS_ERR_POWER_CUT);

        /* Source sector 2 MUST remain intact and CRC-valid */
        assert(aegis_phys_verify_record(&nvm, 2U, readback, &crc_chk) == PHYS_OK);
        assert(crc_chk == crc_orig);
        assert(memcmp(payload, readback, sizeof(payload)) == 0);

        /* Destination sector 3 MUST fail CRC verification (never silently accepted) */
        assert(aegis_phys_verify_record(&nvm, 3U, NULL, NULL) == PHYS_ERR_CRC_MISMATCH);

        /* Retry without power cut succeeds cleanly */
        assert(aegis_phys_relocate_record(&nvm, 2U, 3U) == PHYS_OK);
        assert(aegis_phys_verify_record(&nvm, 3U, readback, &crc_chk) == PHYS_OK);
        assert(crc_chk == crc_orig);
    }

    printf("  [PASS] test_relocation_power_cut_preserves_source\n");
}

static void test_fram_bounds(void) {
    aegis_phys_nvm_t nvm;
    uint8_t d[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    uint8_t out[8] = { 0 };

    aegis_phys_nvm_init(&nvm);
    assert(aegis_phys_fram_write(&nvm, 8190U, d, 8U) == PHYS_ERR_RANGE);
    assert(aegis_phys_fram_read(&nvm, 8192U, out, 1U) == PHYS_ERR_RANGE);
    assert(aegis_phys_fram_write(&nvm, 0x0200U, d, sizeof(d)) == PHYS_OK);
    assert(aegis_phys_fram_read(&nvm, 0x0200U, out, sizeof(out)) == PHYS_OK);
    assert(memcmp(d, out, sizeof(d)) == 0);

    printf("  [PASS] test_fram_bounds\n");
}

int main(void) {
    printf("=== AegisMem Physical Memory Geometry & Power-Cut Tests (E-02 / S-03) ===\n");
    test_fram_stride_matches_current_journal_geometry();
    test_page_and_sector_rules();
    test_golden_provision_and_watchdog();
    test_relocation_power_cut_preserves_source();
    test_fram_bounds();
    printf("Summary: 5 passed, 0 failed\n");
    return 0;
}
