/**
 * @file fbg_crc.c
 * @brief CRC Algorithm Implementations (L3/L5)
 *
 * L3: Polynomial arithmetic over GF(2) — mathematical foundation of CRC
 * L5: Bit-by-bit reference implementation, table-driven optimization
 *
 * Key properties:
 *   - Generator polynomial determines error detection capability
 *   - CRC is a linear code over GF(2): CRC(a ⊕ b) = CRC(a) ⊕ CRC(b)
 *   - Guaranteed detection of: all single-bit errors, all double-bit errors
 *                              (for messages up to HD bound), all odd-bit errors
 *                              (if (x+1) is a factor), all burst errors ≤ w bits
 *
 * Reference: Peterson & Brown, "Cyclic Codes for Error Detection", 1961
 *            Koopman, "CRC Polynomial Selection", 2004
 */

#include "fbg_crc.h"
#include <string.h>
#include <math.h>

/*===========================================================================
 * L3: CRC Configuration Table (Polynomial Definitions)
 *===========================================================================*/

/*
 * Standard CRC polynomials and their mathematical properties:
 *
 * CRC-8 (Dallas): x^8 + x^5 + x^4 + 1 = 0x31 (reversed: 0x8C)
 *   Used in: 1-Wire, SMBus PEC
 *   HD=2 for messages up to 119 bits
 *
 * CRC-8-ITU: x^8 + x^2 + x + 1 = 0x07 (reversed: 0xE0)
 *   Used in: HART, AES/EBU
 *   HD=4 for messages up to 15 bits
 *
 * CRC-15-CAN: x^15 + x^14 + x^10 + x^8 + x^7 + x^4 + x^3 + 1 = 0x4599
 *   Used in: CAN bus (ISO 11898-1)
 *   HD=6 for messages up to 8 data bytes (15-bit codeword)
 *
 * CRC-16-IBM: x^16 + x^15 + x^2 + 1 = 0x8005 (reversed: 0xA001)
 *   Used in: Modbus RTU, USB, ANSI
 *   HD=4 for messages up to 2048 bits
 *
 * CRC-16-CCITT: x^16 + x^12 + x^5 + 1 = 0x1021
 *   Used in: XMODEM, Bluetooth, PROFIBUS (variant)
 *   HD=4 for messages up to 2048 bits
 *
 * CRC-32: x^32 + x^26 + x^23 + x^22 + x^16 + x^12 + x^11 + x^10 + x^8
 *         + x^7 + x^5 + x^4 + x^2 + x + 1 = 0x04C11DB7
 *   Used in: Ethernet, gzip, PNG
 *   HD=4 for messages up to 91607 bits
 *
 * CRC-32C (Castagnoli): x^32 + x^28 + x^27 + x^26 + x^25 + x^23 + x^22
 *                       + x^20 + x^19 + x^18 + x^14 + x^13 + x^11 + x^10
 *                       + x^9 + x^8 + x^6 + 1 = 0x1EDC6F41
 *   Used in: iSCSI, SCTP, Btrfs
 *   HD=4 for messages up to 91639 bits (improved for larger messages)
 */

static const fbg_crc_config_t crc_configs[FBG_CRC_COUNT] = {
    [FBG_CRC_8] = {
        .type = FBG_CRC_8,
        .polynomial = 0x31,
        .initial_val = 0x00,
        .final_xor = 0x00,
        .reflect_in = true,
        .reflect_out = true,
        .width = 8,
        .name = "CRC-8 (Dallas/Maxim)"
    },
    [FBG_CRC_8_ITU] = {
        .type = FBG_CRC_8_ITU,
        .polynomial = 0x07,
        .initial_val = 0x00,
        .final_xor = 0x55,
        .reflect_in = false,
        .reflect_out = false,
        .width = 8,
        .name = "CRC-8-ITU (HART)"
    },
    [FBG_CRC_15_CAN] = {
        .type = FBG_CRC_15_CAN,
        .polynomial = 0x4599,
        .initial_val = 0x0000,
        .final_xor = 0x0000,
        .reflect_in = false,
        .reflect_out = false,
        .width = 15,
        .name = "CRC-15-CAN"
    },
    [FBG_CRC_16_IBM] = {
        .type = FBG_CRC_16_IBM,
        .polynomial = 0x8005,
        .initial_val = 0xFFFF,
        .final_xor = 0x0000,
        .reflect_in = true,
        .reflect_out = true,
        .width = 16,
        .name = "CRC-16-IBM (Modbus)"
    },
    [FBG_CRC_16_CCITT] = {
        .type = FBG_CRC_16_CCITT,
        .polynomial = 0x1021,
        .initial_val = 0xFFFF,
        .final_xor = 0x0000,
        .reflect_in = false,
        .reflect_out = false,
        .width = 16,
        .name = "CRC-16-CCITT"
    },
    [FBG_CRC_32] = {
        .type = FBG_CRC_32,
        .polynomial = 0x04C11DB7,
        .initial_val = 0xFFFFFFFF,
        .final_xor = 0xFFFFFFFF,
        .reflect_in = true,
        .reflect_out = true,
        .width = 32,
        .name = "CRC-32 (Ethernet/IEEE 802.3)"
    },
    [FBG_CRC_32C] = {
        .type = FBG_CRC_32C,
        .polynomial = 0x1EDC6F41,
        .initial_val = 0xFFFFFFFF,
        .final_xor = 0xFFFFFFFF,
        .reflect_in = true,
        .reflect_out = true,
        .width = 32,
        .name = "CRC-32C (Castagnoli/iSCSI)"
    }
};

const fbg_crc_config_t *fbg_crc_get_config(fbg_crc_type_t type)
{
    if (type >= FBG_CRC_COUNT) return NULL;
    return &crc_configs[type];
}

/*===========================================================================
 * Helper: Bit Reflection (L3: GF(2) operation)
 *
 * Reverses the order of n bits in a value.
 * Used for reflected CRC algorithms where input/output bit order matters.
 *===========================================================================*/

static uint32_t reflect_bits(uint32_t val, uint8_t n_bits)
{
    uint32_t result = 0;
    for (uint8_t i = 0; i < n_bits; i++) {
        if (val & (1u << i)) {
            result |= (1u << (n_bits - 1 - i));
        }
    }
    return result;
}

/*===========================================================================
 * L5: Bit-by-Bit CRC Computation (Reference Implementation)
 *
 * This implements the mathematical definition of CRC as polynomial
 * long division over GF(2):
 *
 *   CRC(M) = (M * x^w + I * x^(n+w)) mod G(x) ⊕ F
 *
 * Where:
 *   M = message polynomial
 *   G = generator polynomial (of degree w)
 *   I = initial value
 *   F = final XOR value
 *   w = CRC width
 *   n = message length in bits
 *
 * Algorithm: Shift register with XOR on bit = 1
 *===========================================================================*/

uint32_t fbg_crc_compute_bitwise(const fbg_crc_config_t *cfg,
                                  const uint8_t *data, uint32_t data_len)
{
    if (!cfg || !data) return 0;
    if (data_len == 0) return cfg->initial_val & ((1u << cfg->width) - 1);

    uint32_t crc = cfg->initial_val;
    uint32_t top_bit = 1u << (cfg->width - 1);
    uint32_t mask = (1u << cfg->width) - 1;

    if (cfg->reflect_in) {
        /* LSB-first (reflected) algorithm: use reflected polynomial */
        uint32_t refl_poly = reflect_bits(cfg->polynomial, cfg->width);
        for (uint32_t i = 0; i < data_len; i++) {
            crc ^= (uint32_t)data[i];
            for (int bit = 0; bit < 8; bit++) {
                if (crc & 1) {
                    crc = (crc >> 1) ^ refl_poly;
                } else {
                    crc = crc >> 1;
                }
            }
        }
    } else {
        /* MSB-first (non-reflected) algorithm */
        for (uint32_t i = 0; i < data_len; i++) {
            uint8_t byte = data[i];
            for (int bit = 7; bit >= 0; bit--) {
                uint32_t xor_flag = (crc & top_bit) ? cfg->polynomial : 0;
                crc = ((crc << 1) & mask) | ((byte >> bit) & 1);
                crc ^= xor_flag;
            }
        }
    }

    /* Post-processing: optionally reflect and apply final XOR */
    if (cfg->reflect_out) {
        crc = reflect_bits(crc, cfg->width);
    }

    crc ^= cfg->final_xor;
    crc &= mask;

    return crc;
}

/*===========================================================================
 * L5: Table-Driven CRC Computation (Optimized)
 *
 * Uses a precomputed lookup table for O(1) per byte instead of O(w) per bit.
 *
 * Table entry for byte b: CRC of (b shifted into MSB of register).
 * For non-reflected algorithms: table[b] = CRC(b << (w-8))
 * For reflected algorithms: table[b] = CRC(reflect(b))
 *
 * Algorithm (table-driven, non-reflected):
 *   crc = initial_val
 *   For each byte b:
 *     crc = (crc << 8) ^ table[(crc >> (w-8)) ^ b]
 *   Apply final XOR
 *===========================================================================*/

void fbg_crc_generate_table(const fbg_crc_config_t *cfg,
                             uint32_t *table)
{
    if (!cfg || !table) return;

    uint32_t top_bit = 1u << (cfg->width - 1);
    uint32_t mask = (1u << cfg->width) - 1;

    for (uint32_t b = 0; b < 256; b++) {
        uint32_t crc = (uint32_t)b;

        if (cfg->reflect_in) {
            /* Reflected (LSB-first) algorithm: Sarwate table
             * Uses the reflected polynomial for LSB-first processing */
            for (int bit = 0; bit < 8; bit++) {
                if (crc & 1) {
                    crc = (crc >> 1) ^ reflect_bits(cfg->polynomial, cfg->width);
                } else {
                    crc = crc >> 1;
                }
            }
        } else {
            /* Non-reflected (MSB-first): byte shifted to MSB */
            crc <<= (cfg->width - 8);
            for (int bit = 0; bit < 8; bit++) {
                if (crc & top_bit) {
                    crc = (crc << 1) ^ cfg->polynomial;
                } else {
                    crc = crc << 1;
                }
                crc &= mask;
            }
        }

        table[b] = crc;
    }
}

uint32_t fbg_crc_compute_table(const fbg_crc_config_t *cfg,
                                const uint32_t *table,
                                const uint8_t *data, uint32_t data_len)
{
    if (!cfg || !table || !data) return 0;
    if (data_len == 0) return cfg->initial_val & ((1u << cfg->width) - 1);

    uint32_t crc = cfg->initial_val;
    uint32_t mask = (1u << cfg->width) - 1;

    for (uint32_t i = 0; i < data_len; i++) {
        uint8_t byte = data[i];
        if (cfg->reflect_in) {
            /* Reflected algorithm: LSB-first processing */
            uint8_t idx = (uint8_t)(crc ^ byte) & 0xFF;
            crc = (crc >> 8) ^ table[idx];
        } else {
            /* Non-reflected: MSB-first processing */
            uint8_t idx = (uint8_t)((crc >> (cfg->width - 8)) ^ byte);
            crc = ((crc << 8) & mask) ^ table[idx];
        }
    }

    /* Post-processing */
    if (cfg->reflect_out) {
        crc = reflect_bits(crc, cfg->width);
    }

    crc ^= cfg->final_xor;
    crc &= mask;

    return crc;
}

/*===========================================================================
 * L5: Protocol-Specific CRC Convenience Functions
 *===========================================================================*/

uint16_t fbg_crc16_modbus(const uint8_t *data, uint32_t data_len)
{
    /* CRC-16-IBM with reflection, used by Modbus RTU/ASCII
     * This is a well-known optimized implementation that avoids
     * the overhead of table lookup for embedded systems. */

    uint16_t crc = 0xFFFF;

    for (uint32_t i = 0; i < data_len; i++) {
        crc ^= (uint16_t)data[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x0001) {
                crc = (crc >> 1) ^ 0xA001;  /* Reversed polynomial: 0x8005 -> 0xA001 */
            } else {
                crc = crc >> 1;
            }
        }
    }

    /* The reflected algorithm keeps CRC with LSB at bit 0.
     * On wire: [CRC_LO, CRC_HI] = [crc & 0xFF, crc >> 8]
     * This is the native register order — caller is responsible
     * for byte ordering when serializing to wire format. */
    return crc;
}

uint16_t fbg_crc15_can(const uint8_t *data, uint32_t data_len)
{
    /* CRC-15 for CAN bus (ISO 11898-1)
     * Polynomial: x^15 + x^14 + x^10 + x^8 + x^7 + x^4 + x^3 + 1 = 0x4599
     * Initial value: 0x0000, no final XOR, no reflection
     * The CRC covers: SOF + ID + Control + Data (stuff bits excluded) */

    uint16_t crc = 0x0000;
    const uint16_t polynomial = 0x4599;
    const uint16_t top_bit = 0x4000;  /* Bit 14 (15-bit CRC, bit 14 is MSB) */

    for (uint32_t i = 0; i < data_len; i++) {
        uint8_t byte = data[i];
        for (int bit = 7; bit >= 0; bit--) {
            uint16_t xor_flag = (crc & top_bit) ? polynomial : 0;
            crc = ((crc << 1) & 0x7FFF) | ((byte >> bit) & 0x01);
            crc ^= xor_flag;
        }
    }

    /* CRC field in CAN is 15 bits; remaining bit in CRC sequence = CRC delimiter (recessive) */
    return crc & 0x7FFF;
}

uint32_t fbg_crc32_ethernet(const uint8_t *data, uint32_t data_len)
{
    /* CRC-32 for Ethernet (IEEE 802.3)
     * Polynomial: 0x04C11DB7, Initial: 0xFFFFFFFF, Final XOR: 0xFFFFFFFF
     * Input reflected, Output reflected
     *
     * This is the same CRC used in: gzip, PNG, MPEG-2, and many others.
     * It has Hamming Distance 4 for messages up to 91607 bits (~11.4 KB). */

    uint32_t crc = 0xFFFFFFFF;
    /* Reflected polynomial for LSB-first processing:
     * 0xEDB88320 = reflect(0x04C11DB7) */
    const uint32_t polynomial = 0xEDB88320;

    for (uint32_t i = 0; i < data_len; i++) {
        crc ^= (uint32_t)data[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x00000001) {
                crc = (crc >> 1) ^ polynomial;
            } else {
                crc = crc >> 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFF;
}

/*===========================================================================
 * L5: PROFIBUS FCS — Simple Arithmetic Checksum
 *
 * NOT a CRC! FCS = sum(data[i]) mod 256.
 * This is a much weaker error detection mechanism:
 *   - Detects all single-bit errors ✓
 *   - Does NOT detect all double-bit errors ✗
 *   - Does NOT detect burst errors longer than 8 bits ✗
 *   - Undetectable error probability ≈ 1/256 per corrupted frame
 *
 * PROFIBUS relies on the physical layer (RS-485 differential signaling)
 * and token-passing for reliability, not the FCS alone.
 *===========================================================================*/

uint8_t fbg_checksum_profibus(const uint8_t *data, uint32_t data_len)
{
    uint8_t sum = 0;
    for (uint32_t i = 0; i < data_len; i++) {
        sum += data[i];
    }
    return sum;
}

/*===========================================================================
 * L4: CRC Error Detection Properties
 *===========================================================================*/

uint32_t fbg_crc_hamming_distance(const fbg_crc_config_t *cfg)
{
    if (!cfg) return 0;

    /* Return known Hamming Distance values for standard CRCs
     * based on published analysis (Koopman, 2002, 2004) */

    switch (cfg->type) {
    case FBG_CRC_8:
    case FBG_CRC_8_ITU:
        return 4;  /* HD=4 for messages up to 15 bits */
    case FBG_CRC_15_CAN:
        return 6;  /* HD=6 for messages up to 8 data bytes */
    case FBG_CRC_16_IBM:
    case FBG_CRC_16_CCITT:
        return 4;  /* HD=4 for messages up to 2048 bits */
    case FBG_CRC_32:
        return 4;  /* HD=4 for messages up to 91607 bits */
    case FBG_CRC_32C:
        return 4;  /* HD=4 for messages up to 91639 bits */
    default:
        return 2;  /* Conservative estimate */
    }
}

double fbg_crc_error_probability(const fbg_crc_config_t *cfg,
                                  uint32_t data_len)
{
    if (!cfg) return 1.0;

    /* For random bit errors with independent probability p per bit,
     * the probability of an undetected error is approximately:
     *
     *   P_undetected ≈ 2^(-w) for messages within HD bound
     *
     * For burst errors of length ≤ w:
     *   P_undetected = 0 (guaranteed detection)
     *
     * This is an upper bound: actual probability is lower due to
     * the specific polynomial structure. */

    double data_bits = (double)data_len * 8.0;

    /* If data length exceed the HD guarantee, probability increases */
    double hd_bound = 0.0;
    switch (cfg->type) {
    case FBG_CRC_8:       hd_bound = 15.0; break;
    case FBG_CRC_8_ITU:   hd_bound = 15.0; break;
    case FBG_CRC_15_CAN:  hd_bound = 64.0; break;
    case FBG_CRC_16_IBM:  hd_bound = 2048.0; break;
    case FBG_CRC_16_CCITT: hd_bound = 2048.0; break;
    case FBG_CRC_32:      hd_bound = 91607.0; break;
    case FBG_CRC_32C:     hd_bound = 91639.0; break;
    default:              hd_bound = 8.0; break;
    }

    if (data_bits <= hd_bound) {
        /* Within HD guarantee: worst-case = all error patterns of weight < HD */
        return pow(2.0, -(double)cfg->width);
    } else {
        /* Beyond HD guarantee: probability increases with message length */
        return (data_bits / hd_bound) * pow(2.0, -(double)cfg->width);
    }
}
