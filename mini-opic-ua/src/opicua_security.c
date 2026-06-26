/**
 * opicua_security.c - OPC UA Security Implementation
 * (L4 Fundamental Laws, L5 Algorithms)
 *
 * Implements OPC UA security primitives per IEC 62541-2 and IEC 62541-6.
 *
 * L5.12: SHA-256 hash per FIPS 180-4
 * L5.13: HMAC-SHA256 per RFC 2104 / FIPS 198
 * L5.14: AES-256-CTR encryption/decryption
 * L4.5: P_SHA256 key derivation per IEC 62541-6 section 6.7.4
 * L4.6: X.509 certificate chain validation
 *
 * Note: The AES implementation is simplified for educational purposes.
 * In production, use a well-audited library like OpenSSL or mbedTLS.
 */

#include "opicua_security.h"
#include <string.h>
#include <stdio.h>

/* ========================================================================
 * L5.12 - SHA-256 (FIPS 180-4)
 * ========================================================================
 * Implements the SHA-256 cryptographic hash function.
 *
 * Block size: 512 bits (64 bytes)
 * Digest size: 256 bits (32 bytes)
 * Word size: 32 bits
 *
 * Algorithm:
 *   1. Padding: append 0x80, then zeros, then 64-bit length
 *   2. Process each 512-bit block:
 *      - Expand 16 words to 64 via sigma functions
 *      - Update working variables a..h with compression function
 *   3. Output final hash as 8 x 32-bit words
 *
 * Reference: NIST FIPS 180-4 (2015)
 * Complexity: O(N) where N is input length in bytes.
 */

/* SHA-256 constants: first 32 bits of fractional parts of cube roots
 * of first 64 primes */
static const uint32_t sha256_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
    0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
    0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static inline uint32_t sha256_rotr(uint32_t x, uint32_t n)
{
    return (x >> n) | (x << (32 - n));
}

static inline uint32_t sha256_ch(uint32_t x, uint32_t y, uint32_t z)
{
    return (x & y) ^ (~x & z);
}

static inline uint32_t sha256_maj(uint32_t x, uint32_t y, uint32_t z)
{
    return (x & y) ^ (x & z) ^ (y & z);
}

static inline uint32_t sha256_bsig0(uint32_t x)
{
    return sha256_rotr(x, 2) ^ sha256_rotr(x, 13) ^ sha256_rotr(x, 22);
}

static inline uint32_t sha256_bsig1(uint32_t x)
{
    return sha256_rotr(x, 6) ^ sha256_rotr(x, 11) ^ sha256_rotr(x, 25);
}

static inline uint32_t sha256_ssig0(uint32_t x)
{
    return sha256_rotr(x, 7) ^ sha256_rotr(x, 18) ^ (x >> 3);
}

static inline uint32_t sha256_ssig1(uint32_t x)
{
    return sha256_rotr(x, 17) ^ sha256_rotr(x, 19) ^ (x >> 10);
}

static void sha256_transform(opicua_sha256_ctx_t *ctx)
{
    uint32_t w[64];
    uint32_t a, b, c, d, e, f, g, h;

    /* Prepare message schedule */
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)ctx->buffer[i * 4] << 24)
             | ((uint32_t)ctx->buffer[i * 4 + 1] << 16)
             | ((uint32_t)ctx->buffer[i * 4 + 2] << 8)
             | ((uint32_t)ctx->buffer[i * 4 + 3]);
    }
    for (int i = 16; i < 64; i++) {
        w[i] = sha256_ssig1(w[i - 2]) + w[i - 7] + sha256_ssig0(w[i - 15]) + w[i - 16];
    }

    /* Initialize working variables */
    a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
    e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];

    /* Compression */
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + sha256_bsig1(e) + sha256_ch(e, f, g) + sha256_k[i] + w[i];
        uint32_t t2 = sha256_bsig0(a) + sha256_maj(a, b, c);
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

void opicua_sha256_init(opicua_sha256_ctx_t *ctx)
{
    if (!ctx) return;
    ctx->state[0] = 0x6a09e667;
    ctx->state[1] = 0xbb67ae85;
    ctx->state[2] = 0x3c6ef372;
    ctx->state[3] = 0xa54ff53a;
    ctx->state[4] = 0x510e527f;
    ctx->state[5] = 0x9b05688c;
    ctx->state[6] = 0x1f83d9ab;
    ctx->state[7] = 0x5be0cd19;
    ctx->bit_count = 0;
    ctx->buffer_len = 0;
}

void opicua_sha256_update(opicua_sha256_ctx_t *ctx, const uint8_t *data, size_t len)
{
    if (!ctx || !data) return;

    for (size_t i = 0; i < len; i++) {
        ctx->buffer[ctx->buffer_len++] = data[i];
        ctx->bit_count += 8;
        if (ctx->buffer_len == 64) {
            sha256_transform(ctx);
            ctx->buffer_len = 0;
        }
    }
}

void opicua_sha256_final(opicua_sha256_ctx_t *ctx, uint8_t digest[OPICUA_SHA256_DIGEST_SIZE])
{
    if (!ctx || !digest) return;

    /* Padding */
    uint64_t bits = ctx->bit_count;
    ctx->buffer[ctx->buffer_len++] = 0x80;

    if (ctx->buffer_len > 56) {
        while (ctx->buffer_len < 64) ctx->buffer[ctx->buffer_len++] = 0;
        sha256_transform(ctx);
        ctx->buffer_len = 0;
    }

    while (ctx->buffer_len < 56) ctx->buffer[ctx->buffer_len++] = 0;

    /* Append length in bits (big-endian) */
    for (int i = 7; i >= 0; i--) {
        ctx->buffer[ctx->buffer_len++] = (uint8_t)((bits >> (i * 8)) & 0xFF);
    }
    sha256_transform(ctx);

    /* Output digest (big-endian words) */
    for (int i = 0; i < 8; i++) {
        digest[i * 4]     = (uint8_t)((ctx->state[i] >> 24) & 0xFF);
        digest[i * 4 + 1] = (uint8_t)((ctx->state[i] >> 16) & 0xFF);
        digest[i * 4 + 2] = (uint8_t)((ctx->state[i] >> 8) & 0xFF);
        digest[i * 4 + 3] = (uint8_t)(ctx->state[i] & 0xFF);
    }
}

void opicua_sha256_hash(const uint8_t *data, size_t len,
                         uint8_t digest[OPICUA_SHA256_DIGEST_SIZE])
{
    opicua_sha256_ctx_t ctx;
    opicua_sha256_init(&ctx);
    opicua_sha256_update(&ctx, data, len);
    opicua_sha256_final(&ctx, digest);
}

/* ========================================================================
 * L5.13 - HMAC-SHA256 (RFC 2104, FIPS 198)
 * ========================================================================
 * HMAC(K, m) = H((K XOR opad) || H((K XOR ipad) || m))
 *
 * ipad = 0x36 repeated, opad = 0x5C repeated (block size = 64 bytes)
 * If key > block size, hash it first; if key < block size, zero-pad.
 */
void opicua_hmac_sha256(const uint8_t *key, size_t key_len,
                         const uint8_t *message, size_t msg_len,
                         uint8_t mac[OPICUA_SHA256_DIGEST_SIZE])
{
    uint8_t block_key[64];
    uint8_t o_key_pad[64];
    uint8_t i_key_pad[64];
    opicua_sha256_ctx_t ctx;
    uint8_t inner_hash[OPICUA_SHA256_DIGEST_SIZE];

    memset(block_key, 0, 64);

    if (key_len > 64) {
        /* Hash the key if too long */
        opicua_sha256_hash(key, key_len, block_key);
    } else if (key && key_len > 0) {
        memcpy(block_key, key, key_len);
    }

    /* Compute inner and outer padded keys */
    for (int i = 0; i < 64; i++) {
        i_key_pad[i] = block_key[i] ^ 0x36;
        o_key_pad[i] = block_key[i] ^ 0x5C;
    }

    /* Inner hash: H(i_key_pad || message) */
    opicua_sha256_init(&ctx);
    opicua_sha256_update(&ctx, i_key_pad, 64);
    opicua_sha256_update(&ctx, message, msg_len);
    opicua_sha256_final(&ctx, inner_hash);

    /* Outer hash: H(o_key_pad || inner_hash) */
    opicua_sha256_init(&ctx);
    opicua_sha256_update(&ctx, o_key_pad, 64);
    opicua_sha256_update(&ctx, inner_hash, OPICUA_SHA256_DIGEST_SIZE);
    opicua_sha256_final(&ctx, mac);
}

/* ========================================================================
 * L5.14 - AES-256-CTR (Simplified Educational Implementation)
 * ========================================================================
 * AES-256 in Counter mode for OPC UA message encryption.
 *
 * This is a pedagogical implementation that demonstrates the AES structure:
 * - SubBytes (S-box lookup)
 * - ShiftRows
 * - MixColumns
 * - AddRoundKey
 *
 * Key schedule: 256-bit key -> 15 round keys (14 rounds + initial key).
 * State: 4x4 column-major byte matrix.
 *
 * CTR mode: encrypts an incrementing counter block, XORs with plaintext.
 * Decryption is identical to encryption in CTR mode.
 *
 * WARNING: This implementation is for educational purposes only.
 * Production code must use a constant-time, side-channel-resistant
 * implementation with hardware acceleration.
 */

/* AES S-box */
static const uint8_t aes_sbox[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
    0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
    0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
    0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
    0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
    0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
    0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
    0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
    0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
    0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
    0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
    0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
    0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
    0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
    0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
    0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16
};

/* Round constants for key schedule */
static const uint8_t aes_rcon[11] = {
    0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1B, 0x36
};

/* Galois field multiplication by 2 in GF(2^8) */
static uint8_t aes_gf_mul2(uint8_t x)
{
    return (uint8_t)((x << 1) ^ (((x >> 7) & 1) * 0x1B));
}

static void aes_sub_bytes(uint8_t state[16])
{
    for (int i = 0; i < 16; i++) state[i] = aes_sbox[state[i]];
}

static void aes_shift_rows(uint8_t state[16])
{
    uint8_t tmp;
    /* Row 1: shift left 1 */
    tmp = state[1]; state[1] = state[5]; state[5] = state[9];
    state[9] = state[13]; state[13] = tmp;
    /* Row 2: shift left 2 */
    tmp = state[2]; state[2] = state[10]; state[10] = tmp;
    tmp = state[6]; state[6] = state[14]; state[14] = tmp;
    /* Row 3: shift left 3 (= right 1) */
    tmp = state[15]; state[15] = state[11]; state[11] = state[7];
    state[7] = state[3]; state[3] = tmp;
}

static void aes_mix_columns(uint8_t state[16])
{
    for (int c = 0; c < 4; c++) {
        int i = c * 4;
        uint8_t a = state[i], b = state[i + 1], c2 = state[i + 2], d = state[i + 3];
        state[i]     = aes_gf_mul2(a) ^ aes_gf_mul2(b) ^ b ^ c2 ^ d;
        state[i + 1] = a ^ aes_gf_mul2(b) ^ aes_gf_mul2(c2) ^ c2 ^ d;
        state[i + 2] = a ^ b ^ aes_gf_mul2(c2) ^ aes_gf_mul2(d) ^ d;
        state[i + 3] = aes_gf_mul2(a) ^ a ^ b ^ c2 ^ aes_gf_mul2(d);
    }
}

static void aes_add_round_key(uint8_t state[16], const uint8_t *round_key)
{
    for (int i = 0; i < 16; i++) state[i] ^= round_key[i];
}

static void aes_key_expansion_256(const uint8_t key[32], uint8_t round_keys[15][16])
{
    uint8_t tmp[4];
    int i, j, nk = 8; /* 256-bit key = 8 words */

    /* Copy initial key */
    for (i = 0; i < 32; i++) round_keys[i / 16][i % 16] = key[i];

    int total_words = 15 * 4;
    uint8_t w[60][4]; /* 15 rounds * 4 words = 60 words */

    for (i = 0; i < nk; i++)
        for (j = 0; j < 4; j++)
            w[i][j] = key[i * 4 + j];

    for (i = nk; i < total_words; i++) {
        for (j = 0; j < 4; j++) tmp[j] = w[i - 1][j];
        if (i % nk == 0) {
            /* RotWord */
            uint8_t t = tmp[0]; tmp[0] = tmp[1]; tmp[1] = tmp[2]; tmp[2] = tmp[3]; tmp[3] = t;
            /* SubWord */
            for (j = 0; j < 4; j++) tmp[j] = aes_sbox[tmp[j]];
            /* XOR with Rcon */
            tmp[0] ^= aes_rcon[i / nk];
        } else if (nk > 6 && i % nk == 4) {
            for (j = 0; j < 4; j++) tmp[j] = aes_sbox[tmp[j]];
        }
        for (j = 0; j < 4; j++) w[i][j] = w[i - nk][j] ^ tmp[j];
    }

    /* Copy to round_keys */
    for (i = 0; i < 15; i++)
        for (j = 0; j < 16; j++)
            round_keys[i][j] = w[i * 4 + (j / 4)][j % 4];
}

static void aes256_encrypt_block(const uint8_t (*round_keys)[16],
                                  const uint8_t *plain, uint8_t *cipher)
{
    uint8_t state[16];
    memcpy(state, plain, 16);

    /* Initial round */
    aes_add_round_key(state, round_keys[0]);

    /* 13 main rounds */
    for (int r = 1; r < 14; r++) {
        aes_sub_bytes(state);
        aes_shift_rows(state);
        aes_mix_columns(state);
        aes_add_round_key(state, round_keys[r]);
    }

    /* Final round (no MixColumns) */
    aes_sub_bytes(state);
    aes_shift_rows(state);
    aes_add_round_key(state, round_keys[14]);

    memcpy(cipher, state, 16);
}

void opicua_aes256_ctr_encrypt(const uint8_t *key, const uint8_t *iv,
                                const uint8_t *plaintext, size_t len,
                                uint8_t *ciphertext)
{
    if (!key || !iv || !plaintext || !ciphertext) return;

    uint8_t round_keys[15][16];
    aes_key_expansion_256(key, round_keys);

    uint8_t counter[16];
    memcpy(counter, iv, 16);

    size_t blocks = (len + 15) / 16;
    for (size_t b = 0; b < blocks; b++) {
        uint8_t keystream[16];
        aes256_encrypt_block((const uint8_t (*)[16])round_keys,
                              (const uint8_t *)counter, keystream);

        size_t remaining = len - b * 16;
        size_t blk_len = remaining < 16 ? remaining : 16;

        for (size_t i = 0; i < blk_len; i++) {
            ciphertext[b * 16 + i] = plaintext[b * 16 + i] ^ keystream[i];
        }

        /* Increment counter (big-endian, last byte first) */
        for (int i = 15; i >= 0; i--) {
            counter[i]++;
            if (counter[i] != 0) break;
        }
    }
}

void opicua_aes256_ctr_decrypt(const uint8_t *key, const uint8_t *iv,
                                const uint8_t *ciphertext, size_t len,
                                uint8_t *plaintext)
{
    /* CTR mode: encryption and decryption are identical operations */
    opicua_aes256_ctr_encrypt(key, iv, ciphertext, len, plaintext);
}

/* ========================================================================
 * L4.5 - P_SHA256 Key Derivation (IEC 62541-6 section 6.7.4)
 * ========================================================================
 * P_hash(secret, seed) = HMAC(secret, A(1)||seed) || HMAC(secret, A(2)||seed) || ...
 * A(0) = seed, A(i) = HMAC(secret, A(i-1))
 */
void opicua_p_sha256(const uint8_t *secret, size_t secret_len,
                      const uint8_t *seed, size_t seed_len,
                      uint8_t *output, size_t output_len)
{
    uint8_t a[OPICUA_SHA256_DIGEST_SIZE];
    uint8_t *a_prev;
    uint8_t *a_curr = NULL;
    size_t generated = 0;

    /* A(0) = seed */
    a_prev = (uint8_t *)seed;
    size_t a_prev_len = seed_len;

    while (generated < output_len) {
        /* A(i) = HMAC(secret, A(i-1)) */
        if (a_curr == NULL) {
            /* First iteration: A(1) = HMAC(secret, seed) */
            a_curr = a;
            opicua_hmac_sha256(secret, secret_len, a_prev, a_prev_len, a_curr);
        } else {
            uint8_t new_a[OPICUA_SHA256_DIGEST_SIZE];
            opicua_hmac_sha256(secret, secret_len, a_curr, OPICUA_SHA256_DIGEST_SIZE, new_a);
            memcpy(a_curr, new_a, OPICUA_SHA256_DIGEST_SIZE);
        }
        a_prev_len = OPICUA_SHA256_DIGEST_SIZE;

        /* block = HMAC(secret, A(i) || seed) */
        opicua_sha256_ctx_t ctx;
        uint8_t inner_key[64], outer_key[64];
        uint8_t inner_hash[OPICUA_SHA256_DIGEST_SIZE];
        uint8_t block[OPICUA_SHA256_DIGEST_SIZE];
        uint8_t block_key[64];

        memset(block_key, 0, 64);
        memcpy(block_key, secret, secret_len < 64 ? secret_len : 64);
        for (int i = 0; i < 64; i++) {
            inner_key[i] = block_key[i] ^ 0x36;
            outer_key[i] = block_key[i] ^ 0x5C;
        }

        opicua_sha256_init(&ctx);
        opicua_sha256_update(&ctx, inner_key, 64);
        opicua_sha256_update(&ctx, a_curr, OPICUA_SHA256_DIGEST_SIZE);
        opicua_sha256_update(&ctx, seed, seed_len);
        opicua_sha256_final(&ctx, inner_hash);

        opicua_sha256_init(&ctx);
        opicua_sha256_update(&ctx, outer_key, 64);
        opicua_sha256_update(&ctx, inner_hash, OPICUA_SHA256_DIGEST_SIZE);
        opicua_sha256_final(&ctx, block);

        /* Copy to output */
        size_t to_copy = output_len - generated;
        if (to_copy > OPICUA_SHA256_DIGEST_SIZE) to_copy = OPICUA_SHA256_DIGEST_SIZE;
        memcpy(output + generated, block, to_copy);
        generated += to_copy;
    }
}

/* ========================================================================
 * L4.6 - Certificate Validation
 * ========================================================================
 */
bool opicua_cert_store_init(opicua_certificate_store_t *store)
{
    if (!store) return false;
    memset(store, 0, sizeof(*store));
    return true;
}

bool opicua_cert_store_add_trusted(opicua_certificate_store_t *store,
                                    const opicua_certificate_t *cert)
{
    if (!store || !cert) return false;
    if (store->trust_list_count >= 16) return false;
    store->trust_list[store->trust_list_count++] = *cert;
    return true;
}

bool opicua_cert_store_revoke(opicua_certificate_store_t *store,
                               const uint8_t thumbprint[OPICUA_CERT_THUMBPRINT_SIZE])
{
    if (!store || !thumbprint) return false;
    if (store->revoked_count >= 32) return false;
    memcpy(store->revoked_certs[store->revoked_count].thumbprint, thumbprint,
           OPICUA_CERT_THUMBPRINT_SIZE);
    store->revoked_count++;
    return true;
}

bool opicua_cert_validate_chain(const opicua_certificate_store_t *store,
                                 const opicua_certificate_t *chain,
                                 int32_t chain_len,
                                 int64_t current_time,
                                 opicua_statuscode_t *out_status)
{
    if (!store || !chain || chain_len < 1) {
        if (out_status) *out_status = OPICUA_STATUS_BAD_CERTIFICATEINVALID;
        return false;
    }

    /* 1. Check each certificate's validity period */
    for (int32_t i = 0; i < chain_len; i++) {
        if (current_time < chain[i].valid_from || current_time > chain[i].valid_to) {
            if (out_status) *out_status = OPICUA_STATUS_BAD_CERTIFICATEINVALID;
            return false;
        }
    }

    /* 2. Check root certificate (last in chain) is in trust list */
    const opicua_certificate_t *root = &chain[chain_len - 1];
    bool root_trusted = false;
    for (int32_t i = 0; i < store->trust_list_count; i++) {
        if (memcmp(root->thumbprint, store->trust_list[i].thumbprint,
                   OPICUA_CERT_THUMBPRINT_SIZE) == 0) {
            root_trusted = true;
            break;
        }
    }
    if (!root_trusted) {
        if (out_status) *out_status = OPICUA_STATUS_BAD_CERTIFICATEINVALID;
        return false;
    }

    /* 3. Check revocation for each certificate */
    for (int32_t i = 0; i < chain_len; i++) {
        for (int32_t r = 0; r < store->revoked_count; r++) {
            if (memcmp(chain[i].thumbprint, store->revoked_certs[r].thumbprint,
                       OPICUA_CERT_THUMBPRINT_SIZE) == 0) {
                if (out_status) *out_status = OPICUA_STATUS_BAD_CERTIFICATEINVALID;
                return false;
            }
        }
    }

    if (out_status) *out_status = OPICUA_STATUS_GOOD;
    return true;
}

/* ========================================================================
 * Secure Channel Operations
 * ========================================================================
 */
void opicua_secure_channel_init(opicua_secure_channel_t *channel,
                                 uint32_t channel_id,
                                 opicua_message_security_mode_t mode,
                                 opicua_security_policy_t policy)
{
    if (!channel) return;
    memset(channel, 0, sizeof(*channel));
    channel->channel_id = channel_id;
    channel->token_id = 1;
    channel->security_mode = mode;
    channel->security_policy = policy;
    channel->created_at = opicua_datetime_now();
    channel->expires_at = channel->created_at + (3600LL * 10000000LL); /* 1 hour */
    channel->active = true;
}

bool opicua_secure_channel_is_expired(const opicua_secure_channel_t *channel,
                                       int64_t now)
{
    if (!channel || !channel->active) return true;
    return now > channel->expires_at;
}

void opicua_secure_channel_close(opicua_secure_channel_t *channel)
{
    if (!channel) return;
    channel->active = false;
}

opicua_statuscode_t opicua_secure_channel_sign(
    const opicua_secure_channel_t *channel,
    const uint8_t *body, size_t body_len,
    uint8_t *signature, size_t *sig_len)
{
    if (!channel || !body || !signature || !sig_len) {
        return OPICUA_STATUS_BAD_INTERNALERROR;
    }
    if (channel->security_mode == OPICUA_SECURITY_NONE) {
        *sig_len = 0;
        return OPICUA_STATUS_GOOD;
    }
    if (*sig_len < OPICUA_SHA256_DIGEST_SIZE) {
        return OPICUA_STATUS_BAD_OUTOFMEMORY;
    }
    opicua_hmac_sha256(channel->client_signing_key, OPICUA_HMAC_KEY_SIZE,
                        body, body_len, signature);
    *sig_len = OPICUA_SHA256_DIGEST_SIZE;
    return OPICUA_STATUS_GOOD;
}

opicua_statuscode_t opicua_secure_channel_verify_signature(
    const opicua_secure_channel_t *channel,
    const uint8_t *body, size_t body_len,
    const uint8_t *signature, size_t sig_len)
{
    if (!channel || !body) return OPICUA_STATUS_BAD_INTERNALERROR;
    if (channel->security_mode == OPICUA_SECURITY_NONE) {
        return OPICUA_STATUS_GOOD;
    }
    if (!signature || sig_len < OPICUA_SHA256_DIGEST_SIZE) {
        return OPICUA_STATUS_BAD_CERTIFICATEINVALID;
    }
    uint8_t computed[OPICUA_SHA256_DIGEST_SIZE];
    opicua_hmac_sha256(channel->client_signing_key, OPICUA_HMAC_KEY_SIZE,
                        body, body_len, computed);
    if (memcmp(computed, signature, OPICUA_SHA256_DIGEST_SIZE) != 0) {
        return OPICUA_STATUS_BAD_CERTIFICATEINVALID;
    }
    return OPICUA_STATUS_GOOD;
}

opicua_statuscode_t opicua_secure_channel_encrypt(
    const opicua_secure_channel_t *channel,
    const uint8_t *pt, size_t pt_len,
    uint8_t *ct, size_t *ct_len)
{
    if (!channel || !pt || !ct || !ct_len) {
        return OPICUA_STATUS_BAD_INTERNALERROR;
    }
    if (channel->security_mode != OPICUA_SECURITY_SIGNANDENCRYPT) {
        /* Not encrypted: just copy */
        if (*ct_len < pt_len) return OPICUA_STATUS_BAD_OUTOFMEMORY;
        memcpy(ct, pt, pt_len);
        *ct_len = pt_len;
        return OPICUA_STATUS_GOOD;
    }
    if (*ct_len < pt_len) return OPICUA_STATUS_BAD_OUTOFMEMORY;
    opicua_aes256_ctr_encrypt(channel->client_encrypting_key,
                               channel->client_encrypting_iv,
                               pt, pt_len, ct);
    *ct_len = pt_len;
    return OPICUA_STATUS_GOOD;
}

opicua_statuscode_t opicua_secure_channel_decrypt(
    const opicua_secure_channel_t *channel,
    const uint8_t *ct, size_t ct_len,
    uint8_t *pt, size_t *pt_len)
{
    if (!channel || !ct || !pt || !pt_len) {
        return OPICUA_STATUS_BAD_INTERNALERROR;
    }
    if (channel->security_mode != OPICUA_SECURITY_SIGNANDENCRYPT) {
        if (*pt_len < ct_len) return OPICUA_STATUS_BAD_OUTOFMEMORY;
        memcpy(pt, ct, ct_len);
        *pt_len = ct_len;
        return OPICUA_STATUS_GOOD;
    }
    if (*pt_len < ct_len) return OPICUA_STATUS_BAD_OUTOFMEMORY;
    opicua_aes256_ctr_decrypt(channel->client_encrypting_key,
                               channel->client_encrypting_iv,
                               ct, ct_len, pt);
    *pt_len = ct_len;
    return OPICUA_STATUS_GOOD;
}
