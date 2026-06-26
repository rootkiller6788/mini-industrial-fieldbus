/**
 * demo_tas_schedule.c — TAS Gate Scheduling for Industrial Robot Control
 *
 * Demonstrates IEEE 802.1Qbv Time-Aware Shaper gate control list
 * construction for a real-time industrial control application.
 *
 * Scenario: Robot arm controller with 3 streams:
 *   - Control loop: 100us cycle, 100-byte frames, priority 5
 *   - Sensor data: 500us cycle, 500-byte frames, priority 4
 *   - Video monitoring: 5ms cycle, 1500-byte frames, priority 3
 *
 * Reference: Craciunas et al. (RTNS 2016)
 */

#include "tsn_scheduler.h"
#include "tsn_core.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    printf("=== TSN TAS Schedule Demo ===\n");
    printf("Industrial Robot Cell with 3 Scheduled Streams\n\n");

    /* Initialize a 1 Gbps port scheduler with 1ms cycle */
    tsn_port_scheduler_t scheduler;
    tsn_port_scheduler_init(&scheduler, 1000, 1000000ULL); /* 1Gbps, 1ms cycle */

    /* Define 3 streams */
    tsn_stream_schedule_t streams[3];
    memset(streams, 0, sizeof(streams));

    /* Stream 1: Control loop (highest priority) */
    streams[0].stream.stream_id = 1;
    streams[0].stream.priority = 5;
    streams[0].stream.max_frame_size = 100;
    streams[0].stream.min_frame_size = 64;
    streams[0].stream.traffic_class = TSN_CLASS_CONTROL;
    streams[0].stream.interval_ns = 100000ULL; /* 100us */
    streams[0].stream.max_interval_frames = 1;
    memcpy(streams[0].stream.dest_mac,
           (uint8_t[]){0x01, 0x80, 0xC2, 0x00, 0x00, 0x01}, 6);

    /* Stream 2: Sensor data */
    streams[1].stream.stream_id = 2;
    streams[1].stream.priority = 4;
    streams[1].stream.max_frame_size = 500;
    streams[1].stream.min_frame_size = 64;
    streams[1].stream.traffic_class = TSN_CLASS_VOICE;
    streams[1].stream.interval_ns = 500000ULL; /* 500us */
    streams[1].stream.max_interval_frames = 1;
    memcpy(streams[1].stream.dest_mac,
           (uint8_t[]){0x01, 0x80, 0xC2, 0x00, 0x00, 0x02}, 6);

    /* Stream 3: Video monitoring */
    streams[2].stream.stream_id = 3;
    streams[2].stream.priority = 3;
    streams[2].stream.max_frame_size = 1500;
    streams[2].stream.min_frame_size = 200;
    streams[2].stream.traffic_class = TSN_CLASS_VIDEO;
    streams[2].stream.interval_ns = 5000000ULL; /* 5ms */
    streams[2].stream.max_interval_frames = 1;
    memcpy(streams[2].stream.dest_mac,
           (uint8_t[]){0x01, 0x80, 0xC2, 0x00, 0x00, 0x03}, 6);

    /* Run the TAS schedule synthesis */
    int result = tsn_tas_schedule_single_port(&scheduler, streams, 3);

    printf("Schedule synthesis result: %s\n\n", result == 0 ? "OK" : "FAILED");

    /* Display per-stream scheduling results */
    int i;
    for (i = 0; i < 3; i++) {
        printf("Stream %d (prio=%d, size=%uB):\n",
               i + 1,
               streams[i].stream.priority,
               streams[i].stream.max_frame_size);
        if (streams[i].is_scheduled) {
            uint64_t tx_time = tsn_transmission_time_ns(
                streams[i].stream.max_frame_size, 1000);
            printf("  Scheduled: YES\n");
            printf("  Offset:    %lu ns\n", (unsigned long)streams[i].offset_ns);
            printf("  Duration:  %lu ns\n", (unsigned long)streams[i].duration_ns);
            printf("  TX Time:   %lu ns\n", (unsigned long)tx_time);
            printf("  Window ID: %u\n\n", streams[i].window_id);
        } else {
            printf("  Scheduled: NO (could not fit in cycle)\n\n");
        }
    }

    /* Display the GCL */
    printf("Gate Control List (%u entries, %lu ns cycle):\n",
           scheduler.gcl.num_entries,
           (unsigned long)scheduler.gcl.cycle_time_ns);

    /* Build a simple GCL from stream schedule */
    tsn_gate_state_t gates[TSN_NUM_CLASSES];
    int q;
    for (q = 0; q < TSN_NUM_CLASSES; q++) {
        gates[q] = TSN_GATE_CLOSED;
    }
    /* Open gates that are scheduled */
    for (i = 0; i < 3; i++) {
        if (streams[i].is_scheduled) {
            uint8_t p = streams[i].stream.priority;
            if (p < TSN_NUM_CLASSES) {
                gates[p] = TSN_GATE_OPEN;
            }
        }
    }

    uint64_t remaining = scheduler.gcl.cycle_time_ns;
    uint64_t used = 0;
    for (i = 0; i < 3; i++) {
        if (streams[i].is_scheduled) {
            used += streams[i].duration_ns +
                    tsn_preemption_guard_band(1000, 64);
        }
    }
    if (used < remaining) remaining -= used;

    /* Open window: scheduled traffic gates open */
    tsn_gcl_add_entry(&scheduler.gcl, gates, used > 0 ? used : scheduler.gcl.cycle_time_ns);

    printf("  Entry 0: [");
    for (q = 0; q < 8; q++) {
        printf("%s", gates[q] == TSN_GATE_OPEN ? "O" : "C");
        if (q < 7) printf(",");
    }
    printf("] for %lu ns\n\n", (unsigned long)(used > 0 ? used : scheduler.gcl.cycle_time_ns));

    /* Validation */
    printf("Schedule Coverage: %s\n",
           tsn_gcl_validate_coverage(&scheduler.gcl) ? "COMPLETE" : "INCOMPLETE");

    /* Compute guard band */
    uint64_t guard_band = tsn_preemption_guard_band(1000, 64);
    printf("Guard Band (64B fragment @ 1Gbps): %lu ns\n",
           (unsigned long)guard_band);

    return 0;
}
