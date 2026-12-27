#ifndef AEGISMEM_ECC_H
#define AEGISMEM_ECC_H

#include "aegismem_types.h"

/* IEEE/Castagnoli CRC32C (polynomial 0x82F63B78 reflected) */
uint32_t aegis_crc32c(const uint8_t *data, size_t len);

/* Hamming(72,64) SECDED encoder: returns 8-bit ECC byte (7 Hamming parity + 1 overall parity) */
uint8_t aegis_hamming7264_encode(uint64_t data);

/* Hamming(72,64) SECDED decoder: corrects any 1-bit error in data or ecc, detects any 2-bit error */
aegis_ecc_status_t aegis_hamming7264_decode(uint64_t *data, uint8_t *ecc);

#endif /* AEGISMEM_ECC_H */
