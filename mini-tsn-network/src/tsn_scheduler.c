/**
 * tsn_scheduler.c — TSN Traffic Scheduling Implementation
 *
 * IEEE 802.1Qbv Time-Aware Shaper (TAS) GCL synthesis,
 * IEEE 802.1Qav Credit-Based Shaper (CBS) simulation,
 * frame preemption guard band computation.
 *
 * Reference: IEEE 802.1Q-2018 §8.6.9 (TAS), §8.6.8.2 (CBS),
 *            Craciunas et al. "Scheduling Real-Time Communication
 *            in IEEE 802.1Qbv TSN" (RTNS 2016)
 */

#include "tsn_scheduler.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

/* ────────────────────────────────────────────────────────────
 * L2: Gate Control List Operations
 * ──────────────────────────────────────────────────────────── */

void tsn_gcl_init(tsn_gate_control_list_t *gcl,
                  uint64_t cycle_time_ns, uint64_t base_time_ns)
{
    if (!gcl) return;
    memset(gcl, 0, sizeof(tsn_gate_control_list_t));
    gcl->cycle_time_ns = cycle_time_ns;
    gcl->base_time_ns  = base_time_ns;
    gcl->num_entries   = 0;
}

int tsn_gcl_add_entry(tsn_gate_control_list_t *gcl,
                      const tsn_gate_state_t gates[TSN_NUM_CLASSES],
                      uint64_t interval_ns)
{
    if (!gcl || !gates) return -1;
    if (gcl->num_entries >= TSN_MAX_GCL_ENTRIES) return -1;
    if (interval_ns == 0) return -1;

    tsn_gate_control_entry_t *entry = &gcl->entries[gcl->num_entries];
    int i;
    for (i = 0; i < TSN_NUM_CLASSES; i++) {
        entry->gate_states[i] = gates[i];
    }
    entry->time_interval_ns = interval_ns;
    gcl->num_entries++;
    return 0;
}

tsn_gate_state_t tsn_gcl_query(const tsn_gate_control_list_t *gcl,
                                uint8_t queue, uint64_t time_in_cycle)
{
    if (!gcl || queue >= TSN_NUM_CLASSES) return TSN_GATE_CLOSED;
    if (gcl->num_entries == 0) return TSN_GATE_CLOSED;

    /* Normalize time to [0, cycle_time_ns) */
    uint64_t t = time_in_cycle % gcl->cycle_time_ns;

    uint64_t cumulative = 0;
    uint16_t i;
    for (i = 0; i < gcl->num_entries; i++) {
        cumulative += gcl->entries[i].time_interval_ns;
        if (t < cumulative) {
            return gcl->entries[i].gate_states[queue];
        }
    }

    /* Past the end → wrap to first entry */
    return gcl->entries[0].gate_states[queue];
}

bool tsn_gcl_validate_coverage(const tsn_gate_control_list_t *gcl)
{
    if (!gcl) return false;
    if (gcl->num_entries == 0) return false;

    uint64_t sum = 0;
    uint16_t i;
    for (i = 0; i < gcl->num_entries; i++) {
        sum += gcl->entries[i].time_interval_ns;
    }

    return (sum == gcl->cycle_time_ns);
}

int tsn_gcl_get_active_entry(const tsn_gate_control_list_t *gcl,
                              uint64_t time_in_cycle)
{
    if (!gcl || gcl->num_entries == 0) return -1;

    uint64_t t = time_in_cycle % gcl->cycle_time_ns;
    uint64_t cumulative = 0;
    uint16_t i;
    for (i = 0; i < gcl->num_entries; i++) {
        cumulative += gcl->entries[i].time_interval_ns;
        if (t < cumulative) return (int)i;
    }
    return 0; /* Wrap to first */
}

/* ────────────────────────────────────────────────────────────
 * L3: Credit-Based Shaper — Credit Evolution
 * ──────────────────────────────────────────────────────────── */

void tsn_cbs_init(tsn_cbs_config_t *cbs,
                  uint32_t idle_slope_kbps,
                  uint32_t send_slope_kbps,
                  uint32_t max_interference_bytes)
{
    if (!cbs) return;

    memset(cbs, 0, sizeof(tsn_cbs_config_t));
    cbs->idle_slope_kbps = idle_slope_kbps;
    cbs->send_slope_kbps = send_slope_kbps;
    cbs->current_credit = 0;
    cbs->credit_frozen = false;

    if (idle_slope_kbps > send_slope_kbps && send_slope_kbps > 0) {
        /* hiCredit = idleSlope * maxInterference / (rate_diff) in bits */
        double rate_diff = (double)(idle_slope_kbps - send_slope_kbps) * 1000.0;
        double max_interf_bits = (double)max_interference_bytes * 8.0;

        cbs->hi_credit = (int32_t)((double)idle_slope_kbps * 1000.0 *
                                    max_interf_bits / rate_diff);
        cbs->lo_credit = (int32_t)(-(double)send_slope_kbps * 1000.0 *
                                    max_interf_bits / rate_diff);
    } else {
        cbs->hi_credit = 0;
        cbs->lo_credit = 0;
    }
}

int32_t tsn_cbs_credit_update(tsn_cbs_config_t *cbs,
                               uint64_t dt_ns,
                               bool tx_active,
                               bool has_queued)
{
    if (!cbs) return 0;
    if (dt_ns == 0) return cbs->current_credit;

    /* Convert dt_ns to seconds for rate calculation */
    double dt_sec = (double)dt_ns * 1e-9;

    if (tx_active) {
        /* While transmitting: credit decreases at sendSlope */
        double delta = cbs->send_slope_kbps * 1000.0 * dt_sec;
        cbs->current_credit -= (int32_t)delta;
    } else if (!has_queued && cbs->current_credit > 0) {
        /* Positive credit, no frames: reset to 0
         * (IEEE 802.1Q-2018 §8.6.8.2 para (d)) */
        cbs->current_credit = 0;
    } else {
        /* Credit increases at idleSlope while waiting */
        double delta = cbs->idle_slope_kbps * 1000.0 * dt_sec;
        cbs->current_credit += (int32_t)delta;
        if (cbs->current_credit > 0 && !has_queued) {
            cbs->current_credit = 0; /* Clamp at 0 for positive with no frames */
        }
    }

    /* Clamp to bounds */
    if (cbs->current_credit > cbs->hi_credit && cbs->hi_credit > 0) {
        cbs->current_credit = cbs->hi_credit;
    }
    if (cbs->current_credit < cbs->lo_credit && cbs->lo_credit < 0) {
        cbs->current_credit = cbs->lo_credit;
    }

    return cbs->current_credit;
}

bool tsn_cbs_eligible(const tsn_cbs_config_t *cbs, bool has_queued)
{
    if (!cbs) return false;
    if (!has_queued) return false;

    /* CBS queue is eligible when credit ≥ 0 */
    return (cbs->current_credit >= 0);
}

/* ────────────────────────────────────────────────────────────
 * L4: CBS Bounded Delay Analysis
 * ──────────────────────────────────────────────────────────── */

uint64_t tsn_cbs_max_delay(const tsn_cbs_config_t *cbs,
                            uint64_t max_interference_bits,
                            uint64_t max_frame_bits)
{
    if (!cbs) return 0;

    /* Per IEEE 802.1Q-2018 Annex L:
     *   The worst-case delay for a CBS-shaped stream with idleSlope I
     *   and sendSlope S (where S > I is typical, since credit decreases
     *   during transmission at portTransmitRate - idleSlope):
     *
     *   D_max = maxInterferenceBits / idleSlope
     *
     * This is because the credit can go negative down to loCredit,
     * and a frame waits for credit to recover to 0 before it can
     * be transmitted. The maximum waiting time is:
     *   wait = (-loCredit) / idleSlope
     *
     * where loCredit = -sendSlope * maxInterferenceBits / (sendSlope - idleSlope)
     *
     * Thus: D_max = sendSlope / idleSlope * maxInterferenceBits / (sendSlope - idleSlope)
     *             = maxInterferenceBits / idleSlope
     */

    double idle_bps = (double)cbs->idle_slope_kbps * 1000.0;

    if (idle_bps <= 0.0) {
        return UINT64_MAX; /* No idle slope defined */
    }

    /* If sendSlope not configured (0), treat as strict priority */
    if (cbs->send_slope_kbps == 0) {
        /* Just interference over idle slope */
        double delay_sec = (double)max_interference_bits / idle_bps;
        return (uint64_t)(delay_sec * 1e9);
    }

    /* Standard case: sendSlope > idleSlope (credit decreases faster than it increases)
     * D_max = maxInterferenceBits / idleSlope */
    double delay_sec = (double)max_interference_bits / idle_bps;

    /* Additionally account for own frame transmission time */
    delay_sec += (double)max_frame_bits / idle_bps;

    return (uint64_t)(delay_sec * 1e9); /* Convert to ns */
}

/* ────────────────────────────────────────────────────────────
 * L5: TAS GCL Schedule Synthesis — First-Fit Decreasing
 * ──────────────────────────────────────────────────────────── */

/**
 * Compare two streams by frame size (descending) for sorting.
 * Used by qsort in schedule synthesis.
 */
static int compare_stream_size(const void *a, const void *b)
{
    const tsn_stream_schedule_t *sa = (const tsn_stream_schedule_t *)a;
    const tsn_stream_schedule_t *sb = (const tsn_stream_schedule_t *)b;
    if (sa->stream.max_frame_size < sb->stream.max_frame_size) return 1;
    if (sa->stream.max_frame_size > sb->stream.max_frame_size) return -1;
    return 0;
}

int tsn_tas_schedule_single_port(tsn_port_scheduler_t *scheduler,
                                  tsn_stream_schedule_t *streams,
                                  uint16_t num_streams)
{
    if (!scheduler || !streams || num_streams == 0) return -1;

    uint64_t cycle_ns = scheduler->gcl.cycle_time_ns;
    uint16_t speed_mbps = scheduler->port_speed_mbps;
    if (cycle_ns == 0 || speed_mbps == 0) return -1;

    /* Sort streams by frame size descending (first-fit decreasing) */
    qsort(streams, num_streams, sizeof(tsn_stream_schedule_t),
          compare_stream_size);

    /* Initialize GCL with guard band — simplest schedule:
     * all queues open for whole cycle minus guard band at end.
     * We'll refine by assigning time windows to each stream. */

    /* Track allocated time in the cycle */
    uint64_t time_cursor = 0;
    uint16_t i;

    /* For each stream, compute its window duration */
    for (i = 0; i < num_streams; i++) {
        tsn_stream_schedule_t *s = &streams[i];
        uint32_t frame_bytes = s->stream.max_frame_size;
        /* Plus overhead: 42 bytes */
        uint32_t total_bytes = frame_bytes + TSN_FRAME_OVERHEAD;
        uint64_t tx_time_ns = (uint64_t)total_bytes * 8000ULL / speed_mbps;

        /* Plus guard band: max non-preemptable fragment (64 bytes) */
        uint64_t guard_band = tsn_preemption_guard_band(speed_mbps, 64);
        uint64_t window_ns = tx_time_ns + guard_band;

        if (time_cursor + window_ns > cycle_ns) {
            /* Cannot fit in this cycle — check if stream can be placed
             * in next cycle iteration (periodic) */
            s->is_scheduled = false;
            continue;
        }

        s->offset_ns = time_cursor;
        s->duration_ns = tx_time_ns;
        s->is_scheduled = true;
        s->window_id = i;

        time_cursor += window_ns;
    }

    return 0;
}

uint16_t tsn_tas_schedule_bridge(tsn_port_scheduler_t *schedulers,
                                  uint8_t num_ports,
                                  tsn_stream_schedule_t *streams,
                                  uint16_t num_streams)
{
    if (!schedulers || !streams || num_ports == 0) return 0;

    uint16_t total_scheduled = 0;
    uint8_t p;
    uint16_t i;

    /* Schedule each port independently */
    for (p = 0; p < num_ports; p++) {
        /* Filter streams for this port (simplified: all streams on all ports) */
        tsn_stream_schedule_t *port_streams = streams;
        uint16_t port_count = num_streams;

        int result = tsn_tas_schedule_single_port(&schedulers[p],
                                                   port_streams, port_count);
        if (result == 0) {
            for (i = 0; i < port_count; i++) {
                if (port_streams[i].is_scheduled) total_scheduled++;
            }
        }
    }

    return total_scheduled;
}

/* ────────────────────────────────────────────────────────────
 * L6: Frame Preemption (IEEE 802.1Qbu / 802.3br)
 * ──────────────────────────────────────────────────────────── */

uint64_t tsn_preemption_guard_band(uint16_t link_speed_mbps,
                                    uint16_t max_fragment_bytes)
{
    if (link_speed_mbps == 0) return 0;

    /* 802.3br minimum non-preemptable fragment: 64 bytes
     * (not counting preamble/SFD). With overhead:
     *   64 + 12(IFG) + 8(preamble+SFD) = 84 bytes = 672 bits
     */
    uint32_t fragment_bits = (uint32_t)(max_fragment_bytes + 20) * 8;
    uint64_t guard_band_ns = (uint64_t)fragment_bits * 1000ULL / link_speed_mbps;

    return guard_band_ns;
}

bool tsn_preemption_possible(uint64_t time_to_gate_close_ns,
                              uint64_t express_frame_tx_time_ns)
{
    /* Express frame + hold request overhead (802.3br) must fit */
    uint64_t hold_overhead_ns = 128; /* Simplified: 128 ns for mPacket overhead */
    return (express_frame_tx_time_ns + hold_overhead_ns <= time_to_gate_close_ns);
}

uint64_t tsn_transmission_time_ns(uint16_t frame_size_bytes,
                                   uint16_t link_speed_mbps)
{
    if (link_speed_mbps == 0) return 0;

    /* Total on-wire size including overhead */
    uint32_t total_bytes = frame_size_bytes + TSN_FRAME_OVERHEAD;
    uint64_t bits = (uint64_t)total_bytes * 8;
    return bits * 1000ULL / link_speed_mbps; /* ns = bits * 1000 / Mbps */
}

void tsn_port_scheduler_init(tsn_port_scheduler_t *scheduler,
                              uint16_t port_speed_mbps,
                              uint64_t cycle_time_ns)
{
    if (!scheduler) return;

    memset(scheduler, 0, sizeof(tsn_port_scheduler_t));
    scheduler->port_speed_mbps = port_speed_mbps;
    scheduler->num_streams = 0;
    scheduler->guard_band_ns = tsn_preemption_guard_band(port_speed_mbps, 64);

    tsn_gcl_init(&scheduler->gcl, cycle_time_ns, 0);

    /* Initialize CBS for class A (priority 3) and class B (priority 2)
     * with default parameters per 802.1Q-2018 §34.3 */
    int i;
    for (i = 0; i < TSN_NUM_CLASSES; i++) {
        tsn_cbs_init(&scheduler->cbs[i], 0, 0, 0); /* CBS off by default */
    }
}
