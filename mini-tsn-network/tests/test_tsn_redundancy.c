/**
 * test_tsn_redundancy.c — Tests for FRER
 */

#include "tsn_redundancy.h"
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

void test_frer_talker(void)
{
    TEST("frer_talker");
    tsn_frer_talker_t talker;
    tsn_frer_talker_init(&talker, 0x1234);
    assert(talker.stream_id == 0x1234);
    assert(talker.next_sequence_number == 0);

    uint32_t s1 = tsn_frer_next_sequence(&talker);
    assert(s1 == 0);
    uint32_t s2 = tsn_frer_next_sequence(&talker);
    assert(s2 == 1);
    uint32_t s3 = tsn_frer_next_sequence(&talker);
    assert(s3 == 2);
    PASS();
}

void test_frer_listener_basic(void)
{
    TEST("frer_listener_basic");
    tsn_frer_listener_t listener;
    tsn_frer_listener_init(&listener, 0xABCD, 10, 1000000000ULL);
    assert(listener.stream_id == 0xABCD);
    assert(listener.next_expected_seq == 0);
    assert(listener.max_lost_tolerance == 10);

    tsn_timestamp_t ts = {.seconds = 0, .nanoseconds = 0, .fractional_ns = 0};

    /* Frame 0 → pass */
    assert(tsn_frer_process_frame(&listener, 0, &ts) == true);

    /* Frame 1 → pass */
    assert(tsn_frer_process_frame(&listener, 1, &ts) == true);

    uint32_t passed, eliminated, lost;
    tsn_frer_get_stats(&listener, &passed, &eliminated, &lost);
    assert(passed == 2);

    PASS();
}

void test_frer_duplicate_elimination(void)
{
    TEST("frer_duplicate_elimination");
    tsn_frer_listener_t listener;
    tsn_frer_listener_init(&listener, 0x1111, 10, 1000000000ULL);
    tsn_timestamp_t ts = {.seconds = 0, .nanoseconds = 0, .fractional_ns = 0};

    /* Pass frames 0, 1, 2 */
    assert(tsn_frer_process_frame(&listener, 0, &ts));
    assert(tsn_frer_process_frame(&listener, 1, &ts));
    assert(tsn_frer_process_frame(&listener, 2, &ts));

    /* Duplicate of frame 1 → eliminate */
    assert(!tsn_frer_process_frame(&listener, 1, &ts));

    uint32_t passed, eliminated, lost;
    tsn_frer_get_stats(&listener, &passed, &eliminated, &lost);
    assert(passed == 3);
    assert(eliminated >= 1);

    PASS();
}

void test_frer_seq_cmp16(void)
{
    TEST("frer_seq_cmp16");
    /* Linear comparison */
    assert(tsn_frer_seq_cmp16(10, 20) < 0);
    assert(tsn_frer_seq_cmp16(20, 10) > 0);
    assert(tsn_frer_seq_cmp16(100, 100) == 0);

    /* Wrap-around: 65530 < 5 (because gap forward is 11) */
    assert(tsn_frer_seq_cmp16(65530, 5) < 0);
    assert(tsn_frer_seq_cmp16(5, 65530) > 0);

    PASS();
}

void test_frer_seq_distance(void)
{
    TEST("frer_seq_distance");
    assert(tsn_frer_seq_distance(0, 10) == 10);
    assert(tsn_frer_seq_distance(65530, 5) == 11); /* wraps */
    PASS();
}

void test_frer_replicas_calc(void)
{
    TEST("frer_replicas_calc");
    /* p_loss = 0.01, target reliability = 0.999999 */
    uint8_t n = tsn_frer_replicas_for_reliability(0.01, 0.999999);
    /* R=1-0.01^n ≥ 0.999999 → 0.01^n ≤ 1e-6 → n ≥ 3 */
    assert(n >= 3);

    double recovery = tsn_frer_recovery_probability(0.01, 3);
    /* R=1-1e-6=0.999999 → close to target */
    assert(fabs(recovery - 0.999999) < 1e-6);

    PASS();
}

void test_frer_mtbf_calc(void)
{
    TEST("frer_mtbf_calc");
    /* 1000 fps, p=0.001, 2 replicas → R=1-1e-6=0.999999
     * MTBF = 1/((1-0.999999)*1000) = 1/0.001 = 1000s */
    double mtbf = tsn_frer_mtbf(0.001, 2, 1000.0);
    assert(mtbf > 100.0); /* Rough check */
    PASS();
}

void test_frer_stream_init(void)
{
    TEST("frer_stream_init");
    tsn_frer_stream_t stream;
    tsn_frer_stream_init(&stream, 0x9876, 5, 500000000ULL);
    assert(stream.active);
    assert(stream.talker.stream_id == 0x9876);
    assert(stream.listener.stream_id == 0x9876);
    PASS();
}

int main(void)
{
    printf("=== TSN FRER Tests ===\n\n");
    test_frer_talker();
    test_frer_listener_basic();
    test_frer_duplicate_elimination();
    test_frer_seq_cmp16();
    test_frer_seq_distance();
    test_frer_replicas_calc();
    test_frer_mtbf_calc();
    test_frer_stream_init();
    printf("\n=== Results: %d run, %d passed, %d failed ===\n",
           tests_run, tests_passed, tests_failed);
    return (tests_failed > 0) ? 1 : 0;
}
