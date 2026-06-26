/**
 * demo_frer.c — FRER Seamless Redundancy Demo
 *
 * Demonstrates IEEE 802.1CB Frame Replication and Elimination:
 *   - Sequence generation at talker
 *   - Replication onto 2 redundant paths
 *   - Sequence recovery at listener (with packet reordering)
 *   - Duplicate elimination
 *   - Reliability analysis
 *
 * Scenario: Safety-critical industrial sensor over redundant paths
 *   Path A: primary (BER 1e-12) — 100% of frames arrive in order
 *   Path B: secondary (BER 1e-8) — some frames lost/reordered
 */

#include "tsn_redundancy.h"
#include "tsn_core.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

int main(void)
{
    printf("=== FRER Seamless Redundancy Demo ===\n");
    printf("Safety-Critical Industrial Sensor with Dual Paths\n\n");

    /* Initialize talker */
    tsn_frer_talker_t talker;
    tsn_frer_talker_init(&talker, 0xDEADBEEFCAFE0001ULL);

    /* Initialize listener with 100ms timeout */
    tsn_frer_listener_t listener;
    tsn_frer_listener_init(&listener, 0xDEADBEEFCAFE0001ULL,
                            5,     /* max lost tolerance */
                            100000000ULL); /* 100ms reset timeout */

    tsn_timestamp_t arrival;
    memset(&arrival, 0, sizeof(arrival));

    printf("--- Sequence Generation (Talker) ---\n");
    /* Generate 10 frames */
    uint32_t seqs[10];
    int i;
    for (i = 0; i < 10; i++) {
        seqs[i] = tsn_frer_next_sequence(&talker);
        printf("  Generated seq %u\n", seqs[i]);
    }

    printf("\n--- Path Simulation (2 Redundant Paths) ---\n");
    printf("Path A (Primary, BER=1e-12): delivers all in order\n");
    printf("Path B (Secondary, BER=1e-8): loses frame 3, reorders frame 7\n");

    /* Simulate reception pattern:
     * Path A:  0, 1, 2, 3, 4, 5, 6, 7, 8, 9  (all in order)
     * Path B:  0, 1, 2,    4, 5, 7, 6, 8, 9  (loses 3, reorders 6-7)
     */

    /* Order of arrival (interleaved from both paths):
     * A0, A1, B0, A2, B1, B2, A3, B4(tag=4), A4, B5, A5, B7(tag=7),
     * A6, B6(tag=6), A7, B8, A8, B9, A9
     */
    printf("\n--- Listener Recovery ---\n");
    struct { uint32_t seq; bool expect_pass; } arrivals[] = {
        {0, true},   /* A0: seq=0, expected=0 → PASS */
        {1, true},   /* A1: seq=1, expected=1 → PASS */
        {0, false},  /* B0: duplicate → ELIMINATE */
        {2, true},   /* A2: seq=2, expected=2 → PASS */
        {1, false},  /* B1: duplicate → ELIMINATE */
        {2, false},  /* B2: duplicate → ELIMINATE */
        {3, true},   /* A3: seq=3, expected=3 → PASS */
        {4, false},  /* B4: seq=4, expected=4 → BUFFER (no A4 yet) */
        {5, false},  /* B5: seq=5, BUFFER (gap at 4) */
        {4, true},   /* A4: seq=4, expected=4 → PASS + flush buffered 5 */
        {7, false},  /* B7: seq=7, BUFFER (gap at 6) */
        {5, false},  /* B5: duplicate (already flushed) → ELIMINATE */
        {6, true},   /* A6: seq=6, expected=6 → PASS + flush buffered 7 */
        {6, false},  /* B6: duplicate → ELIMINATE */
        {7, false},  /* A7: duplicate (already flushed from buffer) → ELIMINATE */
        {8, true},   /* B8: seq=8, expected=8 → PASS */
        {9, true},   /* A9: seq=9, expected=9 → PASS */
        {8, false}   /* B8: duplicate → ELIMINATE */
    };
    int n_arrivals = sizeof(arrivals) / sizeof(arrivals[0]);

    uint32_t passed_count = 0;
    uint32_t eliminated_count = 0;
    int arrival_idx;

    for (arrival_idx = 0; arrival_idx < n_arrivals; arrival_idx++) {
        uint32_t seq = arrivals[arrival_idx].seq;
        bool expected = arrivals[arrival_idx].expect_pass;

        arrival.nanoseconds += 1000; /* 1us between arrivals */
        arrival.nanoseconds += 1000000; /* Simulate time passage */

        bool result = tsn_frer_process_frame(&listener, seq, &arrival);

        printf("  Arrival %2d: seq=%u → %s",
               arrival_idx, seq, result ? "PASS" : "ELIMINATE");

        if (result && !expected) {
            printf(" *** UNEXPECTED PASS (expected eliminate) ***");
        } else if (!result && expected) {
            printf(" *** UNEXPECTED ELIMINATE (expected pass) ***");
        }
        printf("\n");

        if (result) passed_count++;
        else eliminated_count++;
    }

    /* Final stats */
    uint32_t p, e, l;
    tsn_frer_get_stats(&listener, &p, &e, &l);
    printf("\n--- FRER Statistics ---\n");
    printf("  Frames passed:      %u\n", p);
    printf("  Frames eliminated:  %u\n", e);
    printf("  Frames lost:        %u\n", l);
    printf("  Pass rate:          %.1f%%\n",
           100.0 * (double)p / (double)(p + e + l));

    /* ── Reliability Analysis ── */
    printf("\n--- Reliability Analysis ---\n");
    double ber_a = 1e-12;
    double ber_b = 1e-8;
    uint16_t frame_size = 1522 * 8; /* 1522 bytes in bits */

    double p_loss_a = 1.0 - pow(1.0 - ber_a, (double)frame_size);
    double p_loss_b = 1.0 - pow(1.0 - ber_b, (double)frame_size);

    printf("Path A BER=%.0e, frame_size=%u bits\n", ber_a, frame_size);
    printf("  PER_A = %.2e\n", p_loss_a);
    printf("Path B BER=%.0e\n", ber_b);
    printf("  PER_B = %.2e\n", p_loss_b);

    /* Combined: probability of losing both replicas */
    double p_loss_combined = p_loss_a * p_loss_b;
    printf("P(both lost) = %.2e * %.2e = %.2e\n",
           p_loss_a, p_loss_b, p_loss_combined);

    double reliability = 1.0 - p_loss_combined;
    printf("Reliability = %.10f (%d nines)\n", reliability,
           (int)(-log10(1.0 - reliability)));

    /* Number of replicas needed for 99.9999% reliability */
    double target = 0.999999;
    double worst_per = (p_loss_a > p_loss_b) ? p_loss_a : p_loss_b;
    uint8_t n_needed = tsn_frer_replicas_for_reliability(worst_per, target);
    printf("Replicas needed for %.4f%% reliability: %u\n",
           target * 100.0, n_needed);

    /* MTBF at 1000 fps */
    double mtbf = tsn_frer_mtbf(worst_per, 2, 1000.0);
    printf("MTBF (2 replicas, 1000 fps): %.1f seconds\n", mtbf);

    return 0;
}
