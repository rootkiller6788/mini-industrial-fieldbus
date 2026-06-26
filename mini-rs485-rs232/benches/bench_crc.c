/**
 * @file bench_crc.c
 * @brief Benchmark: CRC-16 computation performance
 *
 * Build: gcc -I../include bench_crc.c ../src/fieldbus_protocol.c -lm -o bench_crc
 */
#include <stdio.h>
#include <time.h>
#include "../include/fieldbus_protocol.h"

int main(void) {
    printf("CRC-16 Benchmark\n");
    printf("===============\n\n");

    uint8_t data[256];
    for (int i = 0; i < 256; i++) data[i] = (uint8_t)(i * 17 + 3);

    const int iterations = 100000;
    clock_t start = clock();
    for (int i = 0; i < iterations; i++) {
        modbus_crc16(data, 256);
    }
    clock_t end = clock();
    double time_ms = 1000.0 * (end - start) / CLOCKS_PER_SEC;

    printf("CRC-16 over 256 bytes x %d iterations\n", iterations);
    printf("Total time: %.2f ms\n", time_ms);
    printf("Per CRC: %.3f us\n", time_ms * 1000.0 / iterations);
    printf("Throughput: %.1f MB/s\n",
           256.0 * iterations / (time_ms / 1000.0) / 1e6);

    /* Compare with XOR checksum for speed reference */
    start = clock();
    uint8_t csum = 0;
    for (int i = 0; i < iterations; i++) {
        for (int j = 0; j < 256; j++) csum ^= data[j];
    }
    end = clock();
    double xor_time_ms = 1000.0 * (end - start) / CLOCKS_PER_SEC;
    printf("\nXOR checksum (reference): %.2f ms\n", xor_time_ms);
    printf("CRC overhead: %.1fx\n", time_ms / xor_time_ms);

    return 0;
}
