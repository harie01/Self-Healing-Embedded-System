#include "aegismem_ecc.h"

uint32_t aegis_crc32c(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFU;
    if (data == NULL && len > 0U) {
        return 0U;
    }
    for (size_t i = 0U; i < len; ++i) {
        crc ^= (uint32_t)data[i];
        for (unsigned int bit = 0U; bit < 8U; ++bit) {
            if ((crc & 1U) != 0U) {
                crc = (crc >> 1U) ^ 0x82F63B78U;
            } else {
                crc >>= 1U;
            }
        }
    }
    return ~crc;
}

/*
 * Standard Hamming(72,64) SECDED layout:
 * Codeword positions 1..71:
 *   Power-of-two positions (1, 2, 4, 8, 16, 32, 64) store parity bits p0..p6 (ecc bits 0..6).
 *   Remaining 64 positions store data bits 0..63 in order.
 * Position 0 (ecc bit 7) stores overall even parity across all 71 bits (positions 1..71).
 */
static uint8_t is_power_of_two(unsigned int x) {
    return (x != 0U) && ((x & (x - 1U)) == 0U);
}

static unsigned int data_bit_to_pos(unsigned int data_bit) {
    /* Map data_bit [0..63] to Hamming position [3..71] skipping powers of 2 */
    unsigned int pos = 1U;
    unsigned int seen = 0U;
    while (pos <= 71U) {
        if (!is_power_of_two(pos)) {
            if (seen == data_bit) {
                return pos;
            }
            seen++;
        }
        pos++;
    }
    return 0U;
}

static int pos_to_data_bit(unsigned int target_pos) {
    if (target_pos < 1U || target_pos > 71U || is_power_of_two(target_pos)) {
        return -1;
    }
    unsigned int seen = 0U;
    for (unsigned int pos = 1U; pos <= 71U; ++pos) {
        if (!is_power_of_two(pos)) {
            if (pos == target_pos) {
                return (int)seen;
            }
            seen++;
        }
    }
    return -1;
}

static uint8_t popcount64_parity(uint64_t x) {
    x ^= x >> 32U;
    x ^= x >> 16U;
    x ^= x >> 8U;
    x ^= x >> 4U;
    x ^= x >> 2U;
    x ^= x >> 1U;
    return (uint8_t)(x & 1U);
}

static uint8_t popcount8_parity(uint8_t x) {
    x ^= (uint8_t)(x >> 4U);
    x ^= (uint8_t)(x >> 2U);
    x ^= (uint8_t)(x >> 1U);
    return (uint8_t)(x & 1U);
}

uint8_t aegis_hamming7264_encode(uint64_t data) {
    uint8_t p = 0U;
    for (unsigned int d = 0U; d < 64U; ++d) {
        if (((data >> d) & 1ULL) != 0ULL) {
            unsigned int pos = data_bit_to_pos(d);
            for (unsigned int k = 0U; k < 7U; ++k) {
                if ((pos & (1U << k)) != 0U) {
                    p ^= (uint8_t)(1U << k);
                }
            }
        }
    }
    uint8_t overall = (uint8_t)(popcount64_parity(data) ^ popcount8_parity(p));
    return (uint8_t)(p | (uint8_t)(overall << 7U));
}

aegis_ecc_status_t aegis_hamming7264_decode(uint64_t *data, uint8_t *ecc) {
    if (data == NULL || ecc == NULL) {
        return ECC_UNCORRECTABLE_DOUBLE;
    }

    uint64_t dval = *data;
    uint8_t eval = *ecc;
    uint8_t recv_p = (uint8_t)(eval & 0x7FU);
    uint8_t recv_overall = (uint8_t)((eval >> 7U) & 1U);

    uint8_t calc_p = 0U;
    for (unsigned int d = 0U; d < 64U; ++d) {
        if (((dval >> d) & 1ULL) != 0ULL) {
            unsigned int pos = data_bit_to_pos(d);
            for (unsigned int k = 0U; k < 7U; ++k) {
                if ((pos & (1U << k)) != 0U) {
                    calc_p ^= (uint8_t)(1U << k);
                }
            }
        }
    }

    uint8_t syndrome = (uint8_t)(calc_p ^ recv_p);
    uint8_t overall_parity = (uint8_t)(popcount64_parity(dval) ^ popcount8_parity(recv_p) ^ recv_overall);

    if (syndrome == 0U && overall_parity == 0U) {
        return ECC_OK;
    }

    if (syndrome == 0U && overall_parity == 1U) {
        /* Single-bit error in the overall parity bit itself (bit 7 of ecc) */
        *ecc = (uint8_t)(eval ^ 0x80U);
        return ECC_CORRECTED_SINGLE;
    }

    if (syndrome != 0U && overall_parity == 1U) {
        /* Single-bit error at position = syndrome (1..71) */
        if (syndrome > 71U) {
            return ECC_UNCORRECTABLE_DOUBLE;
        }
        if (is_power_of_two(syndrome)) {
            unsigned int p_idx = 0U;
            unsigned int tmp = syndrome;
            while (tmp > 1U) {
                tmp >>= 1U;
                p_idx++;
            }
            *ecc = (uint8_t)(eval ^ (uint8_t)(1U << p_idx));
            return ECC_CORRECTED_SINGLE;
        } else {
            int d_idx = pos_to_data_bit(syndrome);
            if (d_idx < 0 || d_idx >= 64) {
                return ECC_UNCORRECTABLE_DOUBLE;
            }
            *data = dval ^ (1ULL << (unsigned int)d_idx);
            return ECC_CORRECTED_SINGLE;
        }
    }

    /* syndrome != 0 && overall_parity == 0 -> Double-bit (even number >= 2) error */
    return ECC_UNCORRECTABLE_DOUBLE;
}
