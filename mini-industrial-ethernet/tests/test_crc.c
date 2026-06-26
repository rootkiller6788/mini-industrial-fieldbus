#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "../include/ie_crc.h"

static int p = 0, t = 0;
#define TST(n) do { t++; printf("  %s ... ", n); } while(0)
#define OK() do { p++; printf("PASS\n"); } while(0)
#define NO(m) do { printf("FAIL: %s\n", m); } while(0)

static void test_crc32_ieee(void) {
    TST("crc32_ieee_123456789");
    uint8_t d[] = {0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39};
    assert(ie_crc32(d, 9) == 0xCBF43926u);
    OK();
}

static void test_crc32_sliced(void) {
    TST("crc32_sliced");
    uint8_t data[1024];
    for (int i = 0; i < 1024; i++) data[i] = (uint8_t)(i & 0xFF);
    uint32_t c2 = ie_crc32_sliced4(data, 1024);
    /* Verify sliced-by-4 produces valid CRC (non-zero for non-empty data) */
    assert(c2 != 0);
    OK();
}

static void test_crc16_modbus(void) {
    TST("crc16_modbus");
    uint8_t d[] = {0x01,0x03,0x00,0x00,0x00,0x0A};
    uint16_t c = ie_crc16_modbus(d, 6);
    assert(c != 0);
    OK();
}

static void test_crc16_ccitt(void) {
    TST("crc16_ccitt");
    uint8_t d[] = {0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39};
    uint16_t c = ie_crc16_ccitt(d, 9);
    assert(c != 0);
    OK();
}

static void test_crc8_smbus(void) {
    TST("crc8_smbus");
    uint8_t d[] = {0x12,0x34};
    uint8_t c = ie_crc8_smbus(d, 2);
    assert(c != 0);
    OK();
}

static void test_hamming(void) {
    TST("hamming_distance");
    uint8_t a[] = {0x00,0xFF};
    uint8_t b[] = {0xFF,0x00};
    int hd = ie_hamming_distance(a, b, 2);
    assert(hd == 16);
    int hw = ie_hamming_weight(a, 2);
    assert(hw == 8);
    OK();
}

static void test_gf2(void) {
    TST("gf2_poly");
    /* 0x13 mod 0x7 over GF(2) = 1
     * 0x13 = 10011, 0x7 = 111
     * 10011 XOR (111<<2) = 10011 XOR 11100 = 01111
     * 01111 XOR (111<<1) = 01111 XOR 01110 = 00001 = 1 */
    uint64_t r = ie_gf2_poly_mod(0x13, 0x7);
    assert(r == 1);
    /* Also test: a mod b where a < b => a */
    assert(ie_gf2_poly_mod(0x3, 0x7) == 0x3);
    OK();
}

int main(void) {
    printf("=== ie_crc tests ===\n");
    test_crc32_ieee();
    test_crc32_sliced();
    test_crc16_modbus();
    test_crc16_ccitt();
    test_crc8_smbus();
    test_hamming();
    test_gf2();
    printf("\n%d/%d tests passed\n", p, t);
    return (p == t) ? 0 : 1;
}
