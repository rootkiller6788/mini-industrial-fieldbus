/**
 * @file fbg_crc.h
 * @brief CRC Algorithms for Industrial Fieldbus Protocols (L3/L5)
 *
 * Implements Cyclic Redundancy Check algorithms used across fieldbus protocols.
 * Each CRC is defined by its generator polynomial and initial value.
 *
 * L3 (Math Structures): Polynomial arithmetic over GF(2)
 * L5 (Algorithms):      Bit-by-bit computation, lookup table optimization
 *
 * CRC types covered:
 *   CRC-8:        x^8 + x^2 + x + 1              (Dallas/Maxim 1-Wire, HART)
 *   CRC-16/IBM:    x^16 + x^15 + x^2 + 1          (Modbus RTU, PROFIBUS FCS variant)
 *   CRC-16/CCITT:  x^16 + x^12 + x^5 + 1          (XMODEM, Bluetooth)
 *   CRC-15/CAN:    x^15 + x^14 + x^10 + x^8 + x^7 + x^4 + x^3 + 1  (CAN bus)
 *   CRC-32:        x^32 + x^26 + x^23 + x^22 + x^16 + x^12 + x^11
 *                  + x^10 + x^8 + x^7 + x^5 + x^4 + x^2 + x + 1    (Ethernet FCS)
 *
 * Reference: Peterson & Brown, "Cyclic Codes for Error Detection", 1961
 *            Koopman & Chakravarty, "CRC Polynomial Selection", 2004
 */

#ifndef FBG_CRC_H
#define FBG_CRC_H

#include "fbg_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * L3: CRC Polynomial Definitions (Polynomial Arithmetic over GF(2))
 *===========================================================================*/

/** CRC algorithm variants */
typedef enum {
    FBG_CRC_8        = 0,  /**< CRC-8 (Dallas 1-Wire, x^8+x^5+x^4+1 variant) */
    FBG_CRC_8_ITU    = 1,  /**< CRC-8-ITU (x^8+x^2+x+1, used in HART) */
    FBG_CRC_15_CAN   = 2,  /**< CRC-15-CAN (CAN bus, ISO 11898-1) */
    FBG_CRC_16_IBM   = 3,  /**< CRC-16-IBM/ANSI (Modbus RTU, x^16+x^15+x^2+1) */
    FBG_CRC_16_CCITT = 4,  /**< CRC-16-CCITT (x^16+x^12+x^5+1, PROFIBUS) */
    FBG_CRC_32       = 5,  /**< CRC-32 (Ethernet, IEEE 802.3) */
    FBG_CRC_32C      = 6,  /**< CRC-32C (Castagnoli, iSCSI, SCTP, better HD) */
    FBG_CRC_COUNT    = 7
} fbg_crc_type_t;

/** CRC configuration parameters (L3: polynomial representation) */
typedef struct {
    fbg_crc_type_t type;        /**< CRC variant */
    uint32_t       polynomial;  /**< Generator polynomial (binary, without implicit +1) */
    uint32_t       initial_val; /**< Initial register value (seed) */
    uint32_t       final_xor;   /**< XOR value applied to final result */
    bool           reflect_in;  /**< Reflect input bytes (bit-reverse each byte) */
    bool           reflect_out; /**< Reflect output CRC (bit-reverse result) */
    uint8_t        width;       /**< CRC width in bits (8, 15, 16, 32) */
    const char    *name;        /**< Human-readable name */
} fbg_crc_config_t;

/** Get pre-defined CRC configuration for specified type. O(1) */
const fbg_crc_config_t *fbg_crc_get_config(fbg_crc_type_t type);

/*===========================================================================
 * L5: CRC Computation Algorithms
 *===========================================================================*/

/**
 * Compute CRC bit-by-bit (L5: direct polynomial division algorithm).
 *
 * Algorithm: long division over GF(2)
 *   1. Append width zero bits to message
 *   2. For each bit of augmented message:
 *      - Shift CRC register left by 1
 *      - If MSB of CRC was 1: XOR with polynomial
 *   3. Apply final XOR
 *
 * This is the reference implementation — correct but O(n) per bit.
 * Used for teaching the mathematical basis of CRC.
 *
 * Complexity: O(n * w) time where n=data_len, w=CRC width
 *             O(1) space
 * Reference: Tanenbaum, Computer Networks, 5th Ed, §3.2.2
 */
uint32_t fbg_crc_compute_bitwise(const fbg_crc_config_t *cfg,
                                  const uint8_t *data, uint32_t data_len);

/**
 * Generate CRC lookup table (L5: table-driven optimization).
 *
 * The lookup table contains the CRC of all possible byte values,
 * enabling O(1) per byte instead of O(w) per byte.
 *
 * Algorithm:
 *   For each byte value b (0-255):
 *     crc = b << (width - 8)
 *     For each of 8 bits:
 *       If MSB: crc = (crc << 1) ^ polynomial
 *       Else:    crc = crc << 1
 *     table[b] = crc
 *
 * Complexity: O(256 * w) time, O(256) space
 */
void fbg_crc_generate_table(const fbg_crc_config_t *cfg,
                             uint32_t *table);

/**
 * Compute CRC using lookup table (L5: optimized O(1) per byte).
 *
 * Algorithm:
 *   crc = initial_val
 *   For each byte b in data:
 *     idx = (crc >> (width-8)) ^ b  (or appropriate for reflected/unreflected)
 *     crc = (crc << 8) ^ table[idx]
 *   crc = crc ^ final_xor
 *
 * Complexity: O(n) time, O(1) space + precomputed table
 * Used in production code for all fieldbus protocols.
 */
uint32_t fbg_crc_compute_table(const fbg_crc_config_t *cfg,
                                const uint32_t *table,
                                const uint8_t *data, uint32_t data_len);

/**
 * Compute CRC-16 Modbus (L5: convenience wrapper).
 *
 * Polynomial: x^16 + x^15 + x^2 + 1 = 0xA001 (reversed)
 * Initial: 0xFFFF, No final XOR, Input bytes reflected, Output reflected
 * This is CRC-16-IBM with reflection.
 *
 * Complexity: O(n) time
 * Reference: MODBUS over Serial Line V1.02, §2.5.1
 */
uint16_t fbg_crc16_modbus(const uint8_t *data, uint32_t data_len);

/**
 * Compute CRC-15 for CAN (L5: CAN bus error detection).
 *
 * Polynomial: x^15 + x^14 + x^10 + x^8 + x^7 + x^4 + x^3 + 1 = 0x4599
 * Used for CAN frame CRC field (ISO 11898-1).
 *
 * Complexity: O(n) time
 */
uint16_t fbg_crc15_can(const uint8_t *data, uint32_t data_len);

/**
 * Compute CRC-32 Ethernet (L5: IEEE 802.3 FCS).
 *
 * Polynomial: 0x04C11DB7, Initial: 0xFFFFFFFF, Final XOR: 0xFFFFFFFF
 * Input reflected, Output reflected
 *
 * Complexity: O(n) time
 * Reference: IEEE 802.3, Clause 3.2.9
 */
uint32_t fbg_crc32_ethernet(const uint8_t *data, uint32_t data_len);

/**
 * Compute PROFIBUS FCS (L5: simple arithmetic checksum, not CRC).
 *
 * FCS = arithmetic sum of all bytes (excluding FCS itself) modulo 256.
 * This is NOT a CRC — it''s a simple additive checksum with lower
 * error detection capability.
 *
 * Formula: FCS = (∑ data[i]) mod 256
 *
 * Complexity: O(n) time
 * Reference: IEC 61158 Type 3
 */
uint8_t fbg_checksum_profibus(const uint8_t *data, uint32_t data_len);

/*===========================================================================
 * L4: CRC Error Detection Properties
 *===========================================================================*/

/**
 * Compute Hamming Distance of a CRC polynomial (L4: error detection capacity).
 *
 * The Hamming distance of a CRC is the minimum number of bit errors
 * required to produce the same CRC as the original message.
 * Higher HD = better error detection.
 *
 * CRC-16-IBM:   HD=4 for messages up to 2048 bits (256 bytes)
 * CRC-32:       HD=4 for messages up to 91607 bits (11.4 KB)
 * CRC-32C:      HD=4 for messages up to 91639 bits (improved)
 *
 * @param cfg  CRC configuration
 * @return     Guaranteed minimum Hamming distance (typically 2, 3, or 4)
 *
 * Complexity: Exponential in polynomial degree (used for testing only)
 * Reference: Koopman, "32-Bit Cyclic Redundancy Codes for Internet Applications", 2002
 */
uint32_t fbg_crc_hamming_distance(const fbg_crc_config_t *cfg);

/**
 * Verify CRC error detection probability (L4: undetected error probability).
 *
 * For a CRC of width w bits:
 *   P(undetected error) ≈ 2^(-w) for random errors when data < HD bound
 *   P(burst error undetected) ≤ 2^(-w) for bursts ≤ w bits
 *
 * This function computes the theoretical bound for a given message length.
 *
 * @param cfg        CRC configuration
 * @param data_len   Message length in bytes
 * @return           Probability of undetected error (0.0 to 1.0)
 *
 * Complexity: O(1)
 * Reference: Peterson, Brown, "Cyclic Codes for Error Detection", Proc. IRE, 1961
 */
double fbg_crc_error_probability(const fbg_crc_config_t *cfg,
                                  uint32_t data_len);

#ifdef __cplusplus
}
#endif

#endif /* FBG_CRC_H */
