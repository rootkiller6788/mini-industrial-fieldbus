/**
 * test_tsn_clock.c — Tests for gPTP Clock Synchronization
 */

#include "tsn_clock.h"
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

void test_clock_init(void)
{
    TEST("clock_init");
    tsn_clock_identity_t id;
    memset(id.id, 0xAB, 8);
    tsn_gptp_clock_t clock;
    tsn_clock_init(&clock, &id, 4);
    assert(memcmp(clock.identity.id, id.id, 8) == 0);
    assert(clock.num_ports == 4);
    assert(clock.is_grandmaster == true);
    assert(fabs(clock.rate_ratio - 1.0) < 1e-9);
    assert(fabs(clock.servo_kp - 0.1) < 1e-9);
    assert(fabs(clock.servo_ki - 0.001) < 1e-9);
    PASS();
}

void test_bmca_compare(void)
{
    TEST("bmca_compare");
    tsn_clock_quality_t a, b;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    /* a: better priority1 */
    a.grandmaster_priority1 = 100;
    b.grandmaster_priority1 = 200;
    assert(tsn_bmca_compare(&a, &b) < 0);
    assert(tsn_bmca_compare(&b, &a) > 0);

    /* Equal priority1, a: better clockClass */
    a.grandmaster_priority1 = 100;
    b.grandmaster_priority1 = 100;
    a.grandmaster_clock_class = TSN_CLOCK_CLASS_6;
    b.grandmaster_clock_class = TSN_CLOCK_CLASS_13;
    assert(tsn_bmca_compare(&a, &b) < 0);

    /* Identical */
    memcpy(&b, &a, sizeof(a));
    assert(tsn_bmca_compare(&a, &b) == 0);
    PASS();
}

void test_bmca_run(void)
{
    TEST("bmca_run");
    tsn_clock_identity_t id;
    memset(id.id, 0x01, 8);
    tsn_gptp_clock_t clock;
    tsn_clock_init(&clock, &id, 3);
    clock.priority1 = 200;

    /* Provide better quality on port 1 */
    tsn_clock_quality_t qualities[3];
    memset(qualities, 0, sizeof(qualities));
    qualities[0].grandmaster_priority1 = 250; /* worse */
    qualities[1].grandmaster_priority1 = 50;  /* better */
    qualities[2].grandmaster_priority1 = 250; /* worse */

    int best = tsn_bmca_run(&clock, qualities);
    assert(best == 1);
    assert(clock.port_states[1] == TSN_PORT_SLAVE);
    assert(clock.port_states[0] == TSN_PORT_MASTER);
    assert(clock.is_grandmaster == false);

    PASS();
}

void test_two_way_delay(void)
{
    TEST("two_way_delay");
    /* Symmetric 100ns path delay */
    tsn_timestamp_t t1 = {.seconds = 0, .nanoseconds = 0, .fractional_ns = 0};
    tsn_timestamp_t t2 = {.seconds = 0, .nanoseconds = 150, .fractional_ns = 0};
    tsn_timestamp_t t3 = {.seconds = 0, .nanoseconds = 1000, .fractional_ns = 0};
    tsn_timestamp_t t4 = {.seconds = 0, .nanoseconds = 1100, .fractional_ns = 0};
    /* meanPathDelay = ((t4-t1)-(t3-t2))/2
     * = ((1100-0)-(1000-150))/2 = (1100-850)/2 = 125ns */

    int64_t delay = tsn_compute_mean_path_delay(&t1, &t2, &t3, &t4);
    assert(delay == 125LL);

    /* offset = (t2-t1) - delay = 150 - 125 = 25ns */
    int64_t md, off;
    tsn_compute_offset_and_delay(&t1, &t2, &t3, &t4, &md, &off);
    assert(md == 125LL);
    assert(off == 25LL);

    PASS();
}

void test_pdelay(void)
{
    TEST("pdelay");
    tsn_timestamp_t t1 = {.seconds = 0, .nanoseconds = 100, .fractional_ns = 0};
    tsn_timestamp_t t2 = {.seconds = 0, .nanoseconds = 250, .fractional_ns = 0};
    tsn_timestamp_t t3 = {.seconds = 0, .nanoseconds = 500, .fractional_ns = 0};
    tsn_timestamp_t t4 = {.seconds = 0, .nanoseconds = 600, .fractional_ns = 0};
    /* pdelay = ((600-100)-(500-250))/2 = (500-250)/2 = 125ns */
    int64_t pd = tsn_compute_pdelay(&t1, &t2, &t3, &t4);
    assert(pd == 125LL);
    PASS();
}

void test_neighbor_rate_ratio(void)
{
    TEST("neighbor_rate_ratio");
    tsn_timestamp_t t1_prev = {.seconds = 0, .nanoseconds = 0, .fractional_ns = 0};
    tsn_timestamp_t t2_prev = {.seconds = 0, .nanoseconds = 100, .fractional_ns = 0};
    tsn_timestamp_t t1_curr = {.seconds = 0, .nanoseconds = 125000000, .fractional_ns = 0};
    tsn_timestamp_t t2_curr = {.seconds = 0, .nanoseconds = 125000500, .fractional_ns = 0};
    /* rate = (125000000-0)/(125000500-100) ≈ 125000000/125000400 ≈ 0.9999968 */
    double rr = tsn_compute_neighbor_rate_ratio(&t1_prev, &t2_prev, &t1_curr, &t2_curr);
    assert(fabs(rr - 0.9999968) < 1e-6);
    PASS();
}

void test_servo_update(void)
{
    TEST("servo_update");
    tsn_clock_identity_t id;
    memset(id.id, 0x10, 8);
    tsn_gptp_clock_t clock;
    tsn_clock_init(&clock, &id, 1);

    /* Apply an offset of 1000ns */
    tsn_clock_servo_update(&clock, 1000LL, 125000000LL);
    int64_t offset_after = tsn_clock_get_offset(&clock);
    /* Offset should be updated */
    assert(offset_after == 1000LL);

    PASS();
}

void test_clock_is_synchronized(void)
{
    TEST("clock_is_synchronized");
    tsn_clock_identity_t id;
    memset(id.id, 0x20, 8);
    tsn_gptp_clock_t clock;
    tsn_clock_init(&clock, &id, 1);

    /* Initially offset=0 → synchronized within 100ns */
    assert(tsn_clock_is_synchronized(&clock, 100));

    /* Apply large offset → NOT synchronized (500ns > 100ns threshold) */
    tsn_clock_servo_update(&clock, 500LL, 125000000LL);
    assert(!tsn_clock_is_synchronized(&clock, 100));

    /* Apply small residual offset → synchronized again */
    tsn_clock_servo_update(&clock, 5LL, 125000000LL);
    int64_t off = tsn_clock_get_offset(&clock);
    assert(off == 5LL);
    assert(tsn_clock_is_synchronized(&clock, 100));

    PASS();
}

void test_clock_advance(void)
{
    TEST("clock_advance");
    tsn_clock_identity_t id;
    memset(id.id, 0x30, 8);
    tsn_gptp_clock_t clock;
    tsn_clock_init(&clock, &id, 1);

    /* Advance 1 second */
    tsn_clock_advance(&clock, 1000000000LL);
    const tsn_timestamp_t *t = tsn_clock_get_time(&clock);
    assert(t->seconds == 1);
    assert(t->nanoseconds == 0);

    PASS();
}

void test_ptp_announce_init(void)
{
    TEST("ptp_announce_init");
    tsn_clock_identity_t id;
    memset(id.id, 0x50, 8);
    tsn_gptp_clock_t clock;
    tsn_clock_init(&clock, &id, 1);
    clock.priority1 = 100;
    clock.clock_class = TSN_CLOCK_CLASS_6;

    tsn_ptp_announce_t announce;
    tsn_ptp_announce_init(&announce, &clock);
    assert(announce.message_type == TSN_PTP_ANNOUNCE);
    assert(announce.clock_quality.grandmaster_priority1 == 100);
    assert(announce.clock_quality.grandmaster_clock_class == TSN_CLOCK_CLASS_6);
    PASS();
}

void test_ptp_sync_correction(void)
{
    TEST("ptp_sync_correction");
    tsn_timestamp_t ts = {.seconds = 0, .nanoseconds = 0, .fractional_ns = 0};
    tsn_ptp_sync_info_t sync;
    tsn_ptp_sync_info_init(&sync, &ts);
    assert(sync.correction_field_ns == 0);

    tsn_ptp_add_correction(&sync, 500, 200);
    assert(sync.correction_field_ns == 700);

    tsn_ptp_add_correction(&sync, 300, 100);
    assert(sync.correction_field_ns == 1100);

    PASS();
}

int main(void)
{
    printf("=== TSN Clock (gPTP) Tests ===\n\n");
    test_clock_init();
    test_bmca_compare();
    test_bmca_run();
    test_two_way_delay();
    test_pdelay();
    test_neighbor_rate_ratio();
    test_servo_update();
    test_clock_is_synchronized();
    test_clock_advance();
    test_ptp_announce_init();
    test_ptp_sync_correction();
    printf("\n=== Results: %d run, %d passed, %d failed ===\n",
           tests_run, tests_passed, tests_failed);
    return (tests_failed > 0) ? 1 : 0;
}
