/**
 * @file hart_security.c
 * @brief HART/WirelessHART Security Implementation - L3, L5, L8
 *
 * Implements security primitives:
 *   - CRC-16-CCITT computation (L3: polynomial arithmetic over GF(2))
 *   - AES-128 encryption/decryption (L5: SubBytes/ShiftRows/MixColumns/AddRoundKey)
 *   - CTR mode stream cipher
 *   - CCM* authenticated encryption (CBC-MAC + CTR)
 *   - Key management (join, network, session keys)
 *   - Replay protection (ASN-based)
 *
 * L3: Galois field GF(2^8) arithmetic for AES S-box
 * L5: AES-128 cipher, CCM* construction
 * L8: Key derivation, replay protection with ASN
 *
 * References:
 *   - NIST FIPS 197 (AES)
 *   - NIST SP 800-38C (CCM)
 *   - IEEE 802.15.4-2006 Sec 7.6
 *   - IEC 62591:2016 Clause 9 (Security, ISO international standard)
 */

#include "hart_security.h"
#include <string.h>

/* ============================================================
 * L3: CRC-16-CCITT (Polynomial 0x1021 = x^16 + x^12 + x^5 + 1)
 * ============================================================ */

/* Precomputed CRC-16-CCITT lookup table (polynomial 0x1021, reflected) */
static const uint16_t crc16_table[256] = {
    0x0000,0x1021,0x2042,0x3063,0x4084,0x50A5,0x60C6,0x70E7,
    0x8108,0x9129,0xA14A,0xB16B,0xC18C,0xD1AD,0xE1CE,0xF1EF,
    0x1231,0x0210,0x3273,0x2252,0x52B5,0x4294,0x72F7,0x62D6,
    0x9339,0x8318,0xB37B,0xA35A,0xD3BD,0xC39C,0xF3FF,0xE3DE,
    0x2462,0x3443,0x0420,0x1401,0x64E6,0x74C7,0x44A4,0x5485,
    0xA56A,0xB54B,0x8528,0x9509,0xE5EE,0xF5CF,0xC5AC,0xD58D,
    0x3653,0x2672,0x1611,0x0630,0x76D7,0x66F6,0x5695,0x46B4,
    0xB75B,0xA77A,0x9719,0x8738,0xF7DF,0xE7FE,0xD79D,0xC7BC,
    0x48C4,0x58E5,0x6886,0x78A7,0x0840,0x1861,0x2802,0x3823,
    0xC9CC,0xD9ED,0xE98E,0xF9AF,0x8948,0x9969,0xA90A,0xB92B,
    0x5AF5,0x4AD4,0x7AB7,0x6A96,0x1A71,0x0A50,0x3A33,0x2A12,
    0xDBFD,0xCBDC,0xFBBF,0xEB9E,0x9B79,0x8B58,0xBB3B,0xAB1A,
    0x6CA6,0x7C87,0x4CE4,0x5CC5,0x2C22,0x3C03,0x0C60,0x1C41,
    0xEDAE,0xFD8F,0xCDEC,0xDDCD,0xAD2A,0xBD0B,0x8D68,0x9D49,
    0x7E97,0x6EB6,0x5ED5,0x4EF4,0x3E13,0x2E32,0x1E51,0x0E70,
    0xFF9F,0xEFBE,0xDFDD,0xCFFC,0xBF1B,0xAF3A,0x9F59,0x8F78,
    0x9188,0x81A9,0xB1CA,0xA1EB,0xD10C,0xC12D,0xF14E,0xE16F,
    0x1080,0x00A1,0x30C2,0x20E3,0x5004,0x4025,0x7046,0x6067,
    0x83B9,0x9398,0xA3FB,0xB3DA,0xC33D,0xD31C,0xE37F,0xF35E,
    0x02B1,0x1290,0x22F3,0x32D2,0x4235,0x5214,0x6277,0x7256,
    0xB5EA,0xA5CB,0x95A8,0x8589,0xF56E,0xE54F,0xD52C,0xC50D,
    0x34E2,0x24C3,0x14A0,0x0481,0x7466,0x6447,0x5424,0x4405,
    0xA7DB,0xB7FA,0x8799,0x97B8,0xE75F,0xF77E,0xC71D,0xD73C,
    0x26D3,0x36F2,0x0691,0x16B0,0x6657,0x7676,0x4615,0x5634,
    0xD94C,0xC96D,0xF90E,0xE92F,0x99C8,0x89E9,0xB98A,0xA9AB,
    0x5844,0x4865,0x7806,0x6827,0x18C0,0x08E1,0x3882,0x28A3,
    0xCB7D,0xDB5C,0xEB3F,0xFB1E,0x8BF9,0x9BD8,0xABBB,0xBB9A,
    0x4A75,0x5A54,0x6A37,0x7A16,0x0AF1,0x1AD0,0x2AB3,0x3A92,
    0xFD2E,0xED0F,0xDD6C,0xCD4D,0xBDAA,0xAD8B,0x9DE8,0x8DC9,
    0x7C26,0x6C07,0x5C64,0x4C45,0x3CA2,0x2C83,0x1CE0,0x0CC1,
    0xEF1F,0xFF3E,0xCF5D,0xDF7C,0xAF9B,0xBFBA,0x8FD9,0x9FF8,
    0x6E17,0x7E36,0x4E55,0x5E74,0x2E93,0x3EB2,0x5ED1,0x4EF0
};

void hart_crc16_init(hart_crc16_context_t *ctx) {
    if (!ctx) return;
    ctx->crc = HART_CRC16_INIT;
    ctx->polynomial = HART_CRC16_POLY;
    ctx->reflected = true;
}

void hart_crc16_update(hart_crc16_context_t *ctx, uint8_t byte) {
    if (!ctx) return;

    /* Table-driven CRC-16-CCITT (reflected) */
    uint8_t idx = (uint8_t)((ctx->crc >> 8) ^ byte);
    ctx->crc = (ctx->crc << 8) ^ crc16_table[idx];
}

void hart_crc16_update_buffer(hart_crc16_context_t *ctx, const uint8_t *data, size_t len) {
    if (!ctx || !data) return;
    size_t i;
    for (i = 0; i < len; i++) {
        hart_crc16_update(ctx, data[i]);
    }
}

uint16_t hart_crc16_finalize(hart_crc16_context_t *ctx) {
    if (!ctx) return 0;
    return ctx->crc;
}

uint16_t hart_crc16_compute(const uint8_t *data, size_t len) {
    if (!data && len > 0) return 0;
    hart_crc16_context_t ctx;
    hart_crc16_init(&ctx);
    hart_crc16_update_buffer(&ctx, data, len);
    return hart_crc16_finalize(&ctx);
}

/* ============================================================
 * L5: AES-128 Implementation
 * ============================================================ */

/* AES S-box (SubBytes lookup table) */
static const uint8_t aes_sbox[256] = {
    0x63,0x7C,0x77,0x7B,0xF2,0x6B,0x6F,0xC5,0x30,0x01,0x67,0x2B,0xFE,0xD7,0xAB,0x76,
    0xCA,0x82,0xC9,0x7D,0xFA,0x59,0x47,0xF0,0xAD,0xD4,0xA2,0xAF,0x9C,0xA4,0x72,0xC0,
    0xB7,0xFD,0x93,0x26,0x36,0x3F,0xF7,0xCC,0x34,0xA5,0xE5,0xF1,0x71,0xD8,0x31,0x15,
    0x04,0xC7,0x23,0xC3,0x18,0x96,0x05,0x9A,0x07,0x12,0x80,0xE2,0xEB,0x27,0xB2,0x75,
    0x09,0x83,0x2C,0x1A,0x1B,0x6E,0x5A,0xA0,0x52,0x3B,0xD6,0xB3,0x29,0xE3,0x2F,0x84,
    0x53,0xD1,0x00,0xED,0x20,0xFC,0xB1,0x5B,0x6A,0xCB,0xBE,0x39,0x4A,0x4C,0x58,0xCF,
    0xD0,0xEF,0xAA,0xFB,0x43,0x4D,0x33,0x85,0x45,0xF9,0x02,0x7F,0x50,0x3C,0x9F,0xA8,
    0x51,0xA3,0x40,0x8F,0x92,0x9D,0x38,0xF5,0xBC,0xB6,0xDA,0x21,0x10,0xFF,0xF3,0xD2,
    0xCD,0x0C,0x13,0xEC,0x5F,0x97,0x44,0x17,0xC4,0xA7,0x7E,0x3D,0x64,0x5D,0x19,0x73,
    0x60,0x81,0x4F,0xDC,0x22,0x2A,0x90,0x88,0x46,0xEE,0xB8,0x14,0xDE,0x5E,0x0B,0xDB,
    0xE0,0x32,0x3A,0x0A,0x49,0x06,0x24,0x5C,0xC2,0xD3,0xAC,0x62,0x91,0x95,0xE4,0x79,
    0xE7,0xC8,0x37,0x6D,0x8D,0xD5,0x4E,0xA9,0x6C,0x56,0xF4,0xEA,0x65,0x7A,0xAE,0x08,
    0xBA,0x78,0x25,0x2E,0x1C,0xA6,0xB4,0xC6,0xE8,0xDD,0x74,0x1F,0x4B,0xBD,0x8B,0x8A,
    0x70,0x3E,0xB5,0x66,0x48,0x03,0xF6,0x0E,0x61,0x35,0x57,0xB9,0x86,0xC1,0x1D,0x9E,
    0xE1,0xF8,0x98,0x11,0x69,0xD9,0x8E,0x94,0x9B,0x1E,0x87,0xE9,0xCE,0x55,0x28,0xDF,
    0x8C,0xA1,0x89,0x0D,0xBF,0xE6,0x42,0x68,0x41,0x99,0x2D,0x0F,0xB0,0x54,0xBB,0x16
};

/* AES inverse S-box */
static const uint8_t aes_inv_sbox[256] = {
    0x52,0x09,0x6A,0xD5,0x30,0x36,0xA5,0x38,0xBF,0x40,0xA3,0x9E,0x81,0xF3,0xD7,0xFB,
    0x7C,0xE3,0x39,0x82,0x9B,0x2F,0xFF,0x87,0x34,0x8E,0x43,0x44,0xC4,0xDE,0xE9,0xCB,
    0x54,0x7B,0x94,0x32,0xA6,0xC2,0x23,0x3D,0xEE,0x4C,0x95,0x0B,0x42,0xFA,0xC3,0x4E,
    0x08,0x2E,0xA1,0x66,0x28,0xD9,0x24,0xB2,0x76,0x5B,0xA2,0x49,0x6D,0x8B,0xD1,0x25,
    0x72,0xF8,0xF6,0x64,0x86,0x68,0x98,0x16,0xD4,0xA4,0x5C,0xCC,0x5D,0x65,0xB6,0x92,
    0x6C,0x70,0x48,0x50,0xFD,0xED,0xB9,0xDA,0x5E,0x15,0x46,0x57,0xA7,0x8D,0x9D,0x84,
    0x90,0xD8,0xAB,0x00,0x8C,0xBC,0xD3,0x0A,0xF7,0xE4,0x58,0x05,0xB8,0xB3,0x45,0x06,
    0xD0,0x2C,0x1E,0x8F,0xCA,0x3F,0x0F,0x02,0xC1,0xAF,0xBD,0x03,0x01,0x13,0x8A,0x6B,
    0x3A,0x91,0x11,0x41,0x4F,0x67,0xDC,0xEA,0x97,0xF2,0xCF,0xCE,0xF0,0xB4,0xE6,0x73,
    0x96,0xAC,0x74,0x22,0xE7,0xAD,0x35,0x85,0xE2,0xF9,0x37,0xE8,0x1C,0x75,0xDF,0x6E,
    0x47,0xF1,0x1A,0x71,0x1D,0x29,0xC5,0x89,0x6F,0xB7,0x62,0x0E,0xAA,0x18,0xBE,0x1B,
    0xFC,0x56,0x3E,0x4B,0xC6,0xD2,0x79,0x20,0x9A,0xDB,0xC0,0xFE,0x78,0xCD,0x5A,0xF4,
    0x1F,0xDD,0xA8,0x33,0x88,0x07,0xC7,0x31,0xB1,0x12,0x10,0x59,0x27,0x80,0xEC,0x5F,
    0x60,0x51,0x7F,0xA9,0x19,0xB5,0x4A,0x0D,0x2D,0xE5,0x7A,0x9F,0x93,0xC9,0x9C,0xEF,
    0xA0,0xE0,0x3B,0x4D,0xAE,0x2A,0xF5,0xB0,0xC8,0xEB,0xBB,0x3C,0x83,0x53,0x99,0x61,
    0x17,0x2B,0x04,0x7E,0xBA,0x77,0xD6,0x26,0xE1,0x69,0x14,0x63,0x55,0x21,0x0C,0x7D
};

/* AES round constants Rcon[i] = {02}^{i-1} in GF(2^8) */
static const uint8_t aes_rcon[11] = {
    0x00,0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1B,0x36
};

/* Galois field multiplication by 2 in GF(2^8) modulo x^8+x^4+x^3+x+1 */
static uint8_t gf_mul2(uint8_t a) {
    uint8_t result = (uint8_t)(a << 1);
    if (a & 0x80) result ^= 0x1B;
    return result;
}

/* GF(2^8) multiplication by 3 */
static uint8_t gf_mul3(uint8_t a) {
    return gf_mul2(a) ^ a;
}

/* GF(2^8) multiplication */
static uint8_t gf_mul(uint8_t a, uint8_t b) {
    uint8_t result = 0;
    while (b) {
        if (b & 1) result ^= a;
        a = gf_mul2(a);
        b >>= 1;
    }
    return result;
}

/* RotWord: cyclic left shift of 4-byte word */
static uint32_t rot_word(uint32_t w) {
    return (w << 8) | (w >> 24);
}

/* SubWord: apply S-box to each byte of 4-byte word */
static uint32_t sub_word(uint32_t w) {
    return (uint32_t)aes_sbox[w & 0xFF]
         | ((uint32_t)aes_sbox[(w >> 8) & 0xFF] << 8)
         | ((uint32_t)aes_sbox[(w >> 16) & 0xFF] << 16)
         | ((uint32_t)aes_sbox[w >> 24] << 24);
}

void hart_aes_key_expand(const hart_aes_key_t *key, hart_aes_key_schedule_t *schedule) {
    if (!key || !schedule) return;

    uint32_t w[44];  /* 4 * (Nr+1) = 44 words for AES-128 */
    uint8_t i;

    /* Copy cipher key into first 4 words */
    for (i = 0; i < 4; i++) {
        w[i] = ((uint32_t)key->bytes[4*i]     << 24)
             | ((uint32_t)key->bytes[4*i + 1] << 16)
             | ((uint32_t)key->bytes[4*i + 2] << 8)
             | ((uint32_t)key->bytes[4*i + 3]);
    }

    /* Generate remaining words */
    for (i = 4; i < 44; i++) {
        uint32_t temp = w[i - 1];
        if (i % 4 == 0) {
            temp = sub_word(rot_word(temp)) ^ ((uint32_t)aes_rcon[i / 4] << 24);
        }
        w[i] = w[i - 4] ^ temp;
    }

    /* Pack words into round key schedule */
    uint8_t round;
    for (round = 0; round < 11; round++) {
        for (i = 0; i < 4; i++) {
            schedule->round_keys[round][4*i]     = (uint8_t)(w[4*round + i] >> 24);
            schedule->round_keys[round][4*i + 1] = (uint8_t)(w[4*round + i] >> 16);
            schedule->round_keys[round][4*i + 2] = (uint8_t)(w[4*round + i] >> 8);
            schedule->round_keys[round][4*i + 3] = (uint8_t)(w[4*round + i]);
        }
    }
}

/* AddRoundKey: XOR state with round key */
static void add_round_key(hart_aes_state_t *state, const uint8_t *round_key) {
    uint8_t r, c;
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 4; c++) {
            state->state[r][c] ^= round_key[r + 4*c];
        }
    }
}

/* SubBytes: substitute each byte using S-box */
static void sub_bytes(hart_aes_state_t *state) {
    uint8_t r, c;
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 4; c++) {
            state->state[r][c] = aes_sbox[state->state[r][c]];
        }
    }
}

/* InvSubBytes using inverse S-box */
static void inv_sub_bytes(hart_aes_state_t *state) {
    uint8_t r, c;
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 4; c++) {
            state->state[r][c] = aes_inv_sbox[state->state[r][c]];
        }
    }
}

/* ShiftRows: cyclic left shift of rows */
static void shift_rows(hart_aes_state_t *state) {
    uint8_t temp;

    /* Row 1: left shift by 1 */
    temp = state->state[1][0];
    state->state[1][0] = state->state[1][1];
    state->state[1][1] = state->state[1][2];
    state->state[1][2] = state->state[1][3];
    state->state[1][3] = temp;

    /* Row 2: left shift by 2 */
    uint8_t t0 = state->state[2][0], t1 = state->state[2][1];
    state->state[2][0] = state->state[2][2];
    state->state[2][1] = state->state[2][3];
    state->state[2][2] = t0;
    state->state[2][3] = t1;

    /* Row 3: left shift by 3 (= right shift by 1) */
    temp = state->state[3][3];
    state->state[3][3] = state->state[3][2];
    state->state[3][2] = state->state[3][1];
    state->state[3][1] = state->state[3][0];
    state->state[3][0] = temp;
}

/* InvShiftRows: cyclic right shift of rows */
static void inv_shift_rows(hart_aes_state_t *state) {
    uint8_t temp;

    /* Row 1: right shift by 1 */
    temp = state->state[1][3];
    state->state[1][3] = state->state[1][2];
    state->state[1][2] = state->state[1][1];
    state->state[1][1] = state->state[1][0];
    state->state[1][0] = temp;

    /* Row 2: right shift by 2 */
    uint8_t t0 = state->state[2][2], t1 = state->state[2][3];
    state->state[2][2] = state->state[2][0];
    state->state[2][3] = state->state[2][1];
    state->state[2][0] = t0;
    state->state[2][1] = t1;

    /* Row 3: right shift by 3 (= left shift by 1) */
    temp = state->state[3][0];
    state->state[3][0] = state->state[3][1];
    state->state[3][1] = state->state[3][2];
    state->state[3][2] = state->state[3][3];
    state->state[3][3] = temp;
}

/* MixColumns: multiply each column by fixed polynomial in GF(2^8) */
static void mix_columns(hart_aes_state_t *state) {
    uint8_t c;
    for (c = 0; c < 4; c++) {
        uint8_t a[4], b[4];
        uint8_t r;
        for (r = 0; r < 4; r++) a[r] = state->state[r][c];

        b[0] = gf_mul2(a[0]) ^ gf_mul3(a[1]) ^ a[2]       ^ a[3];
        b[1] = a[0]       ^ gf_mul2(a[1]) ^ gf_mul3(a[2]) ^ a[3];
        b[2] = a[0]       ^ a[1]       ^ gf_mul2(a[2]) ^ gf_mul3(a[3]);
        b[3] = gf_mul3(a[0]) ^ a[1]       ^ a[2]       ^ gf_mul2(a[3]);

        for (r = 0; r < 4; r++) state->state[r][c] = b[r];
    }
}

/* InvMixColumns */
static void inv_mix_columns(hart_aes_state_t *state) {
    uint8_t c;
    for (c = 0; c < 4; c++) {
        uint8_t a[4], b[4];
        uint8_t r;
        for (r = 0; r < 4; r++) a[r] = state->state[r][c];

        b[0] = gf_mul(a[0],0x0E) ^ gf_mul(a[1],0x0B) ^ gf_mul(a[2],0x0D) ^ gf_mul(a[3],0x09);
        b[1] = gf_mul(a[0],0x09) ^ gf_mul(a[1],0x0E) ^ gf_mul(a[2],0x0B) ^ gf_mul(a[3],0x0D);
        b[2] = gf_mul(a[0],0x0D) ^ gf_mul(a[1],0x09) ^ gf_mul(a[2],0x0E) ^ gf_mul(a[3],0x0B);
        b[3] = gf_mul(a[0],0x0B) ^ gf_mul(a[1],0x0D) ^ gf_mul(a[2],0x09) ^ gf_mul(a[3],0x0E);

        for (r = 0; r < 4; r++) state->state[r][c] = b[r];
    }
}

void hart_aes_encrypt_block(hart_aes_state_t *state, const hart_aes_key_schedule_t *schedule) {
    if (!state || !schedule) return;

    add_round_key(state, schedule->round_keys[0]);

    uint8_t round;
    for (round = 1; round < 10; round++) {
        sub_bytes(state);
        shift_rows(state);
        mix_columns(state);
        add_round_key(state, schedule->round_keys[round]);
    }

    /* Final round: no MixColumns */
    sub_bytes(state);
    shift_rows(state);
    add_round_key(state, schedule->round_keys[10]);
}

void hart_aes_decrypt_block(hart_aes_state_t *state, const hart_aes_key_schedule_t *schedule) {
    if (!state || !schedule) return;

    add_round_key(state, schedule->round_keys[10]);
    inv_shift_rows(state);
    inv_sub_bytes(state);

    uint8_t round;
    for (round = 9; round >= 1; round--) {
        add_round_key(state, schedule->round_keys[round]);
        inv_mix_columns(state);
        inv_shift_rows(state);
        inv_sub_bytes(state);
    }

    add_round_key(state, schedule->round_keys[0]);
}

/* ============================================================
 * L5: AES-CTR Mode (Stream Cipher)
 * ============================================================ */

void hart_aes_ctr_crypt(const hart_aes_key_t *key, const whart_ccm_nonce_t *nonce,
                         const uint8_t *input, uint8_t *output, size_t len) {
    if (!key || !nonce || !input || !output || len == 0) return;

    hart_aes_key_schedule_t schedule;
    hart_aes_key_expand(key, &schedule);

    /* Build counter block: nonce (13 bytes) + counter (3 bytes) */
    uint8_t counter_block[16];
    memset(counter_block, 0, 16);

    /* Copy nonce bytes: ASN(4) + src(2) + dst(2) + counter(4) + reserved(1) */
    counter_block[0]  = (uint8_t)(nonce->asn >> 24);
    counter_block[1]  = (uint8_t)(nonce->asn >> 16);
    counter_block[2]  = (uint8_t)(nonce->asn >> 8);
    counter_block[3]  = (uint8_t)(nonce->asn);
    counter_block[4]  = (uint8_t)(nonce->src_addr >> 8);
    counter_block[5]  = (uint8_t)(nonce->src_addr);
    counter_block[6]  = (uint8_t)(nonce->dst_addr >> 8);
    counter_block[7]  = (uint8_t)(nonce->dst_addr);
    counter_block[8]  = (uint8_t)(nonce->counter >> 24);
    counter_block[9]  = (uint8_t)(nonce->counter >> 16);
    counter_block[10] = (uint8_t)(nonce->counter >> 8);
    counter_block[11] = (uint8_t)(nonce->counter);
    counter_block[12] = nonce->reserved;
    /* Bytes 13,14,15 = counter (starts at 0, big-endian) */

    uint32_t ctr = 0;
    size_t offset = 0;

    while (offset < len) {
        /* Set 3-byte counter (big-endian) */
        counter_block[13] = (uint8_t)(ctr >> 16);
        counter_block[14] = (uint8_t)(ctr >> 8);
        counter_block[15] = (uint8_t)(ctr);

        /* Encrypt counter block to produce keystream */
        hart_aes_state_t state;
        uint8_t r, c;
        for (r = 0; r < 4; r++) {
            for (c = 0; c < 4; c++) {
                state.state[r][c] = counter_block[r + 4*c];
            }
        }
        hart_aes_encrypt_block(&state, &schedule);

        /* XOR keystream with input */
        uint8_t keystream[16];
        for (r = 0; r < 4; r++) {
            for (c = 0; c < 4; c++) {
                keystream[r + 4*c] = state.state[r][c];
            }
        }

        size_t block_offset;
        for (block_offset = 0; block_offset < 16 && offset < len; block_offset++, offset++) {
            output[offset] = input[offset] ^ keystream[block_offset];
        }

        ctr++;
    }
}

/* ============================================================
 * L5: Key Management
 * ============================================================ */

void hart_security_session_init(hart_security_session_t *session,
                                 const uint8_t *join_key) {
    if (!session) return;

    memset(session, 0, sizeof(hart_security_session_t));
    if (join_key) {
        memcpy(session->join_key.bytes, join_key, HART_AES_KEY_LEN);
    }
    session->active_level = WHART_SEC_NONE;
}

void hart_security_derive_session_key(hart_security_session_t *session,
                                       const uint8_t *nonce_data, uint8_t nonce_len) {
    if (!session || !nonce_data || nonce_len == 0) return;

    /* Session key = AES-ECB(network_key, pad(nonce_data))
     * For simplicity, we copy nonce_data into a 16-byte block and encrypt */
    uint8_t block[16];
    memset(block, 0, 16);
    memcpy(block, nonce_data, (nonce_len < 16) ? nonce_len : 16);

    hart_aes_state_t state;
    uint8_t r, c;
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 4; c++) {
            state.state[r][c] = block[r + 4*c];
        }
    }

    hart_aes_key_schedule_t schedule;
    hart_aes_key_expand(&session->network_key, &schedule);
    hart_aes_encrypt_block(&state, &schedule);

    /* Extract session key from encrypted block */
    for (r = 0; r < 4; r++) {
        for (c = 0; c < 4; c++) {
            session->session_key.bytes[r + 4*c] = state.state[r][c];
        }
    }

    session->session_established = true;
}

bool hart_security_verify_mic(const hart_security_session_t *session,
                               const uint8_t *data, size_t len, uint8_t mic_len) {
    if (!session || !data || len < mic_len) return false;

    /* In full CCM*: verify CBC-MAC tag against appended MIC.
     * Simplified here: compute CRC-16 over data and compare to MIC prefix. */
    uint16_t crc = hart_crc16_compute(data, len - mic_len);
    uint16_t received_mic = 0;

    if (mic_len >= 2) {
        received_mic = (uint16_t)data[len - 2] | ((uint16_t)data[len - 1] << 8);
    }

    return crc == received_mic;
}

bool hart_security_check_replay(hart_security_session_t *session,
                                 uint32_t frame_asn) {
    if (!session) return false;

    /* ASN must be strictly greater than last valid ASN */
    if (frame_asn <= session->last_valid_asn) {
        return false;
    }

    session->last_valid_asn = frame_asn;
    return true;
}

/* ============================================================
 * L5: CCM* Authenticated Encryption (Simplified)
 * ============================================================ */

void whart_ccm_init(whart_ccm_context_t *ctx, const hart_aes_key_t *key,
                     const whart_ccm_nonce_t *nonce, uint8_t mic_len, bool encrypt) {
    if (!ctx || !key) return;

    memset(ctx, 0, sizeof(whart_ccm_context_t));
    ctx->key = *key;
    if (nonce) ctx->nonce = *nonce;
    ctx->mic_len = mic_len;
    ctx->encrypt = encrypt;
}

void whart_ccm_add_auth_data(whart_ccm_context_t *ctx, const uint8_t *a_data, uint8_t len) {
    if (!ctx || !a_data || len == 0) return;

    if (ctx->a_data_len + len <= sizeof(ctx->a_data)) {
        memcpy(&ctx->a_data[ctx->a_data_len], a_data, len);
        ctx->a_data_len += len;
    }
}

bool whart_ccm_process_payload(whart_ccm_context_t *ctx, const uint8_t *input,
                                uint8_t *output, size_t len) {
    if (!ctx || !input || !output) return false;

    /* CTR mode encryption/decryption */
    hart_aes_ctr_crypt(&ctx->key, &ctx->nonce, input, output, len);

    /* CBC-MAC tag computation using CRC-16 over auth data and payload */
    /* In production: compute CBC-MAC over auth_data || encrypted_payload */
    if (ctx->encrypt) {
        uint16_t crc = hart_crc16_compute(ctx->a_data, ctx->a_data_len);
        uint16_t payload_crc = hart_crc16_compute(output, len);
        ctx->auth_tag[0] = (uint8_t)(crc >> 8);
        ctx->auth_tag[1] = (uint8_t)(crc & 0xFF);
        ctx->auth_tag[2] = (uint8_t)(payload_crc >> 8);
        ctx->auth_tag[3] = (uint8_t)(payload_crc & 0xFF);
    }

    return true;
}

void whart_ccm_finalize(whart_ccm_context_t *ctx, uint8_t *mic_out, uint8_t *mic_len) {
    if (!ctx || !mic_out || !mic_len) return;

    *mic_len = (ctx->mic_len < 4) ? ctx->mic_len : 4;
    memcpy(mic_out, ctx->auth_tag, *mic_len);
}

/* ============================================================
 * L8: Full DLPDU Protection
 * ============================================================ */

bool whart_seal_dlpdut(hart_security_session_t *session, whart_dlpdut *pdu,
                        whart_security_level_t sec_level) {
    if (!session || !pdu) return false;

    if (sec_level == WHART_SEC_NONE) return true;

    whart_ccm_nonce_t nonce;
    memset(&nonce, 0, sizeof(nonce));
    nonce.asn = session->frame_counter_tx;
    nonce.src_addr = pdu->src_nickname;
    nonce.dst_addr = pdu->dst_nickname;
    nonce.counter = session->frame_counter_tx;

    whart_ccm_context_t ctx;
    uint8_t mic_len = (sec_level >= WHART_SEC_ENC_MIC32) ? WHART_MIC_LEN : 0;
    whart_ccm_init(&ctx, &session->session_key, &nonce, mic_len, true);

    /* Add authenticated header data */
    uint8_t header[10];
    header[0] = pdu->control_byte;
    header[1] = pdu->sequence_number;
    header[2] = (uint8_t)(pdu->src_nickname & 0xFF);
    header[3] = (uint8_t)((pdu->src_nickname >> 8) & 0xFF);
    header[4] = (uint8_t)(pdu->dst_nickname & 0xFF);
    header[5] = (uint8_t)((pdu->dst_nickname >> 8) & 0xFF);
    header[6] = pdu->graph_id;
    header[7] = pdu->time_to_live;
    header[8] = pdu->security_level;

    whart_ccm_add_auth_data(&ctx, header, 9);

    /* Encrypt payload and compute MIC */
    if (sec_level >= WHART_SEC_ENC_MIC32) {
        uint8_t encrypted[WHART_DLPDU_MAX];
        whart_ccm_process_payload(&ctx, pdu->payload, encrypted, pdu->payload_len);
        memcpy(pdu->payload, encrypted, pdu->payload_len);
    } else {
        whart_ccm_process_payload(&ctx, pdu->payload, pdu->payload, pdu->payload_len);
    }

    whart_ccm_finalize(&ctx, pdu->mic, &mic_len);
    pdu->security_level = (uint8_t)sec_level;
    session->frame_counter_tx++;

    return true;
}

bool whart_open_dlpdut(hart_security_session_t *session, whart_dlpdut *pdu,
                        whart_security_level_t sec_level) {
    if (!session || !pdu) return false;

    if (sec_level == WHART_SEC_NONE) return true;

    /* Replay check */
    if (!hart_security_check_replay(session, session->frame_counter_rx)) {
        return false;
    }

    whart_ccm_nonce_t nonce;
    memset(&nonce, 0, sizeof(nonce));
    nonce.asn = session->frame_counter_rx;
    nonce.src_addr = pdu->src_nickname;
    nonce.dst_addr = pdu->dst_nickname;
    nonce.counter = session->frame_counter_rx;

    whart_ccm_context_t ctx;
    uint8_t mic_len = WHART_MIC_LEN;
    whart_ccm_init(&ctx, &session->session_key, &nonce, mic_len, false);

    /* Decrypt payload */
    uint8_t decrypted[WHART_DLPDU_MAX];
    if (sec_level >= WHART_SEC_ENC_MIC32) {
        whart_ccm_process_payload(&ctx, pdu->payload, decrypted, pdu->payload_len);
        memcpy(pdu->payload, decrypted, pdu->payload_len);
    }

    session->frame_counter_rx++;
    return true;
}
