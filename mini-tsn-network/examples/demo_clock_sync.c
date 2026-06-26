/**
 * demo_clock_sync.c — gPTP Clock Synchronization Convergence Demo
 *
 * Demonstrates IEEE 802.1AS gPTP two-step clock synchronization:
 *   - BMCA selection of grandmaster
 *   - Two-way delay measurement
 *   - PI servo convergence
 *   - Multi-hop cascaded clock distribution
 *
 * Scenario: 3-bridge linear topology with gPTP
 *   GM(Bridge0) --100ns--> Bridge1 --200ns--> Bridge2
 */

#include "tsn_clock.h"
#include "tsn_core.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

int main(void)
{
    printf("=== gPTP Clock Synchronization Demo ===\n");
    printf("Industrial TSN Network: 3-Bridge Linear Topology\n\n");

    /* Create 3 clock instances (bridges) */
    tsn_gptp_clock_t clocks[3];
    tsn_clock_identity_t ids[3];
    int i;

    for (i = 0; i < 3; i++) {
        memset(ids[i].id, 0, 8);
        ids[i].id[0] = (uint8_t)(i + 1);
        tsn_clock_init(&clocks[i], &ids[i], 2);
    }

    /* Bridge 0 is the Grandmaster (PRTC-locked) */
    clocks[0].priority1 = 0;
    clocks[0].clock_class = TSN_CLOCK_CLASS_6;
    clocks[0].clock_accuracy = TSN_CLOCK_ACCURACY_25NS;
    clocks[0].is_grandmaster = true;

    printf("Bridge 0 (GM):  priority1=%d, class=%d, accuracy=%dns\n",
           clocks[0].priority1, clocks[0].clock_class, 25);

    /* ── BMCA Phase ── */
    printf("\n--- BMCA Phase ---\n");

    /* Bridge 1 receives Announce from Bridge 0 */
    tsn_clock_quality_t quality_from_0;
    memset(&quality_from_0, 0, sizeof(quality_from_0));
    memcpy(quality_from_0.grandmaster_identity.id, ids[0].id, 8);
    quality_from_0.grandmaster_priority1 = clocks[0].priority1;
    quality_from_0.grandmaster_clock_class = clocks[0].clock_class;
    quality_from_0.grandmaster_clock_accuracy = clocks[0].clock_accuracy;
    quality_from_0.steps_removed = 0;

    tsn_clock_quality_t port_qualities_1[2];
    port_qualities_1[0] = quality_from_0;
    memset(&port_qualities_1[1], 0, sizeof(tsn_clock_quality_t));
    port_qualities_1[1].grandmaster_priority1 = 255; /* empty port */

    int slave_port_1 = tsn_bmca_run(&clocks[1], port_qualities_1);
    printf("Bridge 1 BMCA: slave port = %d, isGM = %s\n",
           slave_port_1, clocks[1].is_grandmaster ? "YES" : "NO");
    printf("  Port 0 state: %s\n",
           clocks[1].port_states[0] == TSN_PORT_SLAVE ? "SLAVE" : "MASTER");
    printf("  Port 1 state: %s\n",
           clocks[1].port_states[1] == TSN_PORT_SLAVE ? "SLAVE" : "MASTER");

    /* ── Synchronization Phase ── */
    printf("\n--- Sync Phase (Bridge 1) ---\n");

    /* Bridge 0 sends Sync at t=0 */
    tsn_timestamp_t t1 = {.seconds = 0, .nanoseconds = 0, .fractional_ns = 0};
    /* Bridge 1 receives Sync at t=100ns (link delay) + 5ns (clock offset) */
    tsn_timestamp_t t2 = {.seconds = 0, .nanoseconds = 105, .fractional_ns = 0};

    /* Bridge 1 sends Delay_Req at t=10000ns */
    tsn_timestamp_t t3 = {.seconds = 0, .nanoseconds = 10000, .fractional_ns = 0};
    /* Bridge 0 receives Delay_Req at t=10100ns (link delay) */
    tsn_timestamp_t t4 = {.seconds = 0, .nanoseconds = 10100, .fractional_ns = 0};

    int64_t delay, offset;
    tsn_compute_offset_and_delay(&t1, &t2, &t3, &t4, &delay, &offset);

    printf("Two-Way Measurement:\n");
    printf("  t1 (Sync send):       %lld.%.09d\n",
           (long long)t1.seconds, t1.nanoseconds);
    printf("  t2 (Sync recv):       %lld.%.09d\n",
           (long long)t2.seconds, t2.nanoseconds);
    printf("  t3 (DelayReq send):   %lld.%.09d\n",
           (long long)t3.seconds, t3.nanoseconds);
    printf("  t4 (DelayReq recv):   %lld.%.09d\n",
           (long long)t4.seconds, t4.nanoseconds);
    printf("  meanPathDelay = %lld ns\n", (long long)delay);
    printf("  offsetFromMaster = %lld ns\n", (long long)offset);

    /* Setup clock 1 with measured values */
    clocks[1].mean_path_delay_ns = delay;
    tsn_clock_process_sync(&clocks[1], &t2);
    tsn_clock_process_follow_up(&clocks[1], &t1);

    printf("  Applied offset: %lld ns\n",
           (long long)tsn_clock_get_offset(&clocks[1]));

    /* ── Servo Convergence ── */
    printf("\n--- PI Servo Convergence ---\n");

    int64_t offsets[6] = {105, 80, 45, 20, 5, 2};
    for (i = 0; i < 6; i++) {
        tsn_clock_servo_update(&clocks[1], offsets[i], 125000000LL);
        printf("  Iteration %d: offset=%lld ns → corrected offset=%lld ns\n",
               i + 1,
               (long long)offsets[i],
               (long long)tsn_clock_get_offset(&clocks[1]));
    }

    bool synced = tsn_clock_is_synchronized(&clocks[1], 10);
    printf("  Synchronized (<10ns): %s\n", synced ? "YES" : "NO");

    /* ── Multi-Hop Cascading ── */
    printf("\n--- Multi-Hop Cascading (Bridge 2 via Bridge 1) ---\n");

    /* After Bridge 1 syncs, it becomes master to Bridge 2 */
    /* Simulated: Bridge 1's clock is now ~corrected */
    tsn_clock_advance(&clocks[1], 100000000LL); /* Advance 100ms */

    tsn_timestamp_t t1_2, t2_2;
    t1_2 = clocks[1].local_time;
    /* Bridge 2 receives after 200ns link + 3ns offset */
    t2_2 = t1_2;
    tsn_timestamp_add_ns(&t2_2, 203);

    tsn_clock_process_sync(&clocks[2], &t2_2);
    tsn_clock_process_follow_up(&clocks[2], &t1_2);

    printf("  Bridge 2 offset from Bridge 1: %lld ns\n",
           (long long)tsn_clock_get_offset(&clocks[2]));
    printf("  Accumulated offset from GM: ~%lld ns\n",
           (long long)(llabs(tsn_clock_get_offset(&clocks[1])) +
                       llabs(tsn_clock_get_offset(&clocks[2]))));

    /* ── Summary ── */
    printf("\n=== Synchronization Summary ===\n");
    printf("Bridge 0 (GM):  class=6, accuracy=25ns\n");
    printf("Bridge 1:       offset=%lld ns, rate_ratio=%.9f\n",
           (long long)tsn_clock_get_offset(&clocks[1]),
           clocks[1].rate_ratio);
    printf("Bridge 2:       offset=%lld ns, rate_ratio=%.9f\n",
           (long long)tsn_clock_get_offset(&clocks[2]),
           clocks[2].rate_ratio);

    return 0;
}
