/**
 * test_tsn_scheduler.c — Tests for TSN Scheduling
 */

#include "tsn_scheduler.h"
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

void test_gcl_init(void)
{
    TEST("gcl_init");
    tsn_gate_control_list_t gcl;
    tsn_gcl_init(&gcl, 1000000, 0);
    assert(gcl.cycle_time_ns == 1000000);
    assert(gcl.num_entries == 0);
    assert(!tsn_gcl_validate_coverage(&gcl)); /* empty GCL not valid */
    PASS();
}

void test_gcl_add_query(void)
{
    TEST("gcl_add_query");
    tsn_gate_control_list_t gcl;
    tsn_gcl_init(&gcl, 1000, 0);

    tsn_gate_state_t gates1[8] = { TSN_GATE_OPEN, TSN_GATE_OPEN,
        TSN_GATE_CLOSED, TSN_GATE_CLOSED, TSN_GATE_CLOSED,
        TSN_GATE_CLOSED, TSN_GATE_CLOSED, TSN_GATE_CLOSED };
    tsn_gcl_add_entry(&gcl, gates1, 500);

    tsn_gate_state_t gates2[8] = { TSN_GATE_CLOSED, TSN_GATE_CLOSED,
        TSN_GATE_OPEN, TSN_GATE_OPEN, TSN_GATE_CLOSED,
        TSN_GATE_CLOSED, TSN_GATE_CLOSED, TSN_GATE_CLOSED };
    tsn_gcl_add_entry(&gcl, gates2, 500);

    assert(tsn_gcl_validate_coverage(&gcl));

    /* Query at different times */
    assert(tsn_gcl_query(&gcl, 0, 100) == TSN_GATE_OPEN);
    assert(tsn_gcl_query(&gcl, 2, 100) == TSN_GATE_CLOSED);
    assert(tsn_gcl_query(&gcl, 2, 600) == TSN_GATE_OPEN);
    PASS();
}

void test_gcl_get_active(void)
{
    TEST("gcl_get_active");
    tsn_gate_control_list_t gcl;
    tsn_gcl_init(&gcl, 2000, 0);
    tsn_gate_state_t g[8] = { TSN_GATE_OPEN };
    tsn_gcl_add_entry(&gcl, g, 1000);
    tsn_gcl_add_entry(&gcl, g, 1000);

    assert(tsn_gcl_get_active_entry(&gcl, 500) == 0);
    assert(tsn_gcl_get_active_entry(&gcl, 1500) == 1);
    PASS();
}

void test_cbs_init(void)
{
    TEST("cbs_init");
    tsn_cbs_config_t cbs;
    tsn_cbs_init(&cbs, 500000, 1000000, 1522); /* idle=500Mbps, send=1Gbps not possible */
    /* idleSlope > sendSlope is required for non-negative credit bounds */
    /* Actually standard says idleSlope < sendSlope (negative slope on send) */
    tsn_cbs_config_t cbs2;
    tsn_cbs_init(&cbs2, 250000, 750000, 1522); /* idle=250M, send=750M */
    /* idle < send → lo_credit negative (bounded) */
    assert(cbs2.lo_credit <= 0);
    assert(cbs2.hi_credit >= 0);
    PASS();
}

void test_cbs_credit_update(void)
{
    TEST("cbs_credit_update");
    tsn_cbs_config_t cbs;
    memset(&cbs, 0, sizeof(cbs));
    cbs.idle_slope_kbps = 250000;
    cbs.send_slope_kbps = 750000;
    cbs.current_credit = 0;

    /* Positive credit, no frames queued → reset to 0 */
    cbs.current_credit = 1000;
    tsn_cbs_credit_update(&cbs, 1000, false, false);
    assert(cbs.current_credit == 0);

    /* Transmitting: credit decreases at sendSlope */
    cbs.current_credit = 0;
    tsn_cbs_credit_update(&cbs, 1000000, true, true);
    /* sendSlope = 750Mbps, dt=1ms → delta = 750000*1000*0.001 = 750000 bits */
    /* Credit decreases by ~750000 */
    assert(cbs.current_credit < 0);

    /* Idle: credit recovers */
    cbs.current_credit = -500000;
    tsn_cbs_credit_update(&cbs, 2000000, false, true);
    /* idleSlope = 250Mbps, dt=2ms → +500000 bits → credit ~0 */
    assert(cbs.current_credit >= -1000);

    PASS();
}

void test_cbs_eligible(void)
{
    TEST("cbs_eligible");
    tsn_cbs_config_t cbs;
    memset(&cbs, 0, sizeof(cbs));
    cbs.current_credit = 100;
    assert(tsn_cbs_eligible(&cbs, true));   /* credit≥0, has queued → eligible */
    assert(!tsn_cbs_eligible(&cbs, false)); /* no queued → not eligible */

    cbs.current_credit = -100;
    assert(!tsn_cbs_eligible(&cbs, true));  /* credit<0 → not eligible */

    PASS();
}

void test_cbs_max_delay(void)
{
    TEST("cbs_max_delay");
    tsn_cbs_config_t cbs;
    tsn_cbs_init(&cbs, 250000, 750000, 1522); /* idle=250M, send=750M */
    /* max_interference=1522*8=12176, max_frame=1522*8=12176 */

    uint64_t delay = tsn_cbs_max_delay(&cbs, 12176, 12176);
    /* CBS max delay should be bounded (> 0) */
    assert(delay > 0);
    assert(delay < UINT64_MAX);

    PASS();
}

void test_preemption_guard_band(void)
{
    TEST("preemption_guard_band");
    /* 1 Gbps link, 64-byte fragment → guard band */
    uint64_t gb = tsn_preemption_guard_band(1000, 64);
    /* (64+20)*8 = 672 bits, *1000ns / 1000Mbps = 672 ns */
    assert(gb >= 600 && gb <= 800);

    PASS();
}

void test_transmission_time(void)
{
    TEST("transmission_time");
    /* 1522-byte frame at 1Gbps */
    uint64_t tx = tsn_transmission_time_ns(1522, 1000);
    /* (1522+42)*8 * 1000 / 1000 = 1564*8 = 12512 ns */
    assert(tx > 12000 && tx < 13000);

    PASS();
}

void test_port_scheduler_init(void)
{
    TEST("port_scheduler_init");
    tsn_port_scheduler_t scheduler;
    tsn_port_scheduler_init(&scheduler, 1000, 1000000);
    assert(scheduler.port_speed_mbps == 1000);
    assert(scheduler.gcl.cycle_time_ns == 1000000);
    assert(scheduler.num_streams == 0);
    PASS();
}

int main(void)
{
    printf("=== TSN Scheduler Tests ===\n\n");
    test_gcl_init();
    test_gcl_add_query();
    test_gcl_get_active();
    test_cbs_init();
    test_cbs_credit_update();
    test_cbs_eligible();
    test_cbs_max_delay();
    test_preemption_guard_band();
    test_transmission_time();
    test_port_scheduler_init();
    printf("\n=== Results: %d run, %d passed, %d failed ===\n",
           tests_run, tests_passed, tests_failed);
    return (tests_failed > 0) ? 1 : 0;
}
