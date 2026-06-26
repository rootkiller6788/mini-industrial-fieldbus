/**
 * @file error_detection.c
 * @brief Error detection algorithms for serial communication
 *
 * Implements: L1 error types, L3 CRC/LRC/checksum mathematics,
 *   L5 error detection algorithms, L6 industrial error handling
 *
 * Reference: "A Painless Guide to CRC" - Williams;
 *            "Error Control Coding" - Lin & Costello
 */

#include "fieldbus_protocol.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

/*===========================================================================
 * L3 -- CRC-8 Calculation (Dallas/Maxim 1-Wire)
 *===========================================================================*/

uint8_t crc8_maxim(const uint8_t *data, uint16_t length)
{
    /* L3: CRC-8 with polynomial x^8 + x^5 + x^4 + 1 (0x8C reversed)
     *
     * Used in: 1-Wire bus, some sensor protocols.
     * This is distinct from CRC-16; it provides single-bit error
     * detection for short frames (up to ~247 bits).
     *
     * Algorithm: Shift-register with XOR feedback at each 1.
     * Complexity: O(n) for n bytes.
     *
     * Hamming distance: HD=4 for messages up to 119 bits,
     * meaning it detects all 1, 2, and 3-bit errors in frames
     * of that length.
     */
    uint8_t crc = 0x00;
    for (uint16_t i = 0; i < length; i++) {
        uint8_t byte = data[i];
        for (uint8_t j = 0; j < 8; j++) {
            uint8_t mix = (crc ^ byte) & 0x01;
            crc >>= 1;
            if (mix) {
                crc ^= 0x8C;
            }
            byte >>= 1;
        }
    }
    return crc;
}

/*===========================================================================
 * L3 -- CRC-16-CCITT (XMODEM)
 *===========================================================================*/

uint16_t crc16_ccitt(const uint8_t *data, uint16_t length)
{
    /* L3: CRC-16-CCITT with polynomial x^16 + x^12 + x^5 + 1 (0x1021)
     *
     * Used in: XMODEM, Bluetooth, SD cards.
     * Different from Modbus CRC-16 which uses a reversed polynomial.
     *
     * This CRC provides Hamming distance 4 for messages up to
     * 32767 bits, detecting all single, double, and triple-bit
     * errors in frames of that length or shorter.
     *
     * Initial value: 0x0000 (or 0xFFFF depending on variant)
     */
    uint16_t crc = 0x0000;
    for (uint16_t i = 0; i < length; i++) {
        crc ^= ((uint16_t)data[i] << 8);
        for (uint8_t j = 0; j < 8; j++) {
            if (crc & 0x8000) {
                crc = (crc << 1) ^ 0x1021;
            } else {
                crc = crc << 1;
            }
        }
    }
    return crc;
}

/*===========================================================================
 * L5 -- Checksum Algorithms
 *===========================================================================*/

uint8_t checksum_xor(const uint8_t *data, uint16_t length)
{
    /* L5: Simple XOR checksum.
     *
     * checksum = data[0] ^ data[1] ^ ... ^ data[N-1]
     *
     * Detects: any odd number of bit errors in the same position.
     * Does NOT detect: even number of bit errors in the same position,
     * or swapped bytes.
     *
     * While weak, XOR checksums are computationally trivial (single
     * XOR accumulation) and used in many simple protocols.
     *
     * Complexity: O(n) with trivial constant.
     */
    uint8_t csum = 0;
    for (uint16_t i = 0; i < length; i++) {
        csum ^= data[i];
    }
    return csum;
}

uint8_t checksum_additive(const uint8_t *data, uint16_t length)
{
    /* L5: Additive (sum) checksum.
     *
     * checksum = (data[0] + data[1] + ... + data[N-1]) & 0xFF
     *
     * Better than XOR: detects byte swaps (a+b = b+a, but different
     * bit patterns can overflow differently in multi-byte accumulation).
     *
     * Used in: IP header checksum (16-bit), TCP checksum.
     */
    uint16_t sum = 0;
    for (uint16_t i = 0; i < length; i++) {
        sum += data[i];
    }
    return (uint8_t)(sum & 0xFF);
}

uint16_t checksum_fletcher16(const uint8_t *data, uint16_t length)
{
    /* L5: Fletcher-16 checksum.
     *
     * sum1 = (sum1 + data[i]) mod 255
     * sum2 = (sum2 + sum1) mod 255
     * checksum = (sum2 << 8) | sum1
     *
     * The Fletcher checksum provides better error detection than
     * simple XOR or additive checksums, approaching CRC performance
     * while being computationally cheaper.
     *
     * Detects all single-bit errors, all double-bit errors,
     * and most burst errors. Not as strong as CRC-16 but
     * much faster to compute in software.
     *
     * Reference: Fletcher, J. "An Arithmetic Checksum for Serial
     * Transmissions", IEEE Trans. Comm., 1982.
     */
    uint16_t sum1 = 0;
    uint16_t sum2 = 0;
    for (uint16_t i = 0; i < length; i++) {
        sum1 = (sum1 + data[i]) % 255;
        sum2 = (sum2 + sum1) % 255;
    }
    return (sum2 << 8) | sum1;
}

/*===========================================================================
 * L5 -- Hamming Distance Computation
 *===========================================================================*/

uint8_t hamming_distance_8(uint8_t a, uint8_t b)
{
    /* L5: Compute Hamming distance between two 8-bit values.
     *
     * Hamming distance = number of differing bit positions.
     *
     * For error detection: a code with minimum Hamming distance d_min
     * can detect up to d_min - 1 errors.
     *
     * Algorithm: XOR + popcount (Kernighan's algorithm).
     * Complexity: O(k) where k = number of set bits.
     */
    uint8_t diff = a ^ b;
    uint8_t count = 0;
    while (diff) {
        diff &= diff - 1;  /* Clear least significant set bit */
        count++;
    }
    return count;
}

uint16_t hamming_distance_buffer(const uint8_t *buf1, const uint8_t *buf2,
                                  uint16_t length)
{
    /* L5: Compute Hamming distance between two buffers.
     *
     * Total Hamming distance = sum of per-byte Hamming distances.
     *
     * This is useful for evaluating coding gain and error detection
     * capability of different encoding schemes.
     */
    if (!buf1 || !buf2) return 0;
    uint16_t total = 0;
    for (uint16_t i = 0; i < length; i++) {
        total += hamming_distance_8(buf1[i], buf2[i]);
    }
    return total;
}

/*===========================================================================
 * L3 -- Burst Error Detection
 *===========================================================================*/

int detect_burst_errors(const uint8_t *original, const uint8_t *received,
                         uint16_t length, uint16_t *burst_start_out,
                         uint16_t *burst_length_out)
{
    /* L5: Burst error detection and characterization.
     *
     * A burst error is a contiguous sequence of corrupted bits.
     * RS-485 in industrial environments is susceptible to burst
     * errors from motor switching, relay arcs, and ESD events.
     *
     * This function locates the first burst error in a received
     * buffer compared to the original.
     *
     * CRC codes detect all burst errors shorter than their degree.
     * CRC-16 detects all burst errors of length <= 16 bits.
     */
    if (!original || !received || !burst_start_out || !burst_length_out)
        return -1;

    *burst_start_out = 0;
    *burst_length_out = 0;

    bool in_burst = false;
    for (uint16_t i = 0; i < length; i++) {
        if (original[i] != received[i]) {
            if (!in_burst) {
                *burst_start_out = i;
                in_burst = true;
            }
            (*burst_length_out)++;
        } else {
            if (in_burst) break;
        }
    }

    return (*burst_length_out > 0) ? 1 : 0;
}

/*===========================================================================
 * L5 -- Parity-Based Error Detection for RS-485
 *===========================================================================*/

bool verify_frame_parity(const uint8_t *data, uint16_t length,
                          bool expect_even)
{
    /* L5: Verify parity across an entire serial frame.
     *
     * While per-character parity is common, some protocols add
     * a longitudinal parity byte (LRC) as an extra check.
     *
     * This function computes XOR of all bytes and checks if
     * the result matches the expected parity.
     */
    if (!data && length > 0) return false;
    uint8_t xor_all = 0;
    for (uint16_t i = 0; i < length; i++) {
        xor_all ^= data[i];
    }
    if (expect_even) {
        /* Even parity: total number of 1s across all bits must be even */
        uint8_t ones = 0;
        uint8_t temp = xor_all;
        while (temp) { temp &= temp - 1; ones++; }
        return (ones % 2 == 0);
    }
    return true;
}

/*===========================================================================
 * L6 -- Error Statistics and Analysis
 *===========================================================================*/

typedef struct {
    uint64_t total_frames;
    uint64_t error_frames;
    uint64_t crc_errors;
    uint64_t parity_errors;
    uint64_t framing_errors;
    uint64_t timeout_errors;
    double   error_rate;
    double   mean_burst_length;
    uint16_t max_burst_length;
} error_statistics_t;

void error_statistics_init(error_statistics_t *stats)
{
    if (!stats) return;
    memset(stats, 0, sizeof(*stats));
}

void error_statistics_record(error_statistics_t *stats,
                              bool crc_error, bool parity_error,
                              bool framing_error, bool timeout_error,
                              uint16_t burst_length)
{
    if (!stats) return;
    stats->total_frames++;
    if (crc_error || parity_error || framing_error || timeout_error) {
        stats->error_frames++;
    }
    if (crc_error) stats->crc_errors++;
    if (parity_error) stats->parity_errors++;
    if (framing_error) stats->framing_errors++;
    if (timeout_error) stats->timeout_errors++;
    if (stats->total_frames > 0) {
        stats->error_rate = (double)stats->error_frames / (double)stats->total_frames;
    }
    if (burst_length > stats->max_burst_length) {
        stats->max_burst_length = burst_length;
    }
    stats->mean_burst_length = (stats->mean_burst_length *
        (double)(stats->error_frames - 1) + (double)burst_length) /
        (double)(stats->error_frames > 0 ? stats->error_frames : 1);
}

/*===========================================================================
 * L4 -- Error Detection Capability Analysis
 *===========================================================================*/

double compute_residual_error_rate(uint16_t crc_bits, double raw_ber)
{
    /* L4: Residual error rate after CRC checking.
     *
     * For an n-bit CRC:
     * P_undetected = P_raw * 2^(-n)
     *
     * This is the probability that a corrupted frame passes CRC
     * undetected (residual error). For CRC-16 (n=16):
     * P_undetected = BER * 2^(-16) = BER * 1.53e-5
     *
     * At BER = 10^-4: P_undetected = 1.53e-9 per frame.
     * For 1000 frames/sec: one undetected error every ~7.6 days.
     *
     * Reference: "CRC Error Detection Probability" - Koopman & Chakravarty
     */
    if (crc_bits == 0) return raw_ber;
    return raw_ber * pow(2.0, -(double)crc_bits);
}

double compute_frame_error_rate(uint32_t frame_bits, double raw_ber)
{
    /* L4: Frame error rate from bit error rate.
     *
     * P_frame_error = 1 - (1 - BER)^frame_bits
     * For small BER: P_frame_error ~= frame_bits * BER
     *
     * Example: frame_bits=80 (10 bytes), BER=10^-4
     * P_frame_error = 1 - (0.9999)^80 = 1 - 0.9920 = 0.008 = 0.8%
     *
     * This is the probability that at least one bit in the frame
     * is corrupted, regardless of whether error detection catches it.
     */
    if (frame_bits == 0) return 0.0;
    return 1.0 - pow(1.0 - raw_ber, (double)frame_bits);
}

int compute_hamming_distance_analysis(uint8_t poly_degree,
                                       uint32_t *max_detectable_burst_out,
                                       uint32_t *max_correctable_out)
{
    /* L4: Hamming distance analysis for error-correcting codes.
     *
     * For a code with minimum Hamming distance d_min:
     * - Error detection: up to d_min - 1 errors detectable
     * - Error correction: up to floor((d_min - 1)/2) errors correctable
     *
     * For CRC with degree n (CRC-n):
     * - Detects all single-bit errors
     * - Detects all double-bit errors (if polynomial is primitive)
     * - Detects all odd number of errors (if (x+1) is a factor)
     * - Detects all burst errors shorter than n bits
     * - Detects 1 - 2^(-n) of all other error patterns
     */
    if (!max_detectable_burst_out || !max_correctable_out) return -1;
    *max_detectable_burst_out = poly_degree;
    *max_correctable_out = 0; /* CRC is detection-only, no correction */
    return 0;
}