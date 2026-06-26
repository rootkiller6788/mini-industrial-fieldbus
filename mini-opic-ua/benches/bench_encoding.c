/**
 * bench_encoding.c — Performance Benchmark for OPC UA Binary Encoding
 *
 * Measures encode/decode throughput for core OPC UA data types.
 * Reports operations per second to validate encoding efficiency.
 */

#include "opicua_encoding.h"
#include <stdio.h>
#include <time.h>

#define BENCH_ITERATIONS 100000

static double time_diff_sec(clock_t start, clock_t end)
{
    return (double)(end - start) / CLOCKS_PER_SEC;
}

static void bench_uint32(void)
{
    uint8_t buf[4];
    opicua_encoder_t enc;
    clock_t start = clock();
    for (int i = 0; i < BENCH_ITERATIONS; i++) {
        opicua_encoder_init(&enc, buf, sizeof(buf));
        opicua_encode_uint32(&enc, (uint32_t)i);
    }
    clock_t end = clock();
    double sec = time_diff_sec(start, end);
    printf("  encode_uint32: %d iterations in %.3fs = %.0f ops/s\n",
           BENCH_ITERATIONS, sec, BENCH_ITERATIONS / sec);
}

static void bench_nodeid_encode(void)
{
    uint8_t buf[64];
    opicua_encoder_t enc;
    opicua_nodeid_t nid = {2, OPICUA_IDTYPE_NUMERIC, .identifier.numeric = 12345};

    clock_t start = clock();
    for (int i = 0; i < BENCH_ITERATIONS; i++) {
        opicua_encoder_init(&enc, buf, sizeof(buf));
        opicua_encode_nodeid(&enc, &nid);
    }
    clock_t end = clock();
    double sec = time_diff_sec(start, end);
    printf("  encode_nodeid:  %d iterations in %.3fs = %.0f ops/s\n",
           BENCH_ITERATIONS, sec, BENCH_ITERATIONS / sec);
}

static void bench_variant_encode(void)
{
    uint8_t buf[64];
    opicua_encoder_t enc;
    opicua_variant_t var;
    opicua_variant_set_double(&var, 3.14159265359);

    clock_t start = clock();
    for (int i = 0; i < BENCH_ITERATIONS; i++) {
        opicua_encoder_init(&enc, buf, sizeof(buf));
        opicua_encode_variant(&enc, &var);
    }
    clock_t end = clock();
    double sec = time_diff_sec(start, end);
    printf("  encode_variant: %d iterations in %.3fs = %.0f ops/s\n",
           BENCH_ITERATIONS, sec, BENCH_ITERATIONS / sec);
}

static void bench_sha256(void)
{
    const char *msg = "OPC UA Benchmark Message for SHA-256 Performance Test";
    uint8_t digest[32];
    clock_t start = clock();
    for (int i = 0; i < BENCH_ITERATIONS / 10; i++) {
        opicua_sha256_hash((const uint8_t *)msg, 55, digest);
    }
    clock_t end = clock();
    double sec = time_diff_sec(start, end);
    printf("  sha256:         %d iterations in %.3fs = %.0f ops/s\n",
           BENCH_ITERATIONS / 10, sec, (BENCH_ITERATIONS / 10) / sec);
}

int main(void)
{
    printf("=== OPC UA Encoding Benchmarks ===\n");
    printf("Iterations: %d per test\n\n", BENCH_ITERATIONS);

    bench_uint32();
    bench_nodeid_encode();
    bench_variant_encode();
    bench_sha256();

    printf("\n=== Benchmark complete ===\n");
    return 0;
}
