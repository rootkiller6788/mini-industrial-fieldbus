#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../include/ie_crc.h"

int main(void) {
    printf("=== CRC-32 Performance Benchmark ===\n\n");
    uint8_t data[65536];
    for (int i = 0; i < 65536; i++) data[i] = (uint8_t)(i * 7 + 13);

    clock_t start, end;
    const int ITERS = 1000;

    start = clock();
    uint32_t sum1 = 0;
    for (int i = 0; i < ITERS; i++) sum1 ^= ie_crc32(data, 65536);
    end = clock();
    double t1 = (double)(end - start) / CLOCKS_PER_SEC;
    printf("Byte-at-a-time: %.3f s (%d iters x 64KB)\n", t1, ITERS);
    printf("  Throughput: %.1f MB/s\n", (64.0 * ITERS) / t1 / 1e6);

    start = clock();
    uint32_t sum2 = 0;
    for (int i = 0; i < ITERS; i++) sum2 ^= ie_crc32_sliced4(data, 65536);
    end = clock();
    double t2 = (double)(end - start) / CLOCKS_PER_SEC;
    printf("Sliced-by-4:   %.3f s (%d iters x 64KB)\n", t2, ITERS);
    printf("  Throughput: %.1f MB/s\n", (64.0 * ITERS) / t2 / 1e6);
    printf("  Speedup: %.2fx\n", t1 / t2);

    printf("\nCRC verification: %s\n", (sum1 == sum2) ? "PASS" : "FAIL");
    return 0;
}
