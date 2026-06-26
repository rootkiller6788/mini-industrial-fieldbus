#ifndef IE_CRC_H
#define IE_CRC_H
#include <stdint.h>
#include <stddef.h>

/* CRC-32/IEEE 802.3 polynomial definitions */
#define CRC32_POLY_NORMAL   0x04C11DB7u
#define CRC32_POLY_REVERSED 0xEDB88320u
#define CRC32_INIT          0xFFFFFFFFu
#define CRC32_XOROUT        0xFFFFFFFFu
#define CRC16_MODBUS_POLY   0x8005u
#define CRC16_MODBUS_INIT   0xFFFFu
#define CRC16_CCITT_POLY    0x1021u
#define CRC16_CCITT_INIT    0x0000u
#define CRC32_HD4_MAX_BITS  91639
#define CRC32_HD4_MAX_BYTES 11454
#define CRC32_MAX_BURST_BITS 32
#define CRC32_UNDETECTED_PROB 2.3283064365e-10

/** CRC Configuration structure for flexible CRC engine.
 *  Allows runtime configuration of polynomial, init, XOROUT values.
 *  Used for protocol analyzers that need to test multiple CRC variants. */
typedef struct {
    uint32_t polynomial;
    uint32_t init_value;
    uint32_t xorout_value;
    int      reflect_input;
    int      reflect_output;
    int      width_bits;
} ie_crc_config_t;

/** CRC Result with diagnostic information.
 *  Includes the computed CRC and the number of bytes processed.
 *  residual_error indicates if the CRC check passed (0 = pass). */
typedef struct {
    uint32_t crc_value;
    uint32_t residual_error;
    size_t   bytes_processed;
    int      check_passed;
} ie_crc_result_t;

/* ---- CRC Computation API ---- */
uint32_t ie_crc32(const uint8_t *data, size_t len);
uint32_t ie_crc32_sliced4(const uint8_t *data, size_t len);
uint16_t ie_crc16_modbus(const uint8_t *data, size_t len);
uint16_t ie_crc16_ccitt(const uint8_t *data, size_t len);
uint8_t  ie_crc8_smbus(const uint8_t *data, size_t len);
uint32_t ie_crc32_update(uint32_t crc, const uint8_t *data, size_t len);

/** Compute CRC with custom configuration.
 *  Supports arbitrary polynomial, bit width up to 32.
 *  Used for protocol analysis and custom CRC design.
 *
 *  @param data   Input data
 *  @param len    Data length in bytes
 *  @param config CRC configuration (polynomial, init, XOROUT, reflect flags)
 *  @return CRC result with diagnostic information
 */
ie_crc_result_t ie_crc_custom(const uint8_t *data, size_t len,
                               const ie_crc_config_t *config);

/** Compute CRC-32C (Castagnoli) used in iSCSI, SCTP, and some TSN profiles.
 *  G(x) = x^32 + x^28 + x^27 + x^26 + x^25 + x^23 + x^22 + x^20
 *       + x^19 + x^18 + x^14 + x^13 + x^11 + x^10 + x^9 + x^8 + x^6 + 1
 *  = 0x1EDC6F41 (normal), 0x82F63B78 (Koopman).
 *  This CRC provides HD=4 up to 2^31-1 bits (far better than IEEE 802.3 CRC-32).
 *  Reference: Castagnoli et al., "Optimization of Cyclic Redundancy-Check Codes
 *  with 24 and 32 Parity Bits", IEEE Trans. Comm., 1993. */
uint32_t ie_crc32c(const uint8_t *data, size_t len);

/** Compute CRC-32K (Koopman) for extended error detection.
 *  G(x) = 0x741B8CD7 (Koopman notation).
 *  Provides HD=6 for messages up to 2^29 bits.
 *  Used in aerospace and safety-critical industrial applications. */
uint32_t ie_crc32k(const uint8_t *data, size_t len);

/* ---- GF(2) Polynomial Operations ---- */
uint64_t ie_gf2_poly_mul(uint64_t a, uint64_t b);
uint64_t ie_gf2_poly_mod(uint64_t a, uint64_t b);

/** Compute polynomial GCD over GF(2) using Euclidean algorithm.
 *  Used for factoring generator polynomials and analyzing
 *  CRC code properties (e.g., finding undetectable error patterns). */
uint64_t ie_gf2_poly_gcd(uint64_t a, uint64_t b);

/** Compute the degree of a GF(2) polynomial.
 *  Degree = position of highest set bit, or -1 for polynomial 0. */
int ie_gf2_poly_degree(uint64_t poly);

/* ---- Hamming Distance and Error Analysis ---- */
int ie_hamming_distance(const uint8_t *a, const uint8_t *b, size_t len);
int ie_hamming_weight(const uint8_t *data, size_t len);
int ie_min_hamming_distance(const uint8_t **codewords, int num_codes, size_t cw_len);
int ie_gf2_is_primitive(uint64_t poly, int degree);
int ie_simulate_burst_error(const uint8_t *data, size_t msg_len, int burst_bits, unsigned int seed);

/** Compute the bit error rate (BER) from CRC failure count.
 *  BER_estimate = failures / (total_checks * bits_per_check)
 *  This is a maximum-likelihood estimate assuming independent bit errors.
 *
 *  @param crc_failures    Number of CRC check failures
 *  @param total_frames    Total number of frames checked
 *  @param bits_per_frame  Average bits per frame covered by CRC
 *  @return Estimated BER
 */
double ie_estimate_ber(uint32_t crc_failures, uint32_t total_frames,
                       uint32_t bits_per_frame);

/** Compute the probability of undetected error for a given CRC and BER.
 *  For random independent bit errors with probability p:
 *    P_undetected = sum_{w=d_min}^{n} A_w * p^w * (1-p)^(n-w)
 *  where A_w = number of codewords of weight w.
 *  This function uses the bound: P_undetected <= 2^(-k) where k = CRC width.
 *
 *  @param crc_width_bits  CRC width (e.g., 32 for CRC-32)
 *  @param ber             Bit error rate
 *  @param data_bits       Data length in bits
 *  @return Upper bound on probability of undetected error
 */
double ie_crc_undetected_prob(int crc_width_bits, double ber, size_t data_bits);

/** Validate a CRC configuration by computing the Hamming distance profile.
 *  Tests all 1-, 2-, and 3-bit error patterns for small messages
 *  to verify HD >= 4. Used in safety certification for industrial protocols.
 *
 *  @param config  CRC configuration to validate
 *  @param max_bits Maximum message length in bits to test
 *  @return 1 if HD >= 4 for all tested patterns, 0 otherwise
 */
int ie_crc_validate_hd4(const ie_crc_config_t *config, int max_bits);

#endif
