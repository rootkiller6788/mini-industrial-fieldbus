#include "fbg_crc.h"
#include <stdio.h>
#include <time.h>

#define ITERATIONS 1000000

int main(void) {
    printf("=== CRC Performance Benchmark ===\n");
    const fbg_crc_config_t *cfg = fbg_crc_get_config(FBG_CRC_16_IBM);
    uint32_t table[256];
    fbg_crc_generate_table(cfg, table);

    uint8_t data[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x0A, 0xFF, 0x80,
                       0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0};
    uint32_t data_len = sizeof(data);
    clock_t start, end;
    double elapsed;

    /* Bitwise CRC */
    start = clock();
    for (int i = 0; i < ITERATIONS; i++) {
        fbg_crc_compute_bitwise(cfg, data, data_len);
    }
    end = clock();
    elapsed = (double)(end - start) / CLOCKS_PER_SEC;
    printf("  CRC-16 bitwise:  %d iterations in %.3f s (%.0f ops/s)\n",
           ITERATIONS, elapsed, (double)ITERATIONS / elapsed);

    /* Table-driven CRC */
    start = clock();
    for (int i = 0; i < ITERATIONS; i++) {
        fbg_crc_compute_table(cfg, table, data, data_len);
    }
    end = clock();
    elapsed = (double)(end - start) / CLOCKS_PER_SEC;
    printf("  CRC-16 table:    %d iterations in %.3f s (%.0f ops/s)\n",
           ITERATIONS, elapsed, (double)ITERATIONS / elapsed);

    /* Modbus CRC */
    start = clock();
    for (int i = 0; i < ITERATIONS; i++) {
        fbg_crc16_modbus(data, data_len);
    }
    end = clock();
    elapsed = (double)(end - start) / CLOCKS_PER_SEC;
    printf("  CRC-16 Modbus:   %d iterations in %.3f s (%.0f ops/s)\n",
           ITERATIONS, elapsed, (double)ITERATIONS / elapsed);

    /* CRC-32 Ethernet */
    start = clock();
    for (int i = 0; i < ITERATIONS; i++) {
        fbg_crc32_ethernet(data, data_len);
    }
    end = clock();
    elapsed = (double)(end - start) / CLOCKS_PER_SEC;
    printf("  CRC-32 Ethernet: %d iterations in %.3f s (%.0f ops/s)\n",
           ITERATIONS, elapsed, (double)ITERATIONS / elapsed);

    printf("=== Benchmark complete ===\n");
    return 0;
}
