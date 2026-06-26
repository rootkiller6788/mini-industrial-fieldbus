/**
 * opicua_security.h - OPC UA Security Layer (L2, L4, L5)
 *
 * OPC UA security layers:
 *   Transport layer:    UA-TCP with optional TLS
 *   Secure channel:     Application-layer encryption
 *   Session:            User authentication
 *
 * L2: Security modes (None, Sign, SignAndEncrypt), security policies
 * L4: Certificate chain validation, key derivation rules
 * L5: SHA-256, HMAC, AES-CTR implementations
 *
 * Reference: IEC 62541-2:2020 "Security"
 */

#ifndef OPICUA_SECURITY_H
#define OPICUA_SECURITY_H

#include "opicua_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPICUA_SHA256_DIGEST_SIZE    32
#define OPICUA_HMAC_KEY_SIZE         32
#define OPICUA_AES_BLOCK_SIZE        16
#define OPICUA_AES_KEY_SIZE_128      16
#define OPICUA_AES_KEY_SIZE_256      32
#define OPICUA_NONCE_SIZE            32
#define OPICUA_CERT_THUMBPRINT_SIZE  20
#define OPICUA_MAX_CERT_CHAIN_LEN    8

/* Secure Channel */
typedef struct {
    uint32_t channel_id;
    uint32_t token_id;
    opicua_message_security_mode_t security_mode;
    opicua_security_policy_t security_policy;
    uint8_t client_signing_key[OPICUA_HMAC_KEY_SIZE];
    uint8_t server_signing_key[OPICUA_HMAC_KEY_SIZE];
    uint8_t client_encrypting_key[OPICUA_AES_KEY_SIZE_256];
    uint8_t server_encrypting_key[OPICUA_AES_KEY_SIZE_256];
    uint8_t client_encrypting_iv[OPICUA_AES_BLOCK_SIZE];
    uint8_t server_encrypting_iv[OPICUA_AES_BLOCK_SIZE];
    int64_t created_at;
    int64_t expires_at;
    bool active;
} opicua_secure_channel_t;

/* ---- L5.12 - SHA-256 (FIPS 180-4) ---- */
typedef struct {
    uint32_t state[8];
    uint64_t bit_count;
    uint8_t buffer[64];
    size_t buffer_len;
} opicua_sha256_ctx_t;

void opicua_sha256_init(opicua_sha256_ctx_t *ctx);
void opicua_sha256_update(opicua_sha256_ctx_t *ctx, const uint8_t *data, size_t len);
void opicua_sha256_final(opicua_sha256_ctx_t *ctx, uint8_t digest[OPICUA_SHA256_DIGEST_SIZE]);
void opicua_sha256_hash(const uint8_t *data, size_t len,
                         uint8_t digest[OPICUA_SHA256_DIGEST_SIZE]);

/* ---- L5.13 - HMAC-SHA256 (RFC 2104, FIPS 198) ---- */
void opicua_hmac_sha256(const uint8_t *key, size_t key_len,
                         const uint8_t *message, size_t msg_len,
                         uint8_t mac[OPICUA_SHA256_DIGEST_SIZE]);

/* ---- L5.14 - AES-256-CTR ---- */
void opicua_aes256_ctr_encrypt(const uint8_t *key, const uint8_t *iv,
                                const uint8_t *plaintext, size_t len,
                                uint8_t *ciphertext);
void opicua_aes256_ctr_decrypt(const uint8_t *key, const uint8_t *iv,
                                const uint8_t *ciphertext, size_t len,
                                uint8_t *plaintext);

/* ---- L4.5 - Key Derivation P_SHA256 (IEC 62541-6 section 6.7.4) ---- */
void opicua_p_sha256(const uint8_t *secret, size_t secret_len,
                      const uint8_t *seed, size_t seed_len,
                      uint8_t *output, size_t output_len);

/* ---- L4.6 - Certificate Store and Validation ---- */
typedef struct {
    uint8_t thumbprint[OPICUA_CERT_THUMBPRINT_SIZE];
    int64_t valid_from;
    int64_t valid_to;
    char subject[OPICUA_MAX_STRING_LEN];
    char issuer[OPICUA_MAX_STRING_LEN];
    bool is_self_signed;
} opicua_certificate_t;

typedef struct {
    opicua_certificate_t trust_list[16];
    int32_t trust_list_count;
    opicua_certificate_t revoked_certs[32];
    int32_t revoked_count;
} opicua_certificate_store_t;

bool opicua_cert_store_init(opicua_certificate_store_t *store);
bool opicua_cert_store_add_trusted(opicua_certificate_store_t *store,
                                    const opicua_certificate_t *cert);
bool opicua_cert_store_revoke(opicua_certificate_store_t *store,
                               const uint8_t thumbprint[OPICUA_CERT_THUMBPRINT_SIZE]);
bool opicua_cert_validate_chain(const opicua_certificate_store_t *store,
                                 const opicua_certificate_t *chain,
                                 int32_t chain_len, int64_t current_time,
                                 opicua_statuscode_t *out_status);

/* ---- Secure Channel Message Operations ---- */
opicua_statuscode_t opicua_secure_channel_sign(const opicua_secure_channel_t *channel,
                                                const uint8_t *body, size_t body_len,
                                                uint8_t *signature, size_t *sig_len);
opicua_statuscode_t opicua_secure_channel_verify_signature(
    const opicua_secure_channel_t *channel, const uint8_t *body, size_t body_len,
    const uint8_t *signature, size_t sig_len);
opicua_statuscode_t opicua_secure_channel_encrypt(const opicua_secure_channel_t *channel,
                                                   const uint8_t *pt, size_t pt_len,
                                                   uint8_t *ct, size_t *ct_len);
opicua_statuscode_t opicua_secure_channel_decrypt(const opicua_secure_channel_t *channel,
                                                   const uint8_t *ct, size_t ct_len,
                                                   uint8_t *pt, size_t *pt_len);

/* Channel management */
void opicua_secure_channel_init(opicua_secure_channel_t *channel,
                                 uint32_t channel_id,
                                 opicua_message_security_mode_t mode,
                                 opicua_security_policy_t policy);
bool opicua_secure_channel_is_expired(const opicua_secure_channel_t *channel, int64_t now);
void opicua_secure_channel_close(opicua_secure_channel_t *channel);

#ifdef __cplusplus
}
#endif

#endif /* OPICUA_SECURITY_H */
