/**
 * tsn_stream.c — TSN Stream Reservation Protocol (SRP)
 *
 * Implements IEEE 802.1Qat SRP and IEEE 802.1Qcc enhancements.
 * Stream admission control, resource management,
 * latency accumulation, and end-to-end establishment.
 *
 * Reference: IEEE 802.1Q-2018 §35, IEEE 802.1Qcc
 */

#include "tsn_stream.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

/* ────────────────────────────────────────────────────────────
 * L1/L2: SRP Domain & Reservation Initialization
 * ──────────────────────────────────────────────────────────── */

void tsn_srp_domain_init(tsn_srp_domain_t *domain)
{
    if (!domain) return;

    memset(domain, 0, sizeof(tsn_srp_domain_t));
    domain->sr_class_a_priority = 3;   /* Default per 802.1Q-2018 */
    domain->sr_class_b_priority = 2;
    domain->sr_class_a_vid = 2;
    domain->sr_class_b_vid = 3;
    domain->sr_class_a_delta_bw = 75;  /* 75% of port bandwidth */
    domain->sr_class_b_delta_bw = 75;  /* 75% of port bandwidth */
}

void tsn_srp_talker_advertise(tsn_stream_reservation_t *reservation,
                               const tsn_talker_t *talker)
{
    if (!reservation || !talker) return;

    memcpy(&reservation->talker, talker, sizeof(tsn_talker_t));
    reservation->status = TSN_SRP_TALKING;
}

void tsn_srp_listener_ready(tsn_stream_reservation_t *reservation,
                             const tsn_listener_t *listener)
{
    if (!reservation || !listener) return;

    memcpy(&reservation->listener, listener, sizeof(tsn_listener_t));
    reservation->status = TSN_SRP_LISTENING;
}

void tsn_stream_reservation_init(tsn_stream_reservation_t *reservation,
                                  uint64_t stream_id)
{
    if (!reservation) return;

    memset(reservation, 0, sizeof(tsn_stream_reservation_t));
    reservation->stream_id.stream_id = stream_id;
    reservation->sr_class = TSN_SR_CLASS_NONE;
    reservation->status = TSN_SRP_IDLE;
    reservation->priority = 0;
    reservation->bandwidth_bps = 0;
    reservation->max_latency_ns = 0;
    reservation->accumulated_latency_ns = 0;
    reservation->accumulated_hops = 0;
    reservation->failure_code = 0;
}

/* ────────────────────────────────────────────────────────────
 * L3: Bridge Resource Management
 * ──────────────────────────────────────────────────────────── */

void tsn_bridge_resources_init(tsn_bridge_resources_t *resources,
                                uint64_t link_bandwidth_bps,
                                uint32_t max_streams)
{
    if (!resources) return;

    memset(resources, 0, sizeof(tsn_bridge_resources_t));
    resources->total_bandwidth_bps = link_bandwidth_bps;
    resources->max_streams = max_streams;
    resources->max_msrp_reservations = max_streams * 2; /* Talker+Listener per stream */

    /* Per-priority max = 75% of link by default */
    int i;
    for (i = 0; i < TSN_NUM_CLASSES; i++) {
        resources->max_per_priority[i] = (link_bandwidth_bps * 75ULL) / 100ULL;
    }
}

int tsn_bridge_admission_check(const tsn_bridge_resources_t *resources,
                                const tsn_stream_reservation_t *stream,
                                const tsn_srp_domain_t *domain)
{
    if (!resources || !stream || !domain) return -1;

    uint64_t needed_bw = stream->bandwidth_bps;

    /* 1. Total bandwidth check */
    if (resources->reserved_bandwidth_bps + needed_bw >
        resources->total_bandwidth_bps) {
        return -TSN_SRP_FAIL_BANDWIDTH;
    }

    /* 2. Stream count check */
    if (resources->reserved_streams >= resources->max_streams &&
        resources->max_streams > 0) {
        return -TSN_SRP_FAIL_RESOURCES;
    }

    /* 3. Per-priority bandwidth check */
    uint8_t prio = stream->priority;
    if (prio < TSN_NUM_CLASSES) {
        if (resources->reserved_per_priority[prio] + needed_bw >
            resources->max_per_priority[prio]) {
            return -TSN_SRP_FAIL_BANDWIDTH;
        }
    }

    /* 4. SR class specific checks */
    if (stream->sr_class != TSN_SR_CLASS_NONE) {
        uint32_t delta_bw;
        if (stream->sr_class == TSN_SR_CLASS_A) {
            delta_bw = domain->sr_class_a_delta_bw;
        } else {
            delta_bw = domain->sr_class_b_delta_bw;
        }

        uint64_t class_max = (resources->total_bandwidth_bps *
                              (uint64_t)delta_bw) / 100ULL;

        /* Check if this SR class already exceeds its budget */
        uint64_t class_reserved = 0;
        if (stream->sr_class == TSN_SR_CLASS_A) {
            class_reserved = resources->reserved_per_priority[
                domain->sr_class_a_priority];
        } else {
            class_reserved = resources->reserved_per_priority[
                domain->sr_class_b_priority];
        }

        if (class_reserved + needed_bw > class_max) {
            return -TSN_SRP_FAIL_BANDWIDTH;
        }
    }

    return 0; /* Admission OK */
}

void tsn_bridge_reserve(tsn_bridge_resources_t *resources,
                         const tsn_stream_reservation_t *stream)
{
    if (!resources || !stream) return;

    resources->reserved_bandwidth_bps += stream->bandwidth_bps;
    resources->reserved_streams++;

    uint8_t prio = stream->priority;
    if (prio < TSN_NUM_CLASSES) {
        resources->reserved_per_priority[prio] += stream->bandwidth_bps;
    }

    resources->reserved_msrp++;
}

void tsn_bridge_release(tsn_bridge_resources_t *resources,
                         const tsn_stream_reservation_t *stream)
{
    if (!resources || !stream) return;

    if (resources->reserved_bandwidth_bps >= stream->bandwidth_bps) {
        resources->reserved_bandwidth_bps -= stream->bandwidth_bps;
    } else {
        resources->reserved_bandwidth_bps = 0;
    }

    if (resources->reserved_streams > 0) {
        resources->reserved_streams--;
    }

    uint8_t prio = stream->priority;
    if (prio < TSN_NUM_CLASSES) {
        if (resources->reserved_per_priority[prio] >= stream->bandwidth_bps) {
            resources->reserved_per_priority[prio] -= stream->bandwidth_bps;
        } else {
            resources->reserved_per_priority[prio] = 0;
        }
    }

    if (resources->reserved_msrp > 0) {
        resources->reserved_msrp--;
    }
}

/* ────────────────────────────────────────────────────────────
 * L4: Accumulated Latency Law
 * ──────────────────────────────────────────────────────────── */

void tsn_accumulate_latency(tsn_stream_reservation_t *reservation,
                             uint32_t bridge_delay_ns,
                             uint32_t link_delay_ns,
                             uint32_t tx_time_ns)
{
    if (!reservation) return;

    uint32_t hop_total = bridge_delay_ns + link_delay_ns + tx_time_ns;

    reservation->accumulated_latency_ns += hop_total;
    reservation->accumulated_hops++;
}

bool tsn_latency_requirement_met(const tsn_stream_reservation_t *reservation)
{
    if (!reservation) return false;

    return (reservation->accumulated_latency_ns <=
            (uint32_t)reservation->talker.max_latency_ns);
}

/* ────────────────────────────────────────────────────────────
 * L5: End-to-End Admission Control
 * ──────────────────────────────────────────────────────────── */

int tsn_end_to_end_admission(tsn_bridge_resources_t *path_resources,
                              uint8_t num_hops,
                              tsn_stream_reservation_t *stream,
                              const tsn_srp_domain_t *domain,
                              uint32_t *output_latency)
{
    if (!path_resources || !stream || !domain) return -1;
    if (num_hops == 0) return -TSN_SRP_FAIL_TOPOLOGY;

    uint8_t i;
    stream->accumulated_latency_ns = 0;
    stream->accumulated_hops = 0;

    /* Check each bridge along the path */
    for (i = 0; i < num_hops; i++) {
        int result = tsn_bridge_admission_check(&path_resources[i],
                                                 stream, domain);
        if (result < 0) {
            stream->failure_code = (uint8_t)(-result);
            stream->status = TSN_SRP_FAILED;
            return result;
        }

        /* Reserve at each hop */
        tsn_bridge_reserve(&path_resources[i], stream);

        /* Per-hop latency estimate:
         * bridge_delay (1 us typical) + link propagation (500 ns/m typical)
         * + transmission time */
        uint32_t bridge_delay = 1000; /* 1 us */
        uint32_t link_delay = 500;    /* ~100m fiber/cable at 5ns/m */
        /* Transmission time for max frame */
        uint32_t frame_bytes = stream->talker.max_frame_size + TSN_FRAME_OVERHEAD;
        uint32_t tx_time = 0;
        /* Estimate from bridge BW (first port speed as reference) */
        /* Simplified: assume 1 Gbps link */
        tx_time = frame_bytes * 8 / 1000; /* ns at 1 Gbps: bytes*8 / 1000Mbps * 1000 */

        tsn_accumulate_latency(stream, bridge_delay, link_delay, tx_time);
    }

    /* Check if accumulated latency meets requirement */
    if (!tsn_latency_requirement_met(stream)) {
        /* Rollback reservations */
        stream->status = TSN_SRP_FAILED;
        stream->failure_code = TSN_SRP_FAIL_LATENCY;
        for (i = 0; i < num_hops; i++) {
            tsn_bridge_release(&path_resources[i], stream);
        }
        return -TSN_SRP_FAIL_LATENCY;
    }

    if (output_latency) {
        *output_latency = stream->accumulated_latency_ns;
    }

    stream->status = TSN_SRP_REGISTERED;
    return 0;
}

uint32_t tsn_per_hop_latency_strict_prio(const tsn_stream_reservation_t *stream,
                                          uint64_t link_bandwidth_bps,
                                          uint64_t mtu_bytes)
{
    if (!stream || link_bandwidth_bps == 0) return 0;
    if (stream->priority >= TSN_NUM_CLASSES) return 0;

    double bw_bps = (double)link_bandwidth_bps;

    /* Lower priority interference: one max-size frame */
    double lower_delay = (double)(mtu_bytes * 8) / bw_bps;

    /* Higher priority interference: assume 4 frames per higher class */
    double hp_delay = 0.0;
    int p;
    for (p = stream->priority + 1; p < TSN_NUM_CLASSES; p++) {
        hp_delay += 4.0 * (double)(mtu_bytes * 8) / bw_bps;
    }

    return (uint32_t)((lower_delay + hp_delay) * 1e9);
}

uint32_t tsn_end_to_end_latency(const tsn_stream_reservation_t *stream,
                                 const uint32_t *per_hop_latencies,
                                 uint8_t num_hops)
{
    if (!stream || !per_hop_latencies) return 0;

    uint32_t total = 0;
    uint8_t i;
    for (i = 0; i < num_hops; i++) {
        total += per_hop_latencies[i];
    }
    return total;
}

/* ────────────────────────────────────────────────────────────
 * L6: Stream Establishment and Teardown
 * ──────────────────────────────────────────────────────────── */

tsn_srp_status_t tsn_stream_establish(tsn_stream_reservation_t *reservation,
                                       tsn_bridge_resources_t *path_resources,
                                       uint8_t num_hops,
                                       const tsn_srp_domain_t *domain)
{
    if (!reservation || !path_resources || !domain || num_hops == 0) {
        if (reservation) reservation->status = TSN_SRP_FAILED;
        return TSN_SRP_FAILED;
    }

    /* 1. Talker advertise */
    tsn_srp_talker_advertise(reservation, &reservation->talker);

    /* 2. Path admission */
    uint32_t total_latency = 0;
    int result = tsn_end_to_end_admission(path_resources, num_hops,
                                           reservation, domain,
                                           &total_latency);
    if (result < 0) {
        reservation->status = TSN_SRP_FAILED;
        reservation->failure_code = (uint8_t)(-result);
        return TSN_SRP_FAILED;
    }

    /* 3. Listener ready */
    tsn_srp_listener_ready(reservation, &reservation->listener);

    /* 4. Reservation active */
    reservation->status = TSN_SRP_REGISTERED;
    reservation->accumulated_latency_ns = total_latency;

    return TSN_SRP_REGISTERED;
}

void tsn_stream_teardown(tsn_stream_reservation_t *reservation,
                          tsn_bridge_resources_t *path_resources,
                          uint8_t num_hops)
{
    if (!reservation || !path_resources) return;

    uint8_t i;
    for (i = 0; i < num_hops; i++) {
        tsn_bridge_release(&path_resources[i], reservation);
    }

    reservation->status = TSN_SRP_IDLE;
    reservation->accumulated_latency_ns = 0;
    reservation->accumulated_hops = 0;
}

bool tsn_sr_class_validate(tsn_sr_class_t sr_class,
                            const tsn_stream_id_t *stream)
{
    if (!stream) return false;

    switch (sr_class) {
    case TSN_SR_CLASS_A:
        /* Class A: max_interval ≤ 125us, max_frames_per_interval ≤ 1 */
        return (stream->interval_ns <= 125000ULL &&
                stream->max_interval_frames <= 1);
    case TSN_SR_CLASS_B:
        /* Class B: max_interval ≤ 250us, max_frames_per_interval ≤ 2 */
        return (stream->interval_ns <= 250000ULL &&
                stream->max_interval_frames <= 2);
    default:
        return true;
    }
}
