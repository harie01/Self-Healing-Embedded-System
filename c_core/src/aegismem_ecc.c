#include "aegismem_ecc.h"

uint32_t aegis_crc32c(const uint8_t *data, size_t len) {
    static const uint32_t table[16] = {
        0x00000000U, 0x105EC76FU, 0x20BD8EDEU, 0x30E349B1U,
        0x417B1DBCU, 0x5125DAD3U, 0x61C69362U, 0x7198540DU,
        0x82F63B78U, 0x92A8FC17U, 0xA24BB5A6U, 0xB21572C9U,
        0xC38D26C4U, 0xD3D3E1ABU, 0xE330A81AU, 0xF36E6F75U
    };
    uint32_t crc = 0xFFFFFFFFU;
    if (data == NULL && len > 0U) {
        return 0U;
    }
    for (size_t i = 0U; i < len; ++i) {
        crc ^= (uint32_t)data[i];
        crc = (crc >> 4U) ^ table[crc & 0x0FU];
        crc = (crc >> 4U) ^ table[crc & 0x0FU];
    }
    return ~crc;
}

/*
 * Hamming(72,64) parity masks. Bit d of each mask is set when data bit d
 * occupies a codeword position covered by the corresponding Hamming parity.
 * This replaces repeated data-bit-to-position scans with seven fixed masked
 * parity reductions; the wire format and SECDED semantics are unchanged.
 */
static const uint64_t g_hamming_parity_masks[7] = {
    UINT64_C(0xAB55555556AAAD5B), UINT64_C(0xCD9999999B33366D),
    UINT64_C(0xF1E1E1E1E3C3C78E), UINT64_C(0x01FE01FE03FC07F0),
    UINT64_C(0x01FFFE0003FFF800), UINT64_C(0x01FFFFFFFC000000),
    UINT64_C(0xFE00000000000000)
};

static uint8_t parity64(uint64_t x) {
    x ^= x >> 32U;
    x ^= x >> 16U;
    x ^= x >> 8U;
    x ^= x >> 4U;
    x ^= x >> 2U;
    x ^= x >> 1U;
    return (uint8_t)(x & 1U);
}

static uint8_t parity8(uint8_t x) {
    x ^= (uint8_t)(x >> 4U);
    x ^= (uint8_t)(x >> 2U);
    x ^= (uint8_t)(x >> 1U);
    return (uint8_t)(x & 1U);
}

static uint8_t hamming_parity(uint64_t data) {
    uint8_t parity = 0U;
    for (unsigned int bit = 0U; bit < 7U; ++bit) {
        parity |= (uint8_t)(parity64(data & g_hamming_parity_masks[bit]) << bit);
    }
    return parity;
}

static int syndrome_to_data_bit(uint8_t syndrome) {
    unsigned int parity_positions_before = 0U;
    if (syndrome < 1U || syndrome > 71U) {
        return -1;
    }
    for (unsigned int bit = 0U; bit < 7U; ++bit) {
        if ((1U << bit) < (unsigned int)syndrome) {
            parity_positions_before++;
        }
    }
    if ((syndrome & (uint8_t)(syndrome - 1U)) == 0U) {
        return -1;
    }
    return (int)((unsigned int)syndrome - 1U - parity_positions_before);
}

uint8_t aegis_hamming7264_encode(uint64_t data) {
    uint8_t p = hamming_parity(data);
    uint8_t overall = (uint8_t)(parity64(data) ^ parity8(p));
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

    uint8_t calc_p = hamming_parity(dval);
    uint8_t syndrome = (uint8_t)(calc_p ^ recv_p);
    uint8_t overall_parity = (uint8_t)(parity64(dval) ^ parity8(recv_p) ^ recv_overall);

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
        if ((syndrome & (uint8_t)(syndrome - 1U)) == 0U) {
            unsigned int p_idx = 0U;
            unsigned int tmp = syndrome;
            while (tmp > 1U) {
                tmp >>= 1U;
                p_idx++;
            }
            *ecc = (uint8_t)(eval ^ (uint8_t)(1U << p_idx));
            return ECC_CORRECTED_SINGLE;
        } else {
            int d_idx = syndrome_to_data_bit(syndrome);
            if (d_idx < 0 || d_idx >= 64) {
                return ECC_UNCORRECTABLE_DOUBLE;
            }
            *data = dval ^ (UINT64_C(1) << (unsigned int)d_idx);
            return ECC_CORRECTED_SINGLE;
        }
    }

    /* syndrome != 0 && overall_parity == 0 -> Double-bit (even number >= 2) error */
    return ECC_UNCORRECTABLE_DOUBLE;
}
