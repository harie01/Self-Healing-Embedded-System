#ifndef AEGIS_DEVICE_PROFILES_H
#define AEGIS_DEVICE_PROFILES_H

/*
 * Priority 3: Hardware-independent memory & supervisor device profiles.
 * Every field is derived from manufacturer primary datasheets (no guessed limits).
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef enum {
    MEM_KIND_SPI_NOR = 1,
    MEM_KIND_SPI_FRAM = 2,
    MEM_KIND_I2C_FRAM = 3
} aegis_mem_kind_t;

typedef struct {
    const char *manufacturer;
    const char *mpn;
    const char *lifecycle;      /* "active" or "nrnd" */
    aegis_mem_kind_t kind;
    uint32_t capacity_bytes;
    uint32_t page_size_bytes;   /* 0 for byte-writable FRAM */
    uint32_t erase_sector_bytes;/* 0 for FRAM (no erase required) */
    uint32_t max_spi_hz;
    uint8_t  spi_modes_mask;    /* bit 0 = Mode 0, bit 3 = Mode 3 */
    uint8_t  id_len;            /* 3 for JEDEC NOR, 4 for FRAM RDID */
    uint8_t  id_bytes[4];
    uint32_t t_pp_max_us;       /* Max page program time (0 for FRAM) */
    uint32_t t_se_max_ms;       /* Max sector erase time (0 for FRAM) */
    uint32_t min_vdd_mv;
    uint32_t max_vdd_mv;
    const char *endurance_note;
    bool approved_for_default;
} aegis_mem_profile_t;

typedef struct {
    const char *manufacturer;
    const char *mpn;
    bool open_drain_reset;      /* true = TPS3828 (safe on shared Nucleo NRST), false = TPS3823 */
    uint32_t vth_min_mv;
    uint32_t vth_nom_mv;
    uint32_t vth_max_mv;
    uint32_t vdd_hysteresis_mv;
    uint32_t reset_delay_min_ms;
    uint32_t reset_delay_nom_ms;
    uint32_t reset_delay_max_ms;
    uint32_t wdi_timeout_min_ms;
    uint32_t wdi_timeout_nom_ms;
    uint32_t wdi_timeout_max_ms;
    bool floating_wdi_inhibits_reset;
} aegis_supervisor_profile_t;

const aegis_mem_profile_t *aegis_find_nor_profile_by_id(const uint8_t jedec_id[3]);
const aegis_mem_profile_t *aegis_find_fram_profile_by_id(const uint8_t rdid[4]);
const aegis_mem_profile_t *aegis_find_i2c_fram_profile(const char *mpn);
size_t aegis_get_mem_profile_count(void);
const aegis_mem_profile_t *aegis_get_mem_profile(size_t idx);
const aegis_supervisor_profile_t *aegis_get_supervisor_profile(bool open_drain);

#endif /* AEGIS_DEVICE_PROFILES_H */
