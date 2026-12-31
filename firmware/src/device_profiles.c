#include "device_profiles.h"
#include <string.h>

static const aegis_mem_profile_t g_mem_profiles[] = {
    {
        "Winbond", "W25Q16RVCNJM", "active",
        MEM_KIND_SPI_NOR, 2U * 1024U * 1024U, 256U, 4096U,
        133000000U, (1U << 0) | (1U << 3),
        3U, { 0xEFU, 0x70U, 0x15U, 0x00U },
        2000U, 240U, 2700U, 3600U,
        "min 100k P/E cycles; exact MPN has no listed automotive grade/longevity commitment",
        true
    },
    {
        "Winbond", "W25Q16JVSSIM", "active",
        MEM_KIND_SPI_NOR, 2U * 1024U * 1024U, 256U, 4096U,
        133000000U, (1U << 0) | (1U << 3),
        3U, { 0xEFU, 0x40U, 0x15U, 0x00U },
        3000U, 400U, 2700U, 3600U,
        "min 100k P/E cycles (DTR/IM variant; confirm reel suffix before enabling)",
        false
    },
    {
        "Winbond", "W25Q32JVSSIQ", "active",
        MEM_KIND_SPI_NOR, 4U * 1024U * 1024U, 256U, 4096U,
        133000000U, (1U << 0) | (1U << 3),
        3U, { 0xEFU, 0x40U, 0x16U, 0x00U },
        3000U, 400U, 2700U, 3600U,
        "min 100k P/E cycles (32-Mbit drop-in expansion variant)",
        true
    },
    {
        "RAMXEED", "MB85RS64TPNF-G-AME2", "active",
        MEM_KIND_SPI_FRAM, 8192U, 0U, 0U,
        10000000U, (1U << 0) | (1U << 3),
        4U, { 0x04U, 0x7FU, 0x23U, 0x03U },
        0U, 0U, 1800U, 3600U,
        "10^13 read/write cycles (DS501-00051-3v2-E)",
        true
    },
    {
        "Fujitsu/RAMXEED", "MB85RS64V", "nrnd",
        MEM_KIND_SPI_FRAM, 8192U, 0U, 0U,
        20000000U, (1U << 0) | (1U << 3),
        4U, { 0x04U, 0x7FU, 0x03U, 0x02U },
        0U, 0U, 3000U, 5500U,
        "10^12 read/write cycles (DS501-00015-5v0-E; legacy Rev A)",
        true
    },
    {
        "RAMXEED", "MB85RC64TA", "active",
        MEM_KIND_I2C_FRAM, 8192U, 0U, 0U,
        0U, 0U, 0U, { 0U, 0U, 0U, 0U },
        0U, 0U, 1800U, 3600U,
        "10^13 read/write cycles; I2C Fast-mode Plus up to 1 MHz, High-Speed up to 3.4 MHz; B2-M starts at 100 kHz",
        true
    }
};

static const aegis_supervisor_profile_t g_sup_tps3828 = {
    "Texas Instruments", "TPS3828-33DBVR", true,
    2860U, 2930U, 3000U, 30U,
    120U, 200U, 300U,
    900U, 1600U, 2500U, true
};

static const aegis_supervisor_profile_t g_sup_tps3823 = {
    "Texas Instruments", "TPS3823-33DBVR", false,
    2860U, 2930U, 3000U, 30U,
    120U, 200U, 300U,
    900U, 1600U, 2500U, true
};

size_t aegis_get_mem_profile_count(void) {
    return sizeof(g_mem_profiles) / sizeof(g_mem_profiles[0]);
}

const aegis_mem_profile_t *aegis_get_mem_profile(size_t idx) {
    if (idx >= aegis_get_mem_profile_count()) {
        return NULL;
    }
    return &g_mem_profiles[idx];
}

const aegis_mem_profile_t *aegis_find_nor_profile_by_id(const uint8_t jedec_id[3]) {
    size_t i;
    if (!jedec_id) {
        return NULL;
    }
    for (i = 0U; i < aegis_get_mem_profile_count(); i++) {
        const aegis_mem_profile_t *p = &g_mem_profiles[i];
        if (p->kind == MEM_KIND_SPI_NOR &&
            p->id_bytes[0] == jedec_id[0] &&
            p->id_bytes[1] == jedec_id[1] &&
            p->id_bytes[2] == jedec_id[2]) {
            return p;
        }
    }
    return NULL;
}

const aegis_mem_profile_t *aegis_find_fram_profile_by_id(const uint8_t rdid[4]) {
    size_t i;
    if (!rdid) {
        return NULL;
    }
    for (i = 0U; i < aegis_get_mem_profile_count(); i++) {
        const aegis_mem_profile_t *p = &g_mem_profiles[i];
        if (p->kind == MEM_KIND_SPI_FRAM &&
            p->id_bytes[0] == rdid[0] &&
            p->id_bytes[1] == rdid[1] &&
            p->id_bytes[2] == rdid[2] &&
            p->id_bytes[3] == rdid[3]) {
            return p;
        }
    }
    return NULL;
}

const aegis_supervisor_profile_t *aegis_get_supervisor_profile(bool open_drain) {
    return open_drain ? &g_sup_tps3828 : &g_sup_tps3823;
}

const aegis_mem_profile_t *aegis_find_i2c_fram_profile(const char *mpn) {
    if (mpn == NULL) return NULL;
    for (size_t i = 0U; i < aegis_get_mem_profile_count(); ++i) {
        const aegis_mem_profile_t *p = &g_mem_profiles[i];
        if (p->kind == MEM_KIND_I2C_FRAM && strcmp(p->mpn, mpn) == 0) return p;
    }
    return NULL;
}
