#ifndef HART_SECURITY_H
#define HART_SECURITY_H

/**
 * @file hart_security.h
 * @brief HART and WirelessHART Security - AES-128, CCM*, CRC - L3, L5, L8
 *
 * Security services for industrial fieldbus communication:
 *   - Data integrity: CRC-16 for wired HART, MIC for WirelessHART
 *   - Authentication: Join key + session key derivation
 *   - Encryption: AES-128 CCM* (Counter with CBC-MAC)
 *   - Key management: Join keys, network keys, session keys
 *
 * L3 - Mathematical Structures: Galois field GF(2^8) for AES,
 *      CRC polynomial arithmetic over GF(2).
 * L5 - Algorithms: AES-128 encrypt/decrypt, CCM* authenticated
 *      encryption, CRC-16-CCITT computation.
 * L8 - Advanced: Key rotation, replay protection with ASN,
 *      end-to-end vs hop-by-hop security.
 *
 * @see NIST FIPS 197 (AES), NIST SP 800-38C (CCM)
 * @see IEEE 802.15.4-2006 Sec 7.6 (Security)
 */

#include "hart_core.h"
#include "wireless_hart.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* ============================================================
 * L1: Security Constants
 * ============================================================ */

#define HART_AES_BLOCK_LEN      16
#define HART_AES_KEY_LEN        16
#define HART_AES_ROUNDS         10
#define HART_CCM_NONCE_LEN      13
#define HART_CCM_MIC_LEN         4
#define HART_CRC16_POLY        0x1021
#define HART_CRC16_INIT        0xFFFF

/* WirelessHART security levels */
typedef enum {
    WHART_SEC_NONE         = 0,
    WHART_SEC_MIC32        = 1,
    WHART_SEC_MIC64        = 2,
    WHART_SEC_ENC_MIC32    = 3,
    WHART_SEC_ENC_MIC64    = 4
} whart_security_level_t;

/* Key type identifiers */
typedef enum {
    HART_KEY_JOIN       = 0,
    HART_KEY_NETWORK    = 1,
    HART_KEY_SESSION    = 2,
    HART_KEY_DATA_LINK  = 3
} hart_key_type_t;

/* ============================================================
 * L1: Security Data Structures
 * ============================================================ */

/** AES-128 key (16 bytes = 128 bits) */
typedef struct {
    uint8_t bytes[HART_AES_KEY_LEN];
} hart_aes_key_t;

/** AES state block (4x4 byte matrix in column-major order) */
typedef struct {
    uint8_t state[4][4];
} hart_aes_state_t;

/** AES expanded key schedule (11 round keys of 16 bytes each) */
typedef struct {
    uint8_t round_keys[11][16];
} hart_aes_key_schedule_t;

/** CCM* nonce: 13 bytes = ASN(4) + src_addr(2) + dst_addr(2) + counter(4) + reserved(1) */
typedef struct {
    uint32_t asn;
    uint16_t src_addr;
    uint16_t dst_addr;
    uint32_t counter;
    uint8_t  reserved;
} whart_ccm_nonce_t;

/** CCM* authenticated encryption context */
typedef struct {
    hart_aes_key_t        key;
    whart_ccm_nonce_t     nonce;
    uint8_t               mic_len;
    uint8_t               a_data[32];
    uint8_t               a_data_len;
    uint8_t               auth_tag[HART_CCM_MIC_LEN];
    bool                  encrypt;
} whart_ccm_context_t;

/** CRC-16 context for iterative computation */
typedef struct {
    uint16_t crc;
    uint16_t polynomial;
    bool     reflected;
} hart_crc16_context_t;

/** Security session state for a device */
typedef struct {
    hart_aes_key_t join_key;
    hart_aes_key_t network_key;
    hart_aes_key_t session_key;
    hart_aes_key_t data_link_key;
    uint32_t       frame_counter_tx;
    uint32_t       frame_counter_rx;
    uint32_t       last_valid_asn;
    bool           join_authenticated;
    bool           session_established;
    whart_security_level_t active_level;
} hart_security_session_t;

/* ============================================================
 * L3: CRC-16-CCITT Computation
 * ============================================================ */

/**
 * @brief Initialize CRC-16-CCITT context.
 *
 * Uses polynomial x^16 + x^12 + x^5 + 1 (0x1021), initial value 0xFFFF.
 * This is the standard CRC used by HART for wired communication.
 *
 * Theorem: CRC with generator polynomial g(x) of degree k detects
 * all burst errors of length <= k. For CRC-16-CCITT (k=16), all
 * burst errors up to 16 bits are detected. Probability of missing
 * a random error pattern: 2^(-16) = 1.53e-5.
 *
 * Complexity: O(1)
 *
 * @param ctx  CRC context to initialize
 */
void hart_crc16_init(hart_crc16_context_t *ctx);

/**
 * @brief Update CRC-16 with a single byte.
 *
 * Uses table-driven computation with precomputed 256-entry lookup table.
 * Each byte: crc = (crc << 8) ^ table[(crc >> 8) ^ byte]
 *
 * Complexity: O(1) per byte
 *
 * @param ctx  CRC context
 * @param byte Input byte
 */
void hart_crc16_update(hart_crc16_context_t *ctx, uint8_t byte);

/**
 * @brief Update CRC-16 with a buffer of bytes.
 *
 * Complexity: O(n) for n bytes
 *
 * @param ctx  CRC context
 * @param data Input buffer
 * @param len  Number of bytes
 */
void hart_crc16_update_buffer(hart_crc16_context_t *ctx, const uint8_t *data, size_t len);

/**
 * @brief Finalize and return the CRC-16 value.
 *
 * Complexity: O(1)
 *
 * @param ctx CRC context
 * @return    16-bit CRC value
 */
uint16_t hart_crc16_finalize(hart_crc16_context_t *ctx);

/**
 * @brief One-shot CRC-16 computation over a buffer.
 *
 * Complexity: O(n)
 *
 * @param data Input buffer
 * @param len  Number of bytes
 * @return     16-bit CRC value
 */
uint16_t hart_crc16_compute(const uint8_t *data, size_t len);

/* ============================================================
 * L5: AES-128 Implementation
 * ============================================================ */

/**
 * @brief Expand AES-128 key into round key schedule.
 *
 * AES key schedule: generates 11 round keys (1 original + 10 derived)
 * from the 128-bit cipher key using Rijndael key schedule with
 * RotWord, SubWord, and Rcon operations.
 *
 * Complexity: O(1) for 128-bit key (fixed rounds)
 *
 * @param key       Input 128-bit key
 * @param schedule  Output: expanded key schedule
 */
void hart_aes_key_expand(const hart_aes_key_t *key, hart_aes_key_schedule_t *schedule);

/**
 * @brief AES-128 encrypt single 16-byte block (ECB mode primitive).
 *
 * Full AES-128 encryption: AddRoundKey, then 9 rounds of
 * SubBytes/ShiftRows/MixColumns/AddRoundKey, then final round
 * without MixColumns.
 *
 * Complexity: O(1) (fixed 10 rounds for AES-128)
 *
 * @param state    Input/output: 16-byte state block
 * @param schedule Expanded key schedule
 */
void hart_aes_encrypt_block(hart_aes_state_t *state, const hart_aes_key_schedule_t *schedule);

/**
 * @brief AES-128 decrypt single 16-byte block.
 *
 * Inverse cipher with InvSubBytes/InvShiftRows/InvMixColumns.
 *
 * Complexity: O(1)
 *
 * @param state    Input/output: 16-byte state block
 * @param schedule Expanded key schedule
 */
void hart_aes_decrypt_block(hart_aes_state_t *state, const hart_aes_key_schedule_t *schedule);

/**
 * @brief AES-128 CTR mode encrypt/decrypt (stream cipher).
 *
 * CTR mode generates keystream by encrypting counter blocks:
 *   keystream[i] = AES_ECB(key, nonce || counter++)
 *   ciphertext[i] = plaintext[i] XOR keystream[i]
 *
 * Decryption is identical (XOR is self-inverse).
 *
 * Complexity: O(n) for n bytes
 *
 * @param key       AES key
 * @param nonce     13-byte CCM* nonce
 * @param input     Plaintext or ciphertext
 * @param output    Ciphertext or plaintext (may alias input)
 * @param len       Data length in bytes
 */
void hart_aes_ctr_crypt(const hart_aes_key_t *key, const whart_ccm_nonce_t *nonce,
                         const uint8_t *input, uint8_t *output, size_t len);

/* ============================================================
 * L5: CCM* Authenticated Encryption
 * ============================================================ */

/**
 * @brief Initialize CCM* context for authenticated encryption.
 *
 * CCM* = CTR mode encryption + CBC-MAC authentication.
 * Used by WirelessHART for combined confidentiality + integrity.
 *
 * Complexity: O(1)
 *
 * @param ctx        CCM context to initialize
 * @param key        AES-128 session key
 * @param nonce      CCM* nonce (13 bytes)
 * @param mic_len    MIC length (0, 4, 8, or 16 bytes)
 * @param encrypt    true for encrypt+auth, false for decrypt+verify
 */
void whart_ccm_init(whart_ccm_context_t *ctx, const hart_aes_key_t *key,
                     const whart_ccm_nonce_t *nonce, uint8_t mic_len, bool encrypt);

/**
 * @brief Add authenticated (but not encrypted) data to CCM context.
 *
 * Auth-only data is integrity-protected but transmitted in clear.
 * Typically includes MAC header fields.
 *
 * Complexity: O(1) per call (data is buffered)
 *
 * @param ctx   CCM context
 * @param a_data Authentication-only data
 * @param len   Length of auth-only data
 */
void whart_ccm_add_auth_data(whart_ccm_context_t *ctx, const uint8_t *a_data, uint8_t len);

/**
 * @brief Process payload data through CCM (encrypt or decrypt).
 *
 * For encryption: encrypts payload and computes CBC-MAC over both
 * auth_data and encrypted payload.
 * For decryption: decrypts payload and verifies CBC-MAC.
 *
 * Complexity: O(n) for n bytes of payload
 *
 * @param ctx     CCM context
 * @param input   Plaintext (if encrypting) or ciphertext (if decrypting)
 * @param output  Ciphertext or plaintext
 * @param len     Payload length
 * @return        true if authentication tag matches (decryption only)
 */
bool whart_ccm_process_payload(whart_ccm_context_t *ctx, const uint8_t *input,
                                uint8_t *output, size_t len);

/**
 * @brief Finalize CCM and retrieve authentication tag.
 *
 * After processing all data, this computes the final CBC-MAC
 * and encrypts it to produce the authentication tag (MIC).
 *
 * Complexity: O(1)
 *
 * @param ctx      CCM context
 * @param mic_out  Output: authentication tag (MIC)
 * @param mic_len  Length of MIC to output
 */
void whart_ccm_finalize(whart_ccm_context_t *ctx, uint8_t *mic_out, uint8_t *mic_len);

/* ============================================================
 * L5: Key Management
 * ============================================================ */

/**
 * @brief Initialize a security session with join key.
 *
 * Sets up the initial security context using the network join key
 * provided during device commissioning.
 *
 * Complexity: O(1)
 *
 * @param session  Security session to initialize
 * @param join_key 16-byte join key (typically from device label)
 */
void hart_security_session_init(hart_security_session_t *session,
                                 const uint8_t *join_key);

/**
 * @brief Derive session key from network key using nonce material.
 *
 * Session key = AES-ECB(network_key, nonce_material)
 * where nonce_material includes device nickname and ASN.
 *
 * Complexity: O(1)
 *
 * @param session     Security session
 * @param nonce_data  Nonce material for key derivation
 * @param nonce_len   Length of nonce material
 */
void hart_security_derive_session_key(hart_security_session_t *session,
                                       const uint8_t *nonce_data, uint8_t nonce_len);

/**
 * @brief Verify MIC on a received frame.
 *
 * Recomputes CBC-MAC over the received frame and compares
 * with the appended MIC.
 *
 * Complexity: O(n) for n-byte frame
 *
 * @param session Security session with established key
 * @param data    Received frame data
 * @param len     Frame length (including MIC)
 * @param mic_len MIC length in bytes (4 for WirelessHART)
 * @return        true if MIC verifies
 */
bool hart_security_verify_mic(const hart_security_session_t *session,
                               const uint8_t *data, size_t len, uint8_t mic_len);

/**
 * @brief Check replay protection using ASN comparison.
 *
 * Rejects frames with ASN <= last_valid_asn, preventing replay
 * of previously captured frames. WirelessHART requires monotonically
 * increasing ASN within a session.
 *
 * Complexity: O(1)
 *
 * @param session   Security session
 * @param frame_asn ASN from received frame
 * @return          true if frame is not a replay
 */
bool hart_security_check_replay(hart_security_session_t *session,
                                 uint32_t frame_asn);

/**
 * @brief One-shot authenticated encryption of a WirelessHART frame.
 *
 * Full CCM* encrypt + authenticate pipeline for a complete DLPDU.
 *
 * Complexity: O(n) for n-byte payload
 *
 * @param session    Security session
 * @param pdu        DLPDU to protect (modified in-place with MIC appended)
 * @param sec_level  Security level to apply
 * @return           true on success
 */
bool whart_seal_dlpdut(hart_security_session_t *session, whart_dlpdut *pdu,
                        whart_security_level_t sec_level);

/**
 * @brief One-shot authenticated decryption of a WirelessHART frame.
 *
 * Full CCM* decrypt + verify pipeline for a complete DLPDU.
 *
 * Complexity: O(n) for n-byte payload
 *
 * @param session    Security session
 * @param pdu        DLPDU to verify and decrypt (modified in-place)
 * @param sec_level  Expected security level
 * @return           true if authentication succeeds
 */
bool whart_open_dlpdut(hart_security_session_t *session, whart_dlpdut *pdu,
                        whart_security_level_t sec_level);

#endif /* HART_SECURITY_H */
