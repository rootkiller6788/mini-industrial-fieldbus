/**
 * tsn_core.c — TSN Core Implementation
 *
 * Frame operations, network calculus primitives,
 * timestamp arithmetic, admission control.
 *
 * Reference: IEEE 802.1Q-2018, IEEE 802.1AS-2020,
 *            Le Boudec & Thiran "Network Calculus" (2001)
 */

#include "tsn_core.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

/* ────────────────────────────────────────────────────────────
 * Traffic Class Utilities
 * ──────────────────────────────────────────────────────────── */

const char *tsn_traffic_class_name(tsn_traffic_class_t tc)
{
    switch (tc) {
    case TSN_CLASS_BEST_EFFORT:   return "Best Effort";
    case TSN_CLASS_EXCELLENT:     return "Excellent Effort";
    case TSN_CLASS_CRITICAL_AP:   return "Critical Applications";
    case TSN_CLASS_VIDEO:         return "Video";
    case TSN_CLASS_VOICE:         return "Voice";
    case TSN_CLASS_CONTROL:       return "Control (Closed-Loop)";
    case TSN_CLASS_INTERNET_CTRL: return "Internetwork Control";
    case TSN_CLASS_NETWORK_CTRL:  return "Network Control (Reserved)";
    default:                      return "Unknown";
    }
}

int64_t tsn_traffic_class_latency_target(tsn_traffic_class_t tc)
{
    switch (tc) {
    case TSN_CLASS_BEST_EFFORT:   return 1000000000LL;  /* Best effort: 1s */
    case TSN_CLASS_EXCELLENT:     return 100000000LL;    /* 100 ms */
    case TSN_CLASS_CRITICAL_AP:   return 100000000LL;    /* 100 ms */
    case TSN_CLASS_VIDEO:         return 100000000LL;    /* 100 ms */
    case TSN_CLASS_VOICE:         return 10000000LL;     /* 10 ms */
    case TSN_CLASS_CONTROL:       return 1000000LL;       /* 1 ms */
    case TSN_CLASS_INTERNET_CTRL: return 50000000LL;      /* 50 ms */
    case TSN_CLASS_NETWORK_CTRL:  return 1000000LL;       /* 1 ms (highest) */
    default:                      return 1000000000LL;
    }
}

/* ────────────────────────────────────────────────────────────
 * L3/L4: Network Calculus Primitives
 * ──────────────────────────────────────────────────────────── */

double tsn_rate_latency_service(double rate, double latency, double t)
{
    if (t <= latency) {
        return 0.0;
    }
    if (rate <= 0.0) {
        return 0.0;
    }
    return rate * (t - latency);
}

double tsn_affine_arrival_curve(double rate, double burst,
                                 double link_rate, double max_frame, double t)
{
    if (t <= 0.0) {
        return 0.0;
    }
    /* α(t) = min(C·t + M, b + r·t) */
    double term1 = link_rate * t + max_frame;
    double term2 = burst + rate * t;
    return (term1 < term2) ? term1 : term2;
}

int tsn_compute_delay_bound(const tsn_arrival_curve_t *arrival,
                             const tsn_service_curve_t *service,
                             double *output_delay,
                             double *output_backlog)
{
    if (!arrival || !service) {
        return -1;
    }

    double r = arrival->rate;
    double b = arrival->burst;
    double R = service->rate;
    double T = service->latency;

    /* Stability condition: r ≤ R */
    if (r > R && R > 0.0) {
        /* Unstable: arrival rate exceeds service rate */
        return -1;
    }

    if (R <= 0.0) {
        return -1; /* Degenerate service */
    }

    /* D_max = T + b / R  (Theorem 1.4.2, Le Boudec & Thiran 2001) */
    if (output_delay) {
        *output_delay = T + b / R;
    }

    /* B_max = b + r·T  (maximum backlog) */
    if (output_backlog) {
        *output_backlog = b + r * T;
    }

    return 0;
}

void tsn_min_plus_convolution(const double *f, const double *g,
                               double *result, size_t n, double dt)
{
    /* (f ⊗ g)(t_k) = min_{0 ≤ j ≤ k} { f(t_j) + g(t_k − t_j) }
     * dt is the time step between samples; for discrete convolution
     * we use indices directly, so dt is kept for API consistency
     * with continuous-time formulations.
     * Use it to compute actual time for any rate-dependent calculations. */
    (void)dt;
    size_t k, j;
    for (k = 0; k < n; k++) {
        double min_val = INFINITY;
        for (j = 0; j <= k; j++) {
            double val = f[j] + g[k - j];
            if (val < min_val) {
                min_val = val;
            }
        }
        result[k] = min_val;
    }
}

void tsn_min_plus_deconvolution(const double *f, const double *g,
                                 double *result, size_t n, double dt)
{
    /* (f ⊘ g)(t_k) = sup_{u ≥ 0} { f(t_k + u) − g(u) }
     * For sampled functions, we compute:
     *   sup_{j ≥ 0, k+j < n} { f[k+j] − g[j] }
     * dt preserved for API consistency with continuous-time formulation. */
    (void)dt;
    size_t k, j;
    for (k = 0; k < n; k++) {
        double max_val = -INFINITY;
        for (j = 0; (k + j) < n; j++) {
            double val = f[k + j] - g[j];
            if (val > max_val) {
                max_val = val;
            }
        }
        result[k] = max_val;
    }
}

double tsn_horizontal_deviation(const double *fa, const double *fb,
                                 size_t n, double dt)
{
    /* h(fa, fb) = sup_t inf{d: fa(t) ≤ fb(t+d)}
     * For sampled functions at times t_k:
     *   h = max_k { min_m { m*dt : fa[k] ≤ fb[k+m] } }
     */
    double max_dev = 0.0;
    size_t k, m;
    for (k = 0; k < n; k++) {
        for (m = 0; (k + m) < n; m++) {
            if (fb[k + m] >= fa[k]) {
                double dev = m * dt;
                if (dev > max_dev) {
                    max_dev = dev;
                }
                break;
            }
        }
    }
    return max_dev;
}

/* ────────────────────────────────────────────────────────────
 * TSN Frame Operations
 * ──────────────────────────────────────────────────────────── */

void tsn_frame_init(tsn_frame_t *frame,
                    const uint8_t dest_mac[6],
                    const uint8_t src_mac[6],
                    uint16_t vlan_id,
                    uint8_t priority)
{
    if (!frame) return;

    memset(frame, 0, sizeof(tsn_frame_t));
    memcpy(frame->dest_mac, dest_mac, 6);
    memcpy(frame->src_mac, src_mac, 6);
    frame->ethertype = 0x8100; /* 802.1Q VLAN-tagged */
    frame->vlan.tpid = 0x8100;
    frame->vlan.tci = (uint16_t)(((priority & 0x07) << 13) | (vlan_id & 0x0FFF));
    frame->payload_ethertype = 0x0800; /* Default: IPv4 */
    frame->payload_len = 0;
    frame->sequence_number = 0;
    frame->priority = priority;
    frame->is_preemptable = (priority < 5); /* Only high-prio is express */
    memset(&frame->ingress_ts, 0, sizeof(tsn_timestamp_t));
    memset(&frame->egress_ts, 0, sizeof(tsn_timestamp_t));
}

uint16_t tsn_frame_total_size(const tsn_frame_t *frame)
{
    if (!frame) return 0;
    /* 6(dst)+6(src)+2(ethertype)+4(VLAN)+2(inner_ethertype)+payload+4(FCS)
       +12(IFG)+7(preamble)+1(SFD) = 42 + payload */
    return TSN_FRAME_OVERHEAD + frame->payload_len;
}

uint64_t tsn_frame_tx_time_ns(const tsn_frame_t *frame, uint16_t speed_mbps)
{
    if (!frame || speed_mbps == 0) return 0;
    /* Total bits = total_size * 8. Time = bits / speed_Mbps * 1000 (ns) */
    uint32_t total_bits = (uint32_t)tsn_frame_total_size(frame) * 8;
    return (uint64_t)total_bits * 1000ULL / speed_mbps;
}

int tsn_frame_validate(const tsn_frame_t *frame)
{
    if (!frame) return -1;

    /* Destination MAC cannot be all zeros */
    int i;
    int zero_count = 0;
    for (i = 0; i < 6; i++) {
        if (frame->dest_mac[i] == 0) zero_count++;
        if (frame->src_mac[i] == 0) zero_count++;
    }
    if (zero_count == 12) return -2; /* Both MACs all-zero */

    /* VLAN ID must be 1-4094 (0 and 4095 are reserved) */
    uint16_t vid = frame->vlan.tci & 0x0FFF;
    if (vid == 0 || vid == 0xFFF) return -3;

    /* PCP must be 0-7 */
    uint8_t pcp = (frame->vlan.tci >> 13) & 0x07;
    if (pcp > 7) return -4;

    /* Payload length check */
    if (frame->payload_len > TSN_MAX_PAYLOAD) return -5;

    /* Priority must be 0-7 */
    if (frame->priority > 7) return -6;

    return 0;
}

void tsn_frame_stamp_ingress(tsn_frame_t *frame, const tsn_timestamp_t *ts)
{
    if (!frame || !ts) return;
    frame->ingress_ts = *ts;
}

void tsn_frame_stamp_egress(tsn_frame_t *frame, const tsn_timestamp_t *ts)
{
    if (!frame || !ts) return;
    frame->egress_ts = *ts;
}

int64_t tsn_frame_one_way_delay(const tsn_frame_t *frame)
{
    if (!frame) return -1;

    /* Check if egress > ingress */
    int cmp = tsn_timestamp_compare(&frame->egress_ts, &frame->ingress_ts);
    if (cmp < 0) return -1; /* egress before ingress — invalid */

    return tsn_timestamp_diff_ns(&frame->egress_ts, &frame->ingress_ts);
}

bool tsn_strict_priority_admission(const tsn_stream_id_t *stream,
                                    const tsn_bridge_t *bridge,
                                    int64_t max_delay)
{
    if (!stream || !bridge) return false;

    /* Under strict priority, class k traffic waits for:
     *   1. One max-size lower-priority frame in transmission
     *   2. All higher-priority traffic ahead of it
     *
     * D_k = (M_max_lower / C) + sum_{i>k} N_i * M_i / C
     *
     * Simplified: D_k ≈ M_max_lower / C + N_hp * M_max / C
     */

    uint16_t speed = bridge->port_speed_mbps[0];
    if (speed == 0) return false;

    /* Maximum lower-priority frame: assume 1522 bytes worst case */
    double max_lower_bits = 1522.0 * 8.0;
    double speed_bps = (double)speed * 1e6;
    double tx_time_ns_lower = max_lower_bits / speed_bps * 1e9;

    /* Higher priority burst: assume 4 frames of 1522 bytes per higher class */
    uint8_t k = stream->priority;
    double hp_interference_ns = 0.0;
    int p;
    for (p = k + 1; p < TSN_NUM_CLASSES; p++) {
        hp_interference_ns += 4.0 * 1522.0 * 8.0 / speed_bps * 1e9;
    }

    double total_delay_ns = tx_time_ns_lower + hp_interference_ns;

    return (total_delay_ns <= (double)max_delay);
}

/* ────────────────────────────────────────────────────────────
 * gPTP Timestamp Operations
 * ──────────────────────────────────────────────────────────── */

void tsn_parse_gptp_timestamp(const uint8_t raw[14], tsn_timestamp_t *ts)
{
    if (!raw || !ts) return;

    /* Wire format: [sec_hi:6B][sec_lo:2B][ns:4B][frac_ns:2B] */
    int64_t sec_hi = 0;
    int i;
    for (i = 0; i < 6; i++) {
        sec_hi = (sec_hi << 8) | raw[i];
    }
    int64_t sec_lo = ((int64_t)raw[6] << 8) | raw[7];
    ts->seconds = (sec_hi << 16) | sec_lo;

    ts->nanoseconds = ((int32_t)raw[8] << 24) | ((int32_t)raw[9] << 16) |
                      ((int32_t)raw[10] << 8) | raw[11];

    ts->fractional_ns = (uint16_t)(((uint16_t)raw[12] << 8) | raw[13]);
}

void tsn_serialize_gptp_timestamp(const tsn_timestamp_t *ts, uint8_t raw[14])
{
    if (!ts || !raw) return;
    memset(raw, 0, 14);

    int64_t sec = ts->seconds;
    int32_t ns  = ts->nanoseconds;
    uint16_t frac = ts->fractional_ns;

    /* seconds_hi (6 bytes) */
    raw[0] = (uint8_t)((sec >> 40) & 0xFF);
    raw[1] = (uint8_t)((sec >> 32) & 0xFF);
    raw[2] = (uint8_t)((sec >> 24) & 0xFF);
    raw[3] = (uint8_t)((sec >> 16) & 0xFF);
    raw[4] = (uint8_t)((sec >> 8) & 0xFF);
    raw[5] = (uint8_t)(sec & 0xFF);
    /* seconds_lo (2 bytes) — already accounted in the 8-byte shift above */
    raw[6] = 0;
    raw[7] = 0;

    /* nanoseconds (4 bytes) */
    raw[8]  = (uint8_t)((ns >> 24) & 0xFF);
    raw[9]  = (uint8_t)((ns >> 16) & 0xFF);
    raw[10] = (uint8_t)((ns >> 8) & 0xFF);
    raw[11] = (uint8_t)(ns & 0xFF);

    /* fractional_ns (2 bytes) */
    raw[12] = (uint8_t)((frac >> 8) & 0xFF);
    raw[13] = (uint8_t)(frac & 0xFF);
}

int tsn_timestamp_compare(const tsn_timestamp_t *a, const tsn_timestamp_t *b)
{
    if (!a || !b) return 0;

    if (a->seconds != b->seconds) {
        return (a->seconds < b->seconds) ? -1 : 1;
    }
    if (a->nanoseconds != b->nanoseconds) {
        return (a->nanoseconds < b->nanoseconds) ? -1 : 1;
    }
    if (a->fractional_ns != b->fractional_ns) {
        return (a->fractional_ns < b->fractional_ns) ? -1 : 1;
    }
    return 0;
}

void tsn_timestamp_add_ns(tsn_timestamp_t *ts, int64_t offset_ns)
{
    if (!ts) return;

    int64_t total_ns = ts->nanoseconds + offset_ns;
    while (total_ns >= 1000000000LL) {
        ts->seconds++;
        total_ns -= 1000000000LL;
    }
    while (total_ns < 0) {
        ts->seconds--;
        total_ns += 1000000000LL;
    }
    ts->nanoseconds = (int32_t)total_ns;
}

int64_t tsn_timestamp_diff_ns(const tsn_timestamp_t *a,
                               const tsn_timestamp_t *b)
{
    if (!a || !b) return 0;

    int64_t sec_diff = a->seconds - b->seconds;
    int64_t ns_diff  = (int64_t)a->nanoseconds - (int64_t)b->nanoseconds;
    return sec_diff * 1000000000LL + ns_diff;
}

void tsn_timestamp_normalize(tsn_timestamp_t *ts)
{
    if (!ts) return;

    /* Normalize nanoseconds */
    while (ts->nanoseconds >= 1000000000) {
        ts->seconds++;
        ts->nanoseconds -= 1000000000;
    }
    while (ts->nanoseconds < 0) {
        ts->seconds--;
        ts->nanoseconds += 1000000000;
    }

    /* Fractional nanoseconds: uint16_t max is 65535 (< 65536), so
     * no overflow normalization is needed with proper input.
     * The value is always in [0, 65535] by type constraint. */
    /* Already normalized by type bounds */

    /* Re-normalize after potential overflow from frac_ns */
    while (ts->nanoseconds >= 1000000000) {
        ts->seconds++;
        ts->nanoseconds -= 1000000000;
    }
}

double tsn_timestamp_to_double(const tsn_timestamp_t *ts)
{
    if (!ts) return 0.0;
    return (double)ts->seconds +
           (double)ts->nanoseconds * 1e-9 +
           (double)ts->fractional_ns * (1e-9 / 65536.0);
}

void tsn_timestamp_from_double(tsn_timestamp_t *ts, double sec)
{
    if (!ts) return;
    memset(ts, 0, sizeof(tsn_timestamp_t));

    if (sec < 0.0) {
        return; /* Negative time not supported */
    }

    ts->seconds = (int64_t)sec;
    double frac = sec - (double)ts->seconds;
    double ns_d = frac * 1e9;
    ts->nanoseconds = (int32_t)ns_d;
    double sub_ns = ns_d - (double)ts->nanoseconds;
    ts->fractional_ns = (uint16_t)(sub_ns * 65536.0);

    tsn_timestamp_normalize(ts);
}
