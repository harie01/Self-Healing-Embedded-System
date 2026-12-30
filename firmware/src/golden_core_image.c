#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "aegismem_ecc.h"

/*
 * Gate 1 / Package F: Linker-reserved Golden Core reference anchor (80 bytes).
 *
 * IMPORTANT:
 *   - On Rev A this section (0x0803C000..0x0803C04F) is LINKER-RESERVED,
 *     NOT hardware-immutable (STM32 Flash WRP option bytes are not programmed).
 *   - This 80-byte blob is currently a reference header + 64-byte test payload,
 *     NOT a complete executable recovery bootloader. See docs/golden-core-spec.md.
 */

#define GOLDEN_CORE_MAGIC       0x474F4C44U /* "GOLD" */
#define GOLDEN_CORE_VERSION     1U
#define GOLDEN_CORE_PAYLOAD_LEN 64U
#define GOLDEN_CORE_PAYLOAD_CRC 0x35B23603U /* Verified RFC 3720 CRC32C over 64-byte payload */

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t payload_len;
    uint8_t  payload[GOLDEN_CORE_PAYLOAD_LEN];
    uint32_t crc32c;
} aegis_golden_core_img_t;

#if defined(__arm__) || defined(__thumb__)
__attribute__((section(".golden_core"), used))
#endif
const aegis_golden_core_img_t g_aegis_golden_core = {
    .magic = GOLDEN_CORE_MAGIC,
    .version = GOLDEN_CORE_VERSION,
    .payload_len = GOLDEN_CORE_PAYLOAD_LEN,
    .payload = {
        0xAE, 0x61, 0x5E, 0x02, 0x01, 0x00, 0x00, 0x00,
        'A', 'E', 'G', 'I', 'S', 'M', 'E', 'M',
        '-', 'G', 'O', 'L', 'D', 'E', 'N', '-',
        'C', 'O', 'R', 'E', '-', 'V', '1', 0x00,
        0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80,
        0x90, 0xA0, 0xB0, 0xC0, 0xD0, 0xE0, 0xF0, 0x0F,
        0x55, 0xAA, 0x55, 0xAA, 0x33, 0xCC, 0x33, 0xCC,
        0xDE, 0xAD, 0xBE, 0xEF, 0xCA, 0xFE, 0xBA, 0xBE
    },
    .crc32c = GOLDEN_CORE_PAYLOAD_CRC
};

uint32_t aegis_golden_core_compute_crc(void) {
    return aegis_crc32c(g_aegis_golden_core.payload, g_aegis_golden_core.payload_len);
}

bool aegis_golden_core_header_valid(void) {
    /* The header is a flash-resident trust anchor. Volatile loads prevent the
     * compiler from constant-folding this check to true and deleting the guard. */
    const volatile aegis_golden_core_img_t *image = &g_aegis_golden_core;
    return (image->magic == GOLDEN_CORE_MAGIC &&
            image->version == GOLDEN_CORE_VERSION &&
            image->payload_len == GOLDEN_CORE_PAYLOAD_LEN);
}

bool aegis_golden_core_verify_crc(void) {
    if (!aegis_golden_core_header_valid()) {
        return false;
    }
    return aegis_golden_core_compute_crc() == g_aegis_golden_core.crc32c;
}
