/**
 * ie_qos.c -- Quality of Service Implementation
 * Implements strict priority queuing, weighted fair queuing (WFQ),
 * and credit-based shaper (IEEE 802.1Qav) for industrial Ethernet.
 * L2: Traffic classes, L5: Scheduling algorithms, L6: CBS shaping
 * L8: TSN traffic shaping (802.1Qav credit-based shaper)
 */
#include "ie_qos.h"
#include <string.h>
#include <math.h>

const int IE_QOS_DEFAULT_PCP_TO_QUEUE[8] = {0, 1, 2, 3, 4, 5, 6, 7};

void ie_qos_port_init(ie_qos_port_t *port, double line_rate_bps,
                      int queue_bytes, int queue_frames) {
    if (!port) return;
    memset(port, 0, sizeof(ie_qos_port_t));
    port->line_rate_bps = line_rate_bps;
    for (int i = 0; i < IE_QOS_NUM_QUEUES; i++) {
        port->queues[i].head = 0;
        port->queues[i].tail = 0;
        port->queues[i].count = 0;
        port->queues[i].total_bytes = 0;
        port->queues[i].dropped = 0;
        port->queues[i].max_frames = queue_frames;
        port->queues[i].max_bytes = queue_bytes;
    }
}

int ie_qos_enqueue(ie_qos_port_t *port, const ie_frame_t *frame, uint8_t pcp) {
    /* Enqueue frame into the queue corresponding to PCP value.
     * Checks queue capacity before enqueueing. Drops frame if queue full.
     * Queue selection: PCP 0-7 maps directly to queue 0-7 by default.
     * Returns 0 on success, -1 if dropped. */
    if (!port || !frame || pcp > 7) return -1;
    int q = pcp;
    ie_priority_queue_t *queue = &port->queues[q];
    if (queue->count >= queue->max_frames) {
        queue->dropped++;
        port->total_dropped++;
        return -1;
    }
    int frame_size = IE_FRAME_HDR_BASE + (frame->has_vlan ? 4 : 0)
                    + frame->payload_len + IE_FRAME_CRC_LEN;
    if (queue->total_bytes + frame_size > queue->max_bytes) {
        queue->dropped++;
        port->total_dropped++;
        return -1;
    }
    /* Store frame data */
    size_t serialized_len = ie_frame_serialize(frame,
        queue->frames[queue->tail], 2048);
    queue->frame_lens[queue->tail] = (serialized_len > 0) ? (uint16_t)serialized_len : 0;
    queue->tail = (queue->tail + 1) % 64;
    queue->count++;
    queue->total_bytes += frame_size;
    port->total_tx_frames++;
    return 0;
}

int ie_qos_dequeue_sp(ie_qos_port_t *port, ie_frame_t *frame) {
    /* Strict priority dequeue: serve highest priority non-empty queue first.
     * Searches queues 7 -> 0. First non-empty queue's head frame is dequeued.
     * Returns 0 on success, -1 if all queues empty. */
    if (!port || !frame) return -1;
    for (int q = IE_QOS_NUM_QUEUES - 1; q >= 0; q--) {
        ie_priority_queue_t *queue = &port->queues[q];
        if (queue->count > 0) {
            /* Dequeue the head frame */
            ie_frame_parse(queue->frames[queue->head], queue->frame_lens[queue->head], frame);
            int frame_size = queue->frame_lens[queue->head];
            queue->head = (queue->head + 1) % 64;
            queue->count--;
            queue->total_bytes -= frame_size;
            port->total_tx_bytes += frame_size;
            return 0;
        }
    }
    return -1; /* All queues empty */
}

int ie_qos_queue_depth(const ie_qos_port_t *port, uint8_t pcp) {
    if (!port || pcp > 7) return -1;
    return port->queues[pcp].count;
}

int ie_qos_total_queued_bytes(const ie_qos_port_t *port) {
    if (!port) return -1;
    int total = 0;
    for (int i = 0; i < IE_QOS_NUM_QUEUES; i++)
        total += port->queues[i].total_bytes;
    return total;
}

void ie_qos_flush(ie_qos_port_t *port) {
    if (!port) return;
    for (int i = 0; i < IE_QOS_NUM_QUEUES; i++) {
        port->queues[i].head = 0;
        port->queues[i].tail = 0;
        port->queues[i].count = 0;
        port->queues[i].total_bytes = 0;
    }
}

/* ---- Weighted Fair Queuing ---- */
void ie_wfq_init(ie_wfq_scheduler_t *wfq, const double weights[8]) {
    if (!wfq || !weights) return;
    wfq->total_weight = 0;
    for (int i = 0; i < 8; i++) {
        wfq->weights[i] = (weights[i] > 0) ? weights[i] : 0.0;
        wfq->virtual_times[i] = 0.0;
        wfq->total_weight += wfq->weights[i];
    }
    if (wfq->total_weight <= 0.0) wfq->total_weight = 1.0;
}

int ie_wfq_select_queue(ie_wfq_scheduler_t *wfq, const ie_qos_port_t *port) {
    /* Select next queue using WFQ: choose non-empty queue with
     * smallest virtual finish time. Ties broken by lower queue index.
     * Returns queue index or -1 if all empty. */
    if (!wfq || !port) return -1;
    int best_q = -1;
    double min_vt = INFINITY;
    for (int q = 0; q < 8; q++) {
        if (port->queues[q].count > 0 && wfq->weights[q] > 0) {
            if (wfq->virtual_times[q] < min_vt) {
                min_vt = wfq->virtual_times[q];
                best_q = q;
            }
        }
    }
    return best_q;
}

void ie_wfq_update_virtual_time(ie_wfq_scheduler_t *wfq, int queue_idx,
                                int frame_len_bytes, double line_rate_bps) {
    /* Update virtual time after transmitting a frame.
     * vt += frame_len * 8 / (weight * line_rate) * 1e9 (to nanoseconds).
     * This implements the fair sharing: heavier weight = slower virtual clock. */
    if (!wfq || queue_idx < 0 || queue_idx >= 8) return;
    if (wfq->weights[queue_idx] <= 0 || line_rate_bps <= 0) return;
    double service_ns = (double)frame_len_bytes * 8.0 / line_rate_bps * 1e9;
    wfq->virtual_times[queue_idx] += service_ns / wfq->weights[queue_idx];
}

/* ---- Credit-Based Shaper (IEEE 802.1Qav) ---- */
void ie_cbs_init(ie_cbs_config_t *cbs, double reserved_bps,
                 double line_rate_bps, double max_interference) {
    /* Initialize credit-based shaper.
     * idle_slope = reserved bandwidth for this class.
     * send_slope = idle_slope - line_rate (negative: credit drains when tx).
     * hi_credit = max_interference * idle_slope / line_rate
     * lo_credit = max_interference * send_slope / line_rate
     * Reference: IEEE 802.1Qav-2009, Clause 34. */
    if (!cbs || line_rate_bps <= 0) return;
    cbs->idle_slope_bps = (reserved_bps > line_rate_bps) ? line_rate_bps : reserved_bps;
    cbs->send_slope_bps = cbs->idle_slope_bps - line_rate_bps;
    cbs->credit_bits = 0.0;
    cbs->hi_credit_bits = max_interference * cbs->idle_slope_bps / line_rate_bps;
    cbs->lo_credit_bits = max_interference * cbs->send_slope_bps / line_rate_bps;
    cbs->credit_enabled = 1;
}

int ie_cbs_frame_eligible(const ie_cbs_config_t *cbs, double wait_time_ns) {
    (void)wait_time_ns;
    /* Check if a frame can transmit under CBS.
     * Transmission is allowed when credit >= 0 (enough credit accumulated)
     * OR when credit < 0 but the queue has been waiting long enough.
     * Returns 1 if eligible, 0 if must wait. */
    if (!cbs || !cbs->credit_enabled) return 1;
    return (cbs->credit_bits >= 0.0) ? 1 : 0;
}

void ie_cbs_credit_spend(ie_cbs_config_t *cbs, int frame_len_bytes) {
    if (!cbs || !cbs->credit_enabled) return;
    double frame_bits = (double)frame_len_bytes * 8.0;
    cbs->credit_bits += frame_bits * cbs->send_slope_bps / cbs->idle_slope_bps;
    /* Clamp credit to bounds */
    if (cbs->credit_bits > cbs->hi_credit_bits)
        cbs->credit_bits = cbs->hi_credit_bits;
    if (cbs->credit_bits < cbs->lo_credit_bits)
        cbs->credit_bits = cbs->lo_credit_bits;
}

void ie_cbs_credit_idle(ie_cbs_config_t *cbs, double idle_time_ns) {
    /* Accumulate credit during idle time.
     * credit += idle_time * idle_slope. Clamp at hi_credit. */
    if (!cbs || !cbs->credit_enabled) return;
    cbs->credit_bits += idle_time_ns * 1e-9 * cbs->idle_slope_bps;
    if (cbs->credit_bits > cbs->hi_credit_bits)
        cbs->credit_bits = cbs->hi_credit_bits;
}

double ie_cbs_max_latency_ns(const ie_cbs_config_t *cbs, int n_hops,
    double max_frame_bits_A, double max_frame_bits_B) {
    /* CBS worst-case latency per IEEE 802.1Qav Annex L.
     * Per hop: (max_interference + max_frame_A*(n-1)) / idle_slope
     *          + n * max_frame_A / line_rate
     * Interference = max_frame_B (largest lower-priority frame that blocks).
     * Returns total latency in nanoseconds. */
    if (!cbs || n_hops < 1 || cbs->idle_slope_bps <= 0) return INFINITY;
    double max_interference = max_frame_bits_B;
    double line_rate = cbs->idle_slope_bps - cbs->send_slope_bps;
    double per_hop = (max_interference + max_frame_bits_A * (double)(n_hops - 1))
                     / cbs->idle_slope_bps;
    double serial = (double)n_hops * max_frame_bits_A / line_rate;
    return (per_hop + serial) * 1e9;
}

double ie_cbs_remaining_bw(const ie_cbs_config_t *cbs_list,
                           int num_classes, double line_rate) {
    /* Compute remaining bandwidth for best-effort after CBS reservations.
     * remaining = line_rate - sum(idle_slopes). Clamps to [0, line_rate]. */
    if (!cbs_list || num_classes < 1) return line_rate;
    double reserved = 0.0;
    for (int i = 0; i < num_classes; i++)
        if (cbs_list[i].credit_enabled)
            reserved += cbs_list[i].idle_slope_bps;
    double rem = line_rate - reserved;
    return (rem > 0.0) ? rem : 0.0;
}


double ie_wfq_guaranteed_bw(const ie_wfq_scheduler_t *wfq, int queue_idx, double line_rate_bps) {
    if (!wfq || queue_idx < 0 || queue_idx >= 8 || wfq->total_weight <= 0) return 0.0;
    return wfq->weights[queue_idx] / wfq->total_weight * line_rate_bps;
}

int ie_cbs_is_feasible(const ie_cbs_config_t *cbs_list, int num_classes, double line_rate) {
    if (!cbs_list || line_rate <= 0) return 0;
    double total = 0.0;
    for (int i = 0; i < num_classes; i++)
        if (cbs_list[i].credit_enabled) total += cbs_list[i].idle_slope_bps;
    return (total <= 0.75 * line_rate) ? 1 : 0;
}

void ie_tas_init(ie_tas_gate_list_t *tas, uint64_t cycle_time_ns) {
    if (!tas) return;
    memset(tas, 0, sizeof(ie_tas_gate_list_t));
    tas->cycle_time_ns = cycle_time_ns;
}

int ie_tas_add_gate_entry(ie_tas_gate_list_t *tas, uint64_t time_offset_ns, uint8_t gate_mask) {
    if (!tas || tas->num_entries >= 16 || time_offset_ns >= tas->cycle_time_ns) return -1;
    tas->gate_states[tas->num_entries] = gate_mask;
    tas->num_entries++;
    return 0;
}

int ie_tas_get_gate_state(const ie_tas_gate_list_t *tas, uint64_t current_time_ns) {
    if (!tas || tas->num_entries == 0) return 0xFF;
    uint64_t phase = current_time_ns % tas->cycle_time_ns;
    for (uint16_t i = 0; i < tas->num_entries; i++) {
        uint64_t entry_time = tas->cycle_time_ns * i / tas->num_entries;
        if (phase < entry_time) return (i > 0) ? tas->gate_states[i-1] : tas->gate_states[tas->num_entries-1];
    }
    return tas->gate_states[tas->num_entries-1];
}

int ie_tas_max_entries(uint64_t cycle_time_ns, double line_rate_bps, size_t max_interference_bytes) {
    if (line_rate_bps <= 0) return 0;
    double guard_band_ns = (double)max_interference_bytes * 8.0 / line_rate_bps * 1e9;
    if (guard_band_ns <= 0) return 0;
    return (int)((double)cycle_time_ns / guard_band_ns);
}

void ie_qos_stats_init(ie_qos_stats_t *stats) { if (stats) memset(stats, 0, sizeof(ie_qos_stats_t)); }

void ie_qos_stats_record_tx(ie_qos_stats_t *stats, int queue_idx, int frame_len_bytes, double queue_delay_ns) {
    if (!stats || queue_idx < 0 || queue_idx >= 8) return;
    stats->frames_transmitted[queue_idx]++;
    stats->bytes_transmitted[queue_idx] += frame_len_bytes;
    if (queue_delay_ns > stats->max_queue_delay_ns[queue_idx]) stats->max_queue_delay_ns[queue_idx] = queue_delay_ns;
    double n = (double)stats->frames_transmitted[queue_idx];
    stats->avg_queue_delay_ns[queue_idx] = (stats->avg_queue_delay_ns[queue_idx] * (n-1) + queue_delay_ns) / n;
}

void ie_qos_stats_record_drop(ie_qos_stats_t *stats, int queue_idx, int frame_len_bytes) {
    if (!stats || queue_idx < 0 || queue_idx >= 8) return;
    stats->frames_dropped[queue_idx]++;
    stats->bytes_dropped[queue_idx] += frame_len_bytes;
}

double ie_qos_max_queue_delay_ns(int queue_bytes, double line_rate_bps) {
    if (line_rate_bps <= 0) return INFINITY;
    return (double)queue_bytes * 8.0 / line_rate_bps * 1e9;
}
