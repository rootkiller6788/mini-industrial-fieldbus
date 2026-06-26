/**
 * demo_cbs.c — Credit-Based Shaper Demo for Automotive TSN
 *
 * Demonstrates IEEE 802.1Qav Credit-Based Shaper (CBS) behavior
 * for automotive in-vehicle Ethernet backbone.
 *
 * Scenario: Automotive Ethernet backbone with
 *   - Class A (SR_A, priority 3): control + sensor fusion
 *   - Class B (SR_B, priority 2): infotainment + diagnostics
 *   - Background: OTA updates, telemetry
 *
 * Reference: IEEE 802.1Q-2018 §8.6.8.2, Annex L
 */

#include "tsn_scheduler.h"
#include "tsn_core.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    printf("=== CBS Demo: Automotive Ethernet Backbone ===\n\n");

    /* 1 Gbps automotive Ethernet backbone */
    const uint16_t LINK_SPEED = 1000; /* Mbps */
    const uint32_t CYCLE_TIME = 1000000; /* 1 ms cycle */

    tsn_port_scheduler_t scheduler;
    tsn_port_scheduler_init(&scheduler, LINK_SPEED, CYCLE_TIME);

    /* Configure CBS for SR Class A (priority 3) */
    printf("--- CBS Configuration ---\n");
    tsn_cbs_config_t *cbs_a = &scheduler.cbs[3];
    /* idleSlope = 25% of link, sendSlope = 75% */
    tsn_cbs_init(cbs_a, 250000, 750000, 1522);

    printf("SR Class A (priority 3):\n");
    printf("  idleSlope = %u kbps\n", cbs_a->idle_slope_kbps);
    printf("  sendSlope = %u kbps\n", cbs_a->send_slope_kbps);
    printf("  hiCredit  = %d\n", cbs_a->hi_credit);
    printf("  loCredit  = %d\n", cbs_a->lo_credit);

    /* Configure CBS for SR Class B (priority 2) */
    tsn_cbs_config_t *cbs_b = &scheduler.cbs[2];
    tsn_cbs_init(cbs_b, 200000, 800000, 1522);

    printf("\nSR Class B (priority 2):\n");
    printf("  idleSlope = %u kbps\n", cbs_b->idle_slope_kbps);
    printf("  sendSlope = %u kbps\n", cbs_b->send_slope_kbps);
    printf("  hiCredit  = %d\n", cbs_b->hi_credit);
    printf("  loCredit  = %d\n", cbs_b->lo_credit);

    /* ── Credit Evolution Simulation ── */
    printf("\n--- Credit Evolution Simulation (SR Class A) ---\n");
    printf("Time(us) | Credit(bits) | State\n");
    printf("---------|--------------|------------------\n");

    cbs_a->current_credit = 0;
    uint64_t t;

    /* 1. Idle period (500us) — credit stays at 0 */
    for (t = 0; t < 500000; t += 100000) {
        tsn_cbs_credit_update(cbs_a, 100000, false, false);
        printf("%8lu | %12d | Idle (no frames)\n",
               (unsigned long)(t + 100000) / 1000, cbs_a->current_credit);
    }

    /* 2. Frame arrival — 1500-byte frame (12000 bits)
     *    Transmission starts → credit decreases */
    printf("            |              | [1500B frame arrives]\n");
    uint64_t tx_time = tsn_transmission_time_ns(1500, LINK_SPEED);
    uint64_t tx_elapsed = 0;
    uint64_t step = 1000; /* 1us steps */
    int step_count = 0;
    while (tx_elapsed < tx_time) {
        uint64_t actual_step = (tx_elapsed + step > tx_time) ?
                                (tx_time - tx_elapsed) : step;
        tsn_cbs_credit_update(cbs_a, actual_step, true, true);
        tx_elapsed += actual_step;
        step_count++;
        if (step_count % 4 == 0) { /* Print every 4us */
            printf("%8lu | %12d | Transmitting\n",
                   (unsigned long)(500 + tx_elapsed) / 1000,
                   cbs_a->current_credit);
        }
    }
    printf("%8lu | %12d | Transmission complete\n",
           (unsigned long)(500 + tx_elapsed) / 1000, cbs_a->current_credit);

    /* 3. Credit recovery — credit < 0, frames queued
     *    → credit increases at idleSlope */
    printf("            |              | [Credit recovery: waiting]\n");
    for (t = 0; t < 30 && cbs_a->current_credit < 0; t += 10000) {
        tsn_cbs_credit_update(cbs_a, 10000, false, true);
        printf("%8lu | %12d | Recovery\n",
               (unsigned long)(500 + tx_elapsed + t + 10000) / 1000,
               cbs_a->current_credit);
    }

    /* ── Delay Analysis ── */
    printf("\n--- Worst-Case Delay Analysis ---\n");

    uint64_t max_interference = 1522ULL * 8; /* Max lower-priority frame */
    uint64_t max_frame = 1500ULL * 8;

    uint64_t delay_a = tsn_cbs_max_delay(cbs_a, max_interference, max_frame);
    printf("SR Class A worst-case delay: %lu ns (%.2f us)\n",
           (unsigned long)delay_a, (double)delay_a / 1000.0);

    uint64_t delay_b = tsn_cbs_max_delay(cbs_b, max_interference, max_frame);
    printf("SR Class B worst-case delay: %lu ns (%.2f us)\n",
           (unsigned long)delay_b, (double)delay_b / 1000.0);

    /* Comparison with strict priority */
    printf("\n--- Comparison: CBS vs Strict Priority ---\n");
    tsn_stream_id_t stream_a;
    memset(&stream_a, 0, sizeof(stream_a));
    stream_a.priority = 3;
    stream_a.max_frame_size = 1500;

    tsn_bridge_t bridge;
    memset(&bridge, 0, sizeof(bridge));
    bridge.port_speed_mbps[0] = 1000;
    bridge.bridge_delay_ns = 1000;

    /* CBS bounds are tighter than strict priority */
    printf("CBS worst-case:          %lu ns\n", (unsigned long)delay_a);
    printf("Strict Priority (approx): ~%u ns (1500*8*1000/1000 + 4*1522*8*1000/1000)\n",
           1500 * 8 + 4 * 1522 * 8);
    printf("CBS advantage: bounded credit prevents starvation\n");

    /* ── Guard Band ── */
    printf("\n--- Frame Preemption Parameters ---\n");
    uint64_t guard_band = tsn_preemption_guard_band(1000, 64);
    printf("Guard band for 1Gbps: %lu ns\n", (unsigned long)guard_band);

    /* Express frame can preempt if enough time remains */
    uint64_t next_close = 5000; /* 5us to next gate close */
    uint64_t express_tx = tsn_transmission_time_ns(200, 1000); /* 200-byte express frame */
    bool can_preempt = tsn_preemption_possible(next_close, express_tx);
    printf("Express (200B) preemption in 5us window: %s\n",
           can_preempt ? "YES" : "NO");

    return 0;
}
