/**
 * tsn_clock.c — IEEE 802.1AS gPTP Clock Synchronization
 *
 * Implements BMCA, PI servo, two-way delay measurement,
 * neighbor rate ratio computation, and clock management.
 *
 * Reference: IEEE 802.1AS-2020
 */

#include "tsn_clock.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

/* ────────────────────────────────────────────────────────────
 * L2: BMCA — Best Master Clock Algorithm (802.1AS-2020 §10.3.6)
 * ──────────────────────────────────────────────────────────── */

int tsn_bmca_compare(const tsn_clock_quality_t *a, const tsn_clock_quality_t *b)
{
    if (!a || !b) return 0;

    /* 1. priority1 (lower is better) */
    if (a->grandmaster_priority1 != b->grandmaster_priority1)
        return (a->grandmaster_priority1 < b->grandmaster_priority1) ? -1 : 1;

    /* 2. clockClass (lower is better) */
    if (a->grandmaster_clock_class != b->grandmaster_clock_class)
        return (a->grandmaster_clock_class < b->grandmaster_clock_class) ? -1 : 1;

    /* 3. clockAccuracy (lower is better) */
    if (a->grandmaster_clock_accuracy != b->grandmaster_clock_accuracy)
        return (a->grandmaster_clock_accuracy < b->grandmaster_clock_accuracy) ? -1 : 1;

    /* 4. offsetScaledLogVariance (lower is better) */
    if (a->grandmaster_offset_scaled_log_variance !=
        b->grandmaster_offset_scaled_log_variance)
        return (a->grandmaster_offset_scaled_log_variance <
                b->grandmaster_offset_scaled_log_variance) ? -1 : 1;

    /* 5. priority2 (lower is better) */
    if (a->grandmaster_priority2 != b->grandmaster_priority2)
        return (a->grandmaster_priority2 < b->grandmaster_priority2) ? -1 : 1;

    /* 6. clockIdentity tiebreaker (lower is better) */
    int i;
    for (i = 0; i < 8; i++) {
        if (a->grandmaster_identity.id[i] != b->grandmaster_identity.id[i])
            return (a->grandmaster_identity.id[i] <
                    b->grandmaster_identity.id[i]) ? -1 : 1;
    }

    return 0; /* Identical quality */
}

int tsn_bmca_run(tsn_gptp_clock_t *clock,
                  const tsn_clock_quality_t port_qualities[])
{
    if (!clock || !port_qualities) return -1;

    /* Build the "best" quality from self */
    tsn_clock_quality_t best;
    memset(&best, 0, sizeof(best));
    memcpy(best.grandmaster_identity.id, clock->identity.id, 8);
    best.grandmaster_priority1 = clock->priority1;
    best.grandmaster_clock_class = clock->clock_class;
    best.grandmaster_clock_accuracy = clock->clock_accuracy;
    best.grandmaster_offset_scaled_log_variance =
        clock->offset_scaled_log_variance;
    best.grandmaster_priority2 = clock->priority2;
    best.steps_removed = 0;

    int best_port = -1; /* -1 means self is best */
    int i;
    for (i = 0; i < clock->num_ports; i++) {
        /* Compare received quality + 1 hop against current best */
        tsn_clock_quality_t candidate = port_qualities[i];
        candidate.steps_removed++;

        if (tsn_bmca_compare(&candidate, &best) < 0) {
            best = candidate;
            best_port = i;
        }
    }

    /* Set port states based on BMCA result */
    for (i = 0; i < clock->num_ports; i++) {
        if (i == best_port) {
            clock->port_states[i] = TSN_PORT_SLAVE;
        } else {
            clock->port_states[i] = TSN_PORT_MASTER;
        }
    }

    clock->is_grandmaster = (best_port < 0);
    return best_port;
}

/* ────────────────────────────────────────────────────────────
 * L3: Clock Initialization & PI Servo
 * ──────────────────────────────────────────────────────────── */

void tsn_clock_init(tsn_gptp_clock_t *clock,
                     const tsn_clock_identity_t *identity,
                     uint8_t num_ports)
{
    if (!clock || !identity) return;

    memset(clock, 0, sizeof(tsn_gptp_clock_t));
    memcpy(&clock->identity, identity, sizeof(tsn_clock_identity_t));
    clock->domain_number = 0;
    clock->priority1 = 248;     /* Default: non-GM-capable */
    clock->priority2 = 248;
    clock->clock_class = TSN_CLOCK_CLASS_248; /* Default */
    clock->clock_accuracy = TSN_CLOCK_ACCURACY_UNKNOWN;
    clock->offset_scaled_log_variance = 0;
    clock->num_ports = (num_ports > TSN_MAX_PORTS_PER_CLOCK) ?
                        TSN_MAX_PORTS_PER_CLOCK : num_ports;
    clock->is_grandmaster = true;   /* Assume GM until BMCA runs */
    clock->rate_ratio = 1.0;
    clock->mean_path_delay_ns = 0;
    clock->offset_from_master_ns = 0;
    clock->neighbor_rate_ratio = 1.0;
    clock->servo_kp = 0.1;
    clock->servo_ki = 0.001;
    clock->servo_integral = 0.0;

    int i;
    for (i = 0; i < clock->num_ports; i++) {
        clock->port_states[i] = TSN_PORT_UNCALIBRATED;
    }
}

void tsn_clock_servo_update(tsn_gptp_clock_t *clock,
                             int64_t offset_ns,
                             int64_t sync_interval_ns)
{
    if (!clock || sync_interval_ns <= 0) return;

    /* PI controller:
     *   correction = Kp * offset + Ki * integral
     *   integral += offset
     */
    double offset_d = (double)offset_ns;
    clock->servo_integral += offset_d;

    double correction = clock->servo_kp * offset_d +
                        clock->servo_ki * clock->servo_integral;

    /* Clamp integral windup */
    if (clock->servo_integral > 1e12) clock->servo_integral = 1e12;
    if (clock->servo_integral < -1e12) clock->servo_integral = -1e12;

    /* Rate adjustment (over sync interval):
     *   rate_ratio -= correction / sync_interval_ns
     */
    double rate_correction = correction / (double)sync_interval_ns;
    clock->rate_ratio -= rate_correction;

    /* Apply offset correction to local time */
    tsn_timestamp_add_ns(&clock->local_time, -offset_ns);

    clock->offset_from_master_ns = offset_ns;
}

void tsn_clock_process_sync(tsn_gptp_clock_t *clock,
                             const tsn_timestamp_t *t2)
{
    if (!clock || !t2) return;
    clock->last_sync_egress = *t2; /* t2 is the slave-side reception time */
}

void tsn_clock_process_follow_up(tsn_gptp_clock_t *clock,
                                  const tsn_timestamp_t *t1)
{
    if (!clock || !t1) return;

    /* offset = (t2 - t1) - meanPathDelay */
    int64_t t2_minus_t1 = tsn_timestamp_diff_ns(
        &clock->last_sync_egress, t1);

    int64_t offset = t2_minus_t1 - clock->mean_path_delay_ns;
    clock->offset_from_master_ns = offset;

    /* Update PI servo */
    tsn_clock_servo_update(clock, offset, 125000000LL); /* Default 125ms sync interval */
}

/* ────────────────────────────────────────────────────────────
 * L4: Two-Way Delay Measurement (802.1AS-2020 §11.2.3)
 * ──────────────────────────────────────────────────────────── */

int64_t tsn_compute_mean_path_delay(const tsn_timestamp_t *t1,
                                     const tsn_timestamp_t *t2,
                                     const tsn_timestamp_t *t3,
                                     const tsn_timestamp_t *t4)
{
    if (!t1 || !t2 || !t3 || !t4) return 0;

    /* meanPathDelay = ((t4 − t1) − (t3 − t2)) / 2 */
    int64_t t4_m_t1 = tsn_timestamp_diff_ns(t4, t1);
    int64_t t3_m_t2 = tsn_timestamp_diff_ns(t3, t2);
    return (t4_m_t1 - t3_m_t2) / 2;
}

void tsn_compute_offset_and_delay(const tsn_timestamp_t *t1,
                                   const tsn_timestamp_t *t2,
                                   const tsn_timestamp_t *t3,
                                   const tsn_timestamp_t *t4,
                                   int64_t *mean_delay_ns,
                                   int64_t *offset_ns)
{
    if (!t1 || !t2 || !t3 || !t4) {
        if (mean_delay_ns) *mean_delay_ns = 0;
        if (offset_ns) *offset_ns = 0;
        return;
    }

    int64_t delay = tsn_compute_mean_path_delay(t1, t2, t3, t4);

    /* offset = (t2 - t1) - delay */
    int64_t t2_m_t1 = tsn_timestamp_diff_ns(t2, t1);
    int64_t offset = t2_m_t1 - delay;

    if (mean_delay_ns) *mean_delay_ns = delay;
    if (offset_ns) *offset_ns = offset;
}

int64_t tsn_compute_pdelay(const tsn_timestamp_t *t1,
                            const tsn_timestamp_t *t2,
                            const tsn_timestamp_t *t3,
                            const tsn_timestamp_t *t4)
{
    /* Pdelay = ((t4 − t1) − (t3 − t2)) / 2
     * Same formula as meanPathDelay, applied per-link. */
    return tsn_compute_mean_path_delay(t1, t2, t3, t4);
}

double tsn_compute_neighbor_rate_ratio(const tsn_timestamp_t *t1_prev,
                                        const tsn_timestamp_t *t2_prev,
                                        const tsn_timestamp_t *t1_curr,
                                        const tsn_timestamp_t *t2_curr)
{
    if (!t1_prev || !t2_prev || !t1_curr || !t2_curr) return 1.0;

    /* neighborRateRatio = (t1_curr − t1_prev) / (t2_curr − t2_prev) */
    int64_t dt1 = tsn_timestamp_diff_ns(t1_curr, t1_prev);
    int64_t dt2 = tsn_timestamp_diff_ns(t2_curr, t2_prev);

    if (dt2 == 0) return 1.0;
    return (double)dt1 / (double)dt2;
}

/* ────────────────────────────────────────────────────────────
 * L5: Clock Management
 * ──────────────────────────────────────────────────────────── */

void tsn_clock_set_servo_gains(tsn_gptp_clock_t *clock,
                                double kp, double ki)
{
    if (!clock) return;
    clock->servo_kp = kp;
    clock->servo_ki = ki;
}

int64_t tsn_clock_get_offset(const tsn_gptp_clock_t *clock)
{
    if (!clock) return 0;
    return clock->offset_from_master_ns;
}

void tsn_clock_advance(tsn_gptp_clock_t *clock, int64_t delta_ns)
{
    if (!clock) return;

    /* Apply rate correction */
    int64_t corrected_delta = (int64_t)((double)delta_ns * clock->rate_ratio);
    tsn_timestamp_add_ns(&clock->local_time, corrected_delta);
}

const tsn_timestamp_t *tsn_clock_get_time(const tsn_gptp_clock_t *clock)
{
    if (!clock) return NULL;
    return &clock->local_time;
}

bool tsn_clock_is_synchronized(const tsn_gptp_clock_t *clock,
                                int64_t threshold_ns)
{
    if (!clock) return false;

    int64_t abs_offset = clock->offset_from_master_ns;
    if (abs_offset < 0) abs_offset = -abs_offset;

    return (abs_offset <= threshold_ns);
}

/* ────────────────────────────────────────────────────────────
 * gPTP Message Construction
 * ──────────────────────────────────────────────────────────── */

void tsn_ptp_announce_init(tsn_ptp_announce_t *announce,
                            const tsn_gptp_clock_t *clock)
{
    if (!announce || !clock) return;

    memset(announce, 0, sizeof(tsn_ptp_announce_t));
    announce->message_type = TSN_PTP_ANNOUNCE;
    announce->domain_number = clock->domain_number;

    /* Fill clock quality */
    memcpy(announce->clock_quality.grandmaster_identity.id,
           clock->identity.id, 8);
    announce->clock_quality.grandmaster_priority1 = clock->priority1;
    announce->clock_quality.grandmaster_clock_class = clock->clock_class;
    announce->clock_quality.grandmaster_clock_accuracy = clock->clock_accuracy;
    announce->clock_quality.grandmaster_offset_scaled_log_variance =
        clock->offset_scaled_log_variance;
    announce->clock_quality.grandmaster_priority2 = clock->priority2;
    announce->clock_quality.steps_removed = 0;
}

void tsn_ptp_sync_info_init(tsn_ptp_sync_info_t *sync,
                             const tsn_timestamp_t *origin_ts)
{
    if (!sync || !origin_ts) return;

    memset(sync, 0, sizeof(tsn_ptp_sync_info_t));
    sync->origin_timestamp = *origin_ts;
    sync->sequence_id = 0;
    sync->domain_number = 0;
    sync->correction_field_ns = 0;
}

void tsn_ptp_add_correction(tsn_ptp_sync_info_t *sync,
                             int64_t residence_ns, int64_t link_delay_ns)
{
    if (!sync) return;
    /* correctionField accumulates residence time + link delay
     * in sub-nanosecond units per 802.1AS (2^-16 ns). Here we
     * track it as integer nanoseconds for simplicity. */
    sync->correction_field_ns += (uint16_t)(residence_ns + link_delay_ns);
}
