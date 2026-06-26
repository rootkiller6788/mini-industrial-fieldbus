#include "fbg_crc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int tests_run = 0;
static int tests_passed = 0;
#define T(n) do { tests_run++; printf("  TEST: %s ... ", n); } while(0)
#define P() do { printf("PASS\n"); tests_passed++; } while(0)

/* L3: CRC config lookup */
static void test_crc_config(void) {
    T("crc_config");
    const fbg_crc_config_t *cfg = fbg_crc_get_config(FBG_CRC_16_IBM);
    assert(cfg != NULL);
    assert(cfg->width == 16);
    assert(cfg->initial_val == 0xFFFF);
    assert(strcmp(cfg->name, "CRC-16-IBM (Modbus)") == 0);

    cfg = fbg_crc_get_config(FBG_CRC_32);
    assert(cfg != NULL);
    assert(cfg->width == 32);
    assert(cfg->initial_val == 0xFFFFFFFF);
    assert(cfg->final_xor == 0xFFFFFFFF);

    cfg = fbg_crc_get_config(FBG_CRC_COUNT);
    assert(cfg == NULL);
    P();
}

/* L5: Modbus CRC-16 known test vectors */
static void test_crc16_modbus(void) {
    T("crc16_modbus");
    /* Known test vector: 0x01, 0x03, 0x00, 0x00, 0x00, 0x01 => CRC = 0x0A84
     * (Native register order: LSB = first byte on wire = 0x84, MSB = 0x0A) */
    uint8_t data[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    uint16_t crc = fbg_crc16_modbus(data, sizeof(data));
    assert(crc == 0x0A84);

    /* Single byte: 0x02 => CRC = 0x813E */
    uint8_t d2[] = {0x02};
    crc = fbg_crc16_modbus(d2, 1);
    assert(crc == 0x813E);

    /* Empty data */
    crc = fbg_crc16_modbus(NULL, 0);
    assert(crc == 0xFFFF);
    P();
}

/* L5: PROFIBUS FCS checksum */
static void test_profibus_fcs(void) {
    T("profibus_fcs");
    uint8_t data[] = {0x01, 0x02, 0x03, 0x04};
    uint8_t fcs = fbg_checksum_profibus(data, sizeof(data));
    /* Sum = 1+2+3+4 = 10 mod 256 = 10 */
    assert(fcs == 10);

    uint8_t d2[] = {0xFF, 0x01};
    fcs = fbg_checksum_profibus(d2, sizeof(d2));
    assert(fcs == 0x00);  /* 255 + 1 = 256 mod 256 = 0 */
    P();
}

/* L5: CRC-32 Ethernet known test vector */
static void test_crc32_ethernet(void) {
    T("crc32_ethernet");
    /* CRC-32 of "123456789" = 0xCBF43926 */
    uint8_t data[] = {'1','2','3','4','5','6','7','8','9'};
    uint32_t crc = fbg_crc32_ethernet(data, sizeof(data));
    assert(crc == 0xCBF43926);
    P();
}

/* L5: CRC-15 CAN test */
static void test_crc15_can(void) {
    T("crc15_can");
    uint8_t data[] = {0x12, 0x34, 0x56, 0x78};
    uint16_t crc = fbg_crc15_can(data, sizeof(data));
    /* CRC-15 result is non-zero for non-empty data */
    assert(crc != 0);
    assert((crc & 0x8000) == 0);  /* 15-bit mask */
    P();
}

/* L4: CRC Hamming distance */
static void test_crc_hamming_distance(void) {
    T("crc_hamming_distance");
    const fbg_crc_config_t *cfg = fbg_crc_get_config(FBG_CRC_16_IBM);
    uint32_t hd = fbg_crc_hamming_distance(cfg);
    assert(hd == 4);

    cfg = fbg_crc_get_config(FBG_CRC_32);
    hd = fbg_crc_hamming_distance(cfg);
    assert(hd == 4);
    P();
}

/* L4: CRC error probability */
static void test_crc_error_probability(void) {
    T("crc_error_probability");
    const fbg_crc_config_t *cfg = fbg_crc_get_config(FBG_CRC_16_IBM);
    double p = fbg_crc_error_probability(cfg, 256);
    /* For 256 bytes (2048 bits = HD bound), P ≈ 2^(-16) ≈ 1.5e-5 */
    assert(p > 0.0 && p < 0.001);
    assert(p > 1.0e-6);
    P();
}

/* L5: CRC lookup table generation */
static void test_crc_table(void) {
    T("crc_table");
    const fbg_crc_config_t *cfg = fbg_crc_get_config(FBG_CRC_16_IBM);
    uint32_t table[256];
    fbg_crc_generate_table(cfg, table);

    /* Table should have varied values */
    assert(table[0] != table[255]);
    assert(table[0] != 0 || table[1] != 0);  /* At least one non-zero */
    P();
}

/* L5: Bitwise vs table comparison */
static void test_crc_bitwise_vs_table(void) {
    T("crc_bitwise_vs_table");
    const fbg_crc_config_t *cfg = fbg_crc_get_config(FBG_CRC_16_IBM);
    uint32_t table[256];
    fbg_crc_generate_table(cfg, table);

    uint8_t data[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x0A, 0xFF, 0x80};
    uint32_t crc_bitwise = fbg_crc_compute_bitwise(cfg, data, sizeof(data));
    uint32_t crc_table   = fbg_crc_compute_table(cfg, table, data, sizeof(data));
    assert(crc_bitwise == crc_table);
    P();
}

int main(void) {
    printf("=== test_fbg_crc ===\n");
    test_crc_config();
    test_crc16_modbus();
    test_profibus_fcs();
    test_crc32_ethernet();
    test_crc15_can();
    test_crc_hamming_distance();
    test_crc_error_probability();
    test_crc_table();
    test_crc_bitwise_vs_table();
    printf("\n=== Results: %d/%d tests passed ===\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
