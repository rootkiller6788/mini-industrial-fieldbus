/**
 * test_tsn_core.c — Tests for TSN Core
 *
 * Tests: frame initialization, validation, timestamp arithmetic,
 * network calculus computations, admission control.
 */

#include "tsn_core.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>

static int tests_run = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) do { tests_run++; printf("  TEST %s ... ", name); } while(0)
#define PASS() do { printf("PASS\n"); tests_passed++; } while(0)
#define FAIL(msg) do { printf("FAIL: %s\n", msg); tests_failed++; } while(0)

void test_frame_init(void)
{
    TEST("frame_init");

    tsn_frame_t frame;
    uint8_t dst[6] = {0x00, 0x1B, 0x44, 0x11, 0x3A, 0xB7};
    uint8_t src[6] = {0x00, 0x1B, 0x44, 0x22, 0x5C, 0xD8};

    tsn_frame_init(&frame, dst, src, 100, 5);
    assert(memcmp(frame.dest_mac, dst, 6) == 0);
    assert(memcmp(frame.src_mac, src, 6) == 0);
    assert(frame.ethertype == 0x8100);
    assert(frame.vlan.tpid == 0x8100);

    uint16_t vid = frame.vlan.tci & 0x0FFF;
    uint8_t pcp = (frame.vlan.tci >> 13) & 0x07;
    assert(vid == 100);
    assert(pcp == 5);
    assert(frame.priority == 5);

    PASS();
}

void test_frame_validate(void)
{
    TEST("frame_validate");

    tsn_frame_t frame;
    uint8_t dst[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t src[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};

    tsn_frame_init(&frame, dst, src, 200, 3);
    assert(tsn_frame_validate(&frame) == 0);

    /* Test invalid VLAN ID (0) */
    tsn_frame_t frame2;
    tsn_frame_init(&frame2, dst, src, 0, 3);
    assert(tsn_frame_validate(&frame2) != 0);

    /* Test invalid VLAN ID (4095) */
    tsn_frame_t frame3;
    tsn_frame_init(&frame3, dst, src, 0xFFF, 3);
    assert(tsn_frame_validate(&frame3) != 0);

    PASS();
}

void test_frame_total_size(void)
{
    TEST("frame_total_size");

    tsn_frame_t frame;
    uint8_t dst[6] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    uint8_t src[6] = {0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F};

    tsn_frame_init(&frame, dst, src, 50, 1);
    frame.payload_len = 100;

    /* Total = 42 (overhead) + 100 (payload) = 142 */
    assert(tsn_frame_total_size(&frame) == 142);

    PASS();
}

void test_timestamp_compare(void)
{
    TEST("timestamp_compare");

    tsn_timestamp_t a = {.seconds = 100, .nanoseconds = 500000000, .fractional_ns = 0};
    tsn_timestamp_t b = {.seconds = 100, .nanoseconds = 500000000, .fractional_ns = 0};
    tsn_timestamp_t c = {.seconds = 101, .nanoseconds = 0, .fractional_ns = 0};
    tsn_timestamp_t d = {.seconds = 100, .nanoseconds = 600000000, .fractional_ns = 0};

    assert(tsn_timestamp_compare(&a, &b) == 0);
    assert(tsn_timestamp_compare(&a, &c) < 0);
    assert(tsn_timestamp_compare(&c, &a) > 0);
    assert(tsn_timestamp_compare(&a, &d) < 0);

    PASS();
}

void test_timestamp_diff(void)
{
    TEST("timestamp_diff");

    tsn_timestamp_t a = {.seconds = 10, .nanoseconds = 500000000, .fractional_ns = 0};
    tsn_timestamp_t b = {.seconds = 10, .nanoseconds = 0, .fractional_ns = 0};

    int64_t diff = tsn_timestamp_diff_ns(&a, &b);
    assert(diff == 500000000LL);

    /* Reverse: negative diff */
    diff = tsn_timestamp_diff_ns(&b, &a);
    assert(diff == -500000000LL);

    PASS();
}

void test_timestamp_add_ns(void)
{
    TEST("timestamp_add_ns");

    tsn_timestamp_t ts = {.seconds = 5, .nanoseconds = 800000000, .fractional_ns = 0};

    /* Add 300ms → wraps seconds */
    tsn_timestamp_add_ns(&ts, 300000000LL);
    assert(ts.seconds == 6);
    assert(ts.nanoseconds == 100000000);

    /* Subtract 200ms */
    tsn_timestamp_add_ns(&ts, -200000000LL);
    assert(ts.seconds == 5);
    assert(ts.nanoseconds == 900000000);

    PASS();
}

void test_parse_serialize_timestamp(void)
{
    TEST("parse_serialize_timestamp");

    uint8_t raw[14];
    tsn_timestamp_t orig = {.seconds = 12345, .nanoseconds = 678901234,
                            .fractional_ns = 42};
    tsn_serialize_gptp_timestamp(&orig, raw);

    tsn_timestamp_t parsed;
    tsn_parse_gptp_timestamp(raw, &parsed);

    /* Check nanoseconds and fractional_ns */
    assert(parsed.nanoseconds == orig.nanoseconds);
    assert(parsed.fractional_ns == orig.fractional_ns);

    PASS();
}

void test_frame_one_way_delay(void)
{
    TEST("frame_one_way_delay");

    tsn_frame_t frame;
    uint8_t dst[6] = {1,2,3,4,5,6};
    uint8_t src[6] = {6,5,4,3,2,1};
    tsn_frame_init(&frame, dst, src, 10, 0);

    tsn_timestamp_t ingress = {.seconds = 100, .nanoseconds = 0, .fractional_ns = 0};
    tsn_timestamp_t egress  = {.seconds = 100, .nanoseconds = 50000, .fractional_ns = 0};

    tsn_frame_stamp_ingress(&frame, &ingress);
    tsn_frame_stamp_egress(&frame, &egress);

    int64_t delay = tsn_frame_one_way_delay(&frame);
    assert(delay == 50000);

    PASS();
}

void test_rate_latency_service(void)
{
    TEST("rate_latency_service");

    /* β(t) = R * max(0, t - T)
     * R = 100e6 bps, T = 1e-6 s */
    double beta = tsn_rate_latency_service(100e6, 1e-6, 11e-6);
    /* Should be 100e6 * 10e-6 = 1000 bits */
    assert(fabs(beta - 1000.0) < 0.1);

    /* t < T → 0 */
    beta = tsn_rate_latency_service(100e6, 5e-6, 3e-6);
    assert(beta == 0.0);

    PASS();
}

void test_affine_arrival_curve(void)
{
    TEST("affine_arrival_curve");

    /* α(t) = min(C·t + M, b + r·t)
     * r = 100e6, b = 1500*8 = 12000, C = 1e9, M = 1522*8 = 12176 */
    double alpha = tsn_affine_arrival_curve(100e6, 12000.0, 1e9, 12176.0, 1e-6);
    /* C*t+M = 1e9*1e-6 + 12176 = 1000 + 12176 = 13176
     * b+r*t = 12000 + 100e6*1e-6 = 12000 + 100 = 12100
     * min = 12100 */
    assert(fabs(alpha - 12100.0) < 1.0);

    PASS();
}

void test_delay_bound(void)
{
    TEST("delay_bound");

    tsn_arrival_curve_t arrival = {
        .rate = 100e6,    /* 100 Mbps */
        .burst = 12000.0, /* 1500 bytes */
        .latency = 0.0,
        .max_packet = 12176
    };

    tsn_service_curve_t service = {
        .rate = 1e9,      /* 1 Gbps */
        .latency = 1e-6,  /* 1 us */
        .max_service = 1e9,
        .min_packet_service = 0
    };

    double delay, backlog;
    int result = tsn_compute_delay_bound(&arrival, &service, &delay, &backlog);
    assert(result == 0);
    /* D = T + b/R = 1e-6 + 12000/1e9 = 1e-6 + 12e-6 = 13e-6 = 13 us */
    assert(fabs(delay - 13e-6) < 1e-9);
    /* B = b + r*T = 12000 + 100e6*1e-6 = 12000 + 100 = 12100 bits */
    assert(fabs(backlog - 12100.0) < 1.0);

    PASS();
}

void test_unstable_delay_bound(void)
{
    TEST("unstable_delay_bound");

    /* r > R → unstable → error */
    tsn_arrival_curve_t arrival = {.rate = 2e9, .burst = 1000.0, .latency = 0};
    tsn_service_curve_t service = {.rate = 1e9, .latency = 1e-6};
    double delay;
    int result = tsn_compute_delay_bound(&arrival, &service, &delay, NULL);
    assert(result == -1);

    PASS();
}

void test_min_plus_convolution(void)
{
    TEST("min_plus_convolution");

    /* (f ⊗ g)(t) for simple ramp functions */
    double f[] = {0.0, 1.0, 2.0, 3.0, 4.0};
    double g[] = {0.0, 2.0, 4.0, 6.0, 8.0};
    double result[5];
    tsn_min_plus_convolution(f, g, result, 5, 1.0);

    /* At t=0: f(0)+g(0)=0 */
    assert(fabs(result[0]) < 1e-9);

    /* At t=2 (k=2): min(f(0)+g(2), f(1)+g(1), f(2)+g(0))
     *               = min(0+4, 1+2, 2+0) = min(4,3,2) = 2 */
    assert(fabs(result[2] - 2.0) < 1e-9);

    /* At t=4 (k=4): min across all splits */
    assert(fabs(result[4] - 4.0) < 1e-9);

    PASS();
}

void test_min_plus_deconvolution(void)
{
    TEST("min_plus_deconvolution");

    /* f = [0,2,4,6,8], g = [0,1,2,3,4] */
    double f[] = {0.0, 2.0, 4.0, 6.0, 8.0};
    double g[] = {0.0, 1.0, 2.0, 3.0, 4.0};
    double result[5];
    tsn_min_plus_deconvolution(f, g, result, 5, 1.0);

    /* At t=0: sup_{j} {f[j] - g[j]}
     *   j=0: 0-0=0, j=1: 2-1=1, j=2: 4-2=2, j=3: 6-3=3, j=4: 8-4=4
     *   max = 4 */
    assert(fabs(result[0] - 4.0) < 1e-9);

    PASS();
}

void test_horizontal_deviation(void)
{
    TEST("horizontal_deviation");

    /* fa: [0, 2, 4, 6, 8]
     * fb: [0, 0, 2, 4, 6] (shifted right by 1)
     * Horizontal deviation should be about 1.0 */
    double fa[] = {0.0, 2.0, 4.0, 6.0, 8.0};
    double fb[] = {0.0, 0.0, 2.0, 4.0, 6.0};
    double h = tsn_horizontal_deviation(fa, fb, 5, 1.0);
    /* fa[1]=2, fb[2]=2 → d=1; fa[2]=4, fb[3]=4 → d=1
     * worst case: fa[4]=8, fb[4]=6 → no match → skip */
    assert(h >= 1.0);

    PASS();
}

void test_strict_priority_admission(void)
{
    TEST("strict_priority_admission");

    tsn_stream_id_t stream;
    memset(&stream, 0, sizeof(stream));
    stream.priority = 5; /* Control class */
    stream.max_frame_size = 200;

    tsn_bridge_t bridge;
    memset(&bridge, 0, sizeof(bridge));
    bridge.port_speed_mbps[0] = 1000; /* 1 Gbps */
    bridge.bridge_delay_ns = 1000;

    /* 1 ms delay budget should be feasible */
    assert(tsn_strict_priority_admission(&stream, &bridge, 1000000));

    /* 100 ns budget should NOT be feasible */
    assert(!tsn_strict_priority_admission(&stream, &bridge, 100));

    PASS();
}

void test_timestamp_normalize(void)
{
    TEST("timestamp_normalize");

    tsn_timestamp_t ts = {.seconds = 0, .nanoseconds = 1500000000,
                          .fractional_ns = 0};
    tsn_timestamp_normalize(&ts);
    assert(ts.seconds == 1);
    assert(ts.nanoseconds == 500000000);

    /* Negative ns */
    tsn_timestamp_t ts2 = {.seconds = 5, .nanoseconds = -100000000,
                           .fractional_ns = 0};
    tsn_timestamp_normalize(&ts2);
    assert(ts2.seconds == 4);
    assert(ts2.nanoseconds == 900000000);

    PASS();
}

void test_timestamp_to_from_double(void)
{
    TEST("timestamp_to_from_double");

    tsn_timestamp_t ts;
    tsn_timestamp_from_double(&ts, 123.456789);

    double d = tsn_timestamp_to_double(&ts);
    assert(fabs(d - 123.456789) < 1e-6);

    PASS();
}

int main(void)
{
    printf("=== TSN Core Tests ===\n\n");

    test_frame_init();
    test_frame_validate();
    test_frame_total_size();
    test_timestamp_compare();
    test_timestamp_diff();
    test_timestamp_add_ns();
    test_parse_serialize_timestamp();
    test_frame_one_way_delay();
    test_rate_latency_service();
    test_affine_arrival_curve();
    test_delay_bound();
    test_unstable_delay_bound();
    test_min_plus_convolution();
    test_min_plus_deconvolution();
    test_horizontal_deviation();
    test_strict_priority_admission();
    test_timestamp_normalize();
    test_timestamp_to_from_double();

    printf("\n=== Results: %d run, %d passed, %d failed ===\n",
           tests_run, tests_passed, tests_failed);
    return (tests_failed > 0) ? 1 : 0;
}
