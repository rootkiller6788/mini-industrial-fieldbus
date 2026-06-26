/**
 * ie_time_sync.c -- Precision Time Protocol Implementation
 * Implements PTP offset/delay computation, BMCA, PI clock servo,
 * transparent clock correction, and timestamp error analysis.
 * L1: PTP clock types, L2: Sync/Delay exchange, L4: CRLB for timestamps
 * L5: PI servo, BMCA, L6: Transparent clock correction
 */
#include "ie_time_sync.h"
#include <string.h>
#include <math.h>
#include <stdio.h>

int ptp_compute_offset_and_delay(ptp_slave_state_t *state) {
    /* Compute clock offset and mean path delay from PTP timestamps.
     * Requires all four timestamps (t1..t4) to be valid.
     * offset = (t2 - t1) - delay = [(t2-t1) - (t4-t3)] / 2
     * delay  = [(t2 - t1) + (t4 - t3)] / 2
     * Returns 0 on success, -1 if timestamps incomplete. */
    if (!state || !state->sync_received || !state->delay_resp_received)
        return -1;
    double t1_ns = ptp_ts_to_ns(&state->t1);
    double t2_ns = ptp_ts_to_ns(&state->t2);
    double t3_ns = ptp_ts_to_ns(&state->t3);
    double t4_ns = ptp_ts_to_ns(&state->t4);
    state->mean_path_delay_ns = ((t2_ns - t1_ns) + (t4_ns - t3_ns)) * 0.5;
    state->offset_from_master_ns = (t2_ns - t1_ns) - state->mean_path_delay_ns;
    return 0;
}

double ptp_ts_to_ns(const ptp_timestamp_t *ts) {
    if (!ts) return 0.0;
    return (double)ts->seconds * 1e9 + (double)ts->nanoseconds;
}

void ptp_ns_to_ts(double ns, ptp_timestamp_t *ts) {
    if (!ts) return;
    if (ns < 0.0) ns = 0.0;
    ts->seconds = (uint64_t)(ns / 1e9);
    ts->nanoseconds = (uint32_t)(ns - (double)ts->seconds * 1e9);
}

double ptp_ts_diff_ns(const ptp_timestamp_t *a, const ptp_timestamp_t *b) {
    if (!a || !b) return 0.0;
    return ptp_ts_to_ns(b) - ptp_ts_to_ns(a);
}

/* ---- Timestamp Error Analysis (L4) ---- */
double ptp_crlb_timestamp_std_ns(double snr_db, double bandwidth_hz) {
    /* Cramer-Rao Lower Bound for timestamp estimation.
     * For AWGN channel, CRLB for time-of-arrival:
     *   var(tau) >= 1 / (2 * SNR_linear * BW^2)
     * std_dev = sqrt(var) in seconds, converted to nanoseconds.
     * Returns CRLB standard deviation in nanoseconds. */
    if (bandwidth_hz <= 0.0) return INFINITY;
    double snr_linear = pow(10.0, snr_db / 10.0);
    double var = 1.0 / (2.0 * snr_linear * bandwidth_hz * bandwidth_hz);
    return sqrt(var) * 1e9;
}

double ptp_cascade_error_ns(double per_hop_error_ns, int n_hops) {
    /* Accumulated timestamp error across N transparent clocks.
     * With independent errors: total_std = per_hop_std * sqrt(N).
     * Returns total error standard deviation in nanoseconds. */
    if (n_hops <= 0) return 0.0;
    return per_hop_error_ns * sqrt((double)n_hops);
}

double ptp_asymmetry_error_ns(double len_fwd_m, double len_rev_m, int is_fiber) {
    /* Path asymmetry error from cable length difference.
     * propagation_speed = c (fiber) or 2c/3 (copper).
     * asymmetry = |len_fwd - len_rev| / speed.
     * This directly biases the computed offset.
     * Returns asymmetry error in nanoseconds. */
    double speed = is_fiber ? 299792458.0 : 199861639.0; /* m/s */
    return fabs(len_fwd_m - len_rev_m) / speed * 1e9;
}

/* ---- PI Clock Servo (L5) ---- */
void ptp_pi_servo_init(ptp_pi_servo_t *servo, double kp, double ki,
                       double max_freq_correction_ppb) {
    if (!servo) return;
    servo->kp = kp;
    servo->ki = ki;
    servo->offset_integral = 0.0;
    servo->freq_correction = 0.0;
    servo->max_freq_correction = max_freq_correction_ppb;
    servo->converged = 0;
    servo->convergence_threshold_ns = 100.0;
    servo->convergence_count = 0;
    servo->convergence_required = 10;
}

double ptp_pi_servo_update(ptp_pi_servo_t *servo, double offset_ns, double dt_s) {
    /* PI controller update.
     * e = offset_ns
     * integral += e * dt
     * correction = Kp * e + Ki * integral
     * Clamp to +/- max_freq_correction.
     * Convergence: if |e| < threshold for N consecutive samples, declare locked. */
    if (!servo || dt_s <= 0.0) return 0.0;
    servo->offset_integral += offset_ns * dt_s;
    servo->freq_correction = servo->kp * offset_ns + servo->ki * servo->offset_integral;
    if (servo->freq_correction > servo->max_freq_correction)
        servo->freq_correction = servo->max_freq_correction;
    if (servo->freq_correction < -servo->max_freq_correction)
        servo->freq_correction = -servo->max_freq_correction;
    /* Convergence check */
    if (fabs(offset_ns) < servo->convergence_threshold_ns) {
        servo->convergence_count++;
        if (servo->convergence_count >= servo->convergence_required)
            servo->converged = 1;
    } else {
        servo->convergence_count = 0;
        servo->converged = 0;
    }
    return servo->freq_correction;
}

int ptp_pi_servo_is_locked(const ptp_pi_servo_t *servo) {
    return (servo && servo->converged) ? 1 : 0;
}

void ptp_pi_servo_reset(ptp_pi_servo_t *servo) {
    if (!servo) return;
    servo->offset_integral = 0.0;
    servo->freq_correction = 0.0;
    servo->converged = 0;
    servo->convergence_count = 0;
}

/* ---- BMCA (L5) ---- */
int ptp_bmca_compare(const ptp_bmca_dataset_t *a, const ptp_bmca_dataset_t *b) {
    /* BMCA dataset comparison per IEEE 1588-2008 Clause 9.3.4.
     * Ordered comparison: priority1, clock_class, accuracy, variance,
     * priority2, grandmaster_identity. Lower = better.
     * Returns 1 if A is better than B, 0 if B is better or equal. */
    if (!a || !b) return 0;
    if (a->priority1 < b->priority1) return 1;
    if (a->priority1 > b->priority1) return 0;
    if (a->clock_class < b->clock_class) return 1;
    if (a->clock_class > b->clock_class) return 0;
    if (a->clock_accuracy < b->clock_accuracy) return 1;
    if (a->clock_accuracy > b->clock_accuracy) return 0;
    if (a->offset_scaled_log_variance < b->offset_scaled_log_variance) return 1;
    if (a->offset_scaled_log_variance > b->offset_scaled_log_variance) return 0;
    if (a->priority2 < b->priority2) return 1;
    if (a->priority2 > b->priority2) return 0;
    /* Tie-breaker: grandmaster identity */
    for (int i = 0; i < 8; i++) {
        if (a->grandmaster_identity.id[i] < b->grandmaster_identity.id[i]) return 1;
        if (a->grandmaster_identity.id[i] > b->grandmaster_identity.id[i]) return 0;
    }
    return 0; /* Equal datasets */
}

int ptp_bmca_select_master(const ptp_bmca_dataset_t *datasets, int num_clocks) {
    /* Run BMCA to select best master from all clocks.
     * Returns index of best master, or -1 on error. */
    if (!datasets || num_clocks < 1) return -1;
    int best = 0;
    for (int i = 1; i < num_clocks; i++)
        if (ptp_bmca_compare(&datasets[i], &datasets[best]))
            best = i;
    return best;
}

/* ---- Transparent Clock (L6) ---- */
double ptp_residence_time_ns(double t_ingress_ns, double t_egress_ns) {
    return t_egress_ns - t_ingress_ns;
}

double ptp_total_correction_ns(const double *residence_times, int n_hops) {
    double total = 0.0;
    for (int i = 0; i < n_hops; i++) total += residence_times[i];
    return total;
}

/* ---- Identity Initialization ---- */
void ptp_init_clock_id_from_mac(ptp_clock_id_t *id, const ie_mac_addr_t *mac) {
    /* EUI-48 to EUI-64 conversion: insert 0xFFFE between OUI and NIC-specific.
     * id = mac[0..2] | 0xFF | 0xFE | mac[3..5]
     * Reference: RFC 4291 (IPv6 Addressing Architecture), Appendix A. */
    if (!id || !mac) return;
    id->id[0] = mac->octet[0];
    id->id[1] = mac->octet[1];
    id->id[2] = mac->octet[2];
    id->id[3] = 0xFF;
    id->id[4] = 0xFE;
    id->id[5] = mac->octet[3];
    id->id[6] = mac->octet[4];
    id->id[7] = mac->octet[5];
    /* Flip universal/local bit (bit 1 of octet 0) per EUI-64 */
    id->id[0] ^= 0x02;
}

void ptp_init_default_dataset(ptp_bmca_dataset_t *ds, const ptp_clock_id_t *id,
                              int steps_to_gm) {
    if (!ds || !id) return;
    memset(ds, 0, sizeof(ptp_bmca_dataset_t));
    ds->identity = *id;
    ds->grandmaster_identity = *id;
    ds->priority1 = 128;
    ds->clock_class = 248;
    ds->clock_accuracy = PTP_ACCURACY_UNKNOWN;
    ds->offset_scaled_log_variance = 0xFFFF;
    ds->priority2 = 128;
    ds->steps_removed = (uint8_t)((steps_to_gm >= 0 && steps_to_gm <= 255) ? steps_to_gm : 0);
}


int ptp_bmca_state_decision(const ptp_bmca_dataset_t *local,
                            const ptp_bmca_dataset_t *foreign_masters,
                            int num_foreign) {
    if (!local) return 0;
    if (!foreign_masters || num_foreign < 1) return 1;
    for (int i = 0; i < num_foreign; i++)
        if (ptp_bmca_compare(&foreign_masters[i], local))
            return 0;
    return 1;
}

ptp_timestamp_t ptp_ts_add(const ptp_timestamp_t *a, double ns_offset) {
    ptp_timestamp_t result = {0, 0};
    if (!a) return result;
    double total = ptp_ts_to_ns(a) + ns_offset;
    if (total < 0) total = 0;
    ptp_ns_to_ts(total, &result);
    return result;
}

int ptp_ts_compare(const ptp_timestamp_t *a, const ptp_timestamp_t *b) {
    if (!a || !b) return 0;
    double diff = ptp_ts_diff_ns(a, b);
    if (diff < 0) return -1;
    if (diff > 0) return 1;
    return 0;
}

void ptp_init_default_ds(ptp_default_ds_t *ds) {
    if (!ds) return;
    memset(ds, 0, sizeof(ptp_default_ds_t));
    ds->domain_number = 0;
    ds->priority1 = 128;
    ds->priority2 = 128;
    ds->clock_class = 248;
    ds->clock_accuracy = PTP_ACCURACY_UNKNOWN;
    ds->offset_scaled_log_variance = 0xFFFF;
    ds->log_announce_interval = 1; /* 2 seconds */
    ds->log_sync_interval = 0; /* 1 second */
    ds->log_min_delay_req_interval = 0;
    ds->announce_receipt_timeout = 3;
    ds->delay_mechanism = 1; /* E2E */
}

void ptp_clock_stats_init(ptp_clock_stats_t *stats) {
    if (!stats) return;
    memset(stats, 0, sizeof(ptp_clock_stats_t));
    stats->max_offset_ns = -INFINITY;
    stats->min_offset_ns = INFINITY;
}

void ptp_clock_stats_update(ptp_clock_stats_t *stats, double offset_ns, double delay_ns) {
    if (!stats) return;
    stats->sync_count++;
    double n = (double)stats->sync_count;
    /* Welford's online algorithm for mean and variance */
    double delta = offset_ns - stats->mean_offset_ns;
    stats->mean_offset_ns += delta / n;
    stats->std_offset_ns += delta * (offset_ns - stats->mean_offset_ns);
    if (offset_ns > stats->max_offset_ns) stats->max_offset_ns = offset_ns;
    if (offset_ns < stats->min_offset_ns) stats->min_offset_ns = offset_ns;
    delta = delay_ns - stats->mean_path_delay_ns;
    stats->mean_path_delay_ns += delta / n;
}

double ptp_estimate_accuracy_ns(const ptp_clock_stats_t *stats) {
    if (!stats || stats->sync_count < 2) return INFINITY;
    double var = stats->std_offset_ns / (double)(stats->sync_count - 1);
    double std = sqrt(var > 0 ? var : 0.0);
    return stats->mean_offset_ns + 3.0 * std; /* 3-sigma bound */
}
