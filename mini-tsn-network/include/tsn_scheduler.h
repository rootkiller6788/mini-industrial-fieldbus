/**
 * tsn_scheduler.h — TSN Traffic Scheduling Algorithms
 *
 * IEEE 802.1Qbv Time-Aware Shaper (TAS) and
 * IEEE 802.1Qav Credit-Based Shaper (CBS).
 *
 * Knowledge Coverage:
 *   L1: GCL entry, credit account, scheduling parameters
 *   L2: TAS concept (time-triggered gates), CBS concept (credit-based)
 *   L3: Credit evolution equation: credit(t) = idleSlope·t − sendSlope·t
 *   L4: CBS bounded delay: D_cbs = (maxInterferenceSize / idleSlope) + ...
 *   L5: GCL cycle synthesis (simple offline scheduling heuristic)
 *   L6: TAS schedule for a known topology (gate scheduling problem)
 *
 * Reference: IEEE 802.1Q-2018 §8.6.9 (TAS), §8.6.8.2 (CBS)
 */

#ifndef TSN_SCHEDULER_H
#define TSN_SCHEDULER_H

#include "tsn_core.h"

/* ────────────────────────────────────────────────────────────
 * L1: Scheduling Data Structures
 * ──────────────────────────────────────────────────────────── */

/** CBS (Credit-Based Shaper) configuration per traffic class
 *  Implements IEEE 802.1Qav §8.6.8.2. */
typedef struct {
    uint32_t idle_slope_kbps;   /* Credit increase rate when no frame queued
                                   (or when credit < 0 and gate closed) */
    uint32_t send_slope_kbps;   /* Credit decrease rate during transmission */
    int32_t  hi_credit;         /* Credit upper bound (positive) */
    int32_t  lo_credit;         /* Credit lower bound (negative) */
    int32_t  current_credit;    /* Current credit balance */
    bool     credit_frozen;     /* Credit held if no frames and positive
                                   credit, per 802.1Q-2018 §8.6.8.2(d) */
} tsn_cbs_config_t;

/** TSN stream scheduling parameters */
typedef struct {
    tsn_stream_id_t stream;
    uint64_t        offset_ns;       /* Offset within GCL cycle for this stream */
    uint64_t        duration_ns;     /* Gate open duration per cycle */
    uint64_t        period_ns;       /* Stream period (equals cycle_time for scheduled) */
    uint16_t        window_id;       /* Which GCL entry window this stream uses */
    bool            is_scheduled;    /* True if assigned a GCL slot */
} tsn_stream_schedule_t;

/** Full per-port scheduling configuration */
typedef struct {
    tsn_gate_control_list_t gcl;                  /* Gate Control List */
    tsn_cbs_config_t        cbs[TSN_NUM_CLASSES]; /* CBS per traffic class */
    tsn_stream_schedule_t   stream_slots[TSN_MAX_STREAMS];
    uint16_t                num_streams;
    uint16_t                port_speed_mbps;
    uint32_t                guard_band_ns;        /* Preemption guard band */
} tsn_port_scheduler_t;

/* ────────────────────────────────────────────────────────────
 * L2: Gate Control List Operations
 * ──────────────────────────────────────────────────────────── */

/**
 * Initialize an empty Gate Control List.
 * @param gcl          GCL to initialize
 * @param cycle_time_ns Total cycle period
 * @param base_time_ns  Start time reference
 */
void tsn_gcl_init(tsn_gate_control_list_t *gcl,
                  uint64_t cycle_time_ns, uint64_t base_time_ns);

/**
 * Add a gate control entry to the GCL.
 * @return 0 on success, -1 if list full
 */
int tsn_gcl_add_entry(tsn_gate_control_list_t *gcl,
                      const tsn_gate_state_t gates[TSN_NUM_CLASSES],
                      uint64_t interval_ns);

/**
 * Get the gate state for a given queue at a given time within the cycle.
 * @param gcl         The GCL
 * @param queue        Queue index (0-7)
 * @param time_in_cycle Time offset within the cycle (ns)
 * @return             Gate state (OPEN or CLOSED)
 */
tsn_gate_state_t tsn_gcl_query(const tsn_gate_control_list_t *gcl,
                               uint8_t queue, uint64_t time_in_cycle);

/**
 * Validate that the GCL covers the full cycle time.
 * Sum of all entries must equal cycle_time_ns.
 * @return true if valid
 */
bool tsn_gcl_validate_coverage(const tsn_gate_control_list_t *gcl);

/* ────────────────────────────────────────────────────────────
 * L3: Credit-Based Shaper — Credit Evolution
 * ──────────────────────────────────────────────────────────── */

/**
 * Initialize a CBS shaper for a traffic class.
 * Follows IEEE 802.1Qav §8.6.8.2 defaults:
 *   lo_credit = -sendSlope * maxInterferenceSize / (idleSlope - sendSlope)
 *   hi_credit = idleSlope * maxInterferenceSize / (idleSlope - sendSlope)
 */
void tsn_cbs_init(tsn_cbs_config_t *cbs,
                  uint32_t idle_slope_kbps,
                  uint32_t send_slope_kbps,
                  uint32_t max_interference_bytes);

/**
 * Update CBS credit after an interval of time.
 *
 * Credit evolution per IEEE 802.1Q-2018 §8.6.8.2:
 *   If credit is positive and no frames queued:
 *       credit = 0 (reset)
 *   If a frame is transmitting for this class:
 *       credit -= sendSlope * dt
 *   If credit is negative (no frames queued):
 *       credit += idleSlope * dt  (until 0)
 *   If positive credit and frames queued:
 *       credit -= sendSlope * dt
 *
 * @param cbs      CBS configuration
 * @param dt_ns    Time elapsed (nanoseconds)
 * @param tx_active True if a frame of this class is transmitting
 * @param has_queued True if frames of this class are queued
 */
int32_t tsn_cbs_credit_update(tsn_cbs_config_t *cbs,
                              uint64_t dt_ns,
                              bool tx_active,
                              bool has_queued);

/**
 * Check if a CBS queue is eligible to transmit.
 * A queue is eligible if:
 *   1. Credit ≥ 0 (or frames queued while credit increasing past 0)
 *   2. No higher-priority CBS traffic pending
 *   3. No TAS gate closed on this queue
 */
bool tsn_cbs_eligible(const tsn_cbs_config_t *cbs,
                      bool has_queued);

/* ────────────────────────────────────────────────────────────
 * L4: CBS Bounded Delay Analysis
 * ──────────────────────────────────────────────────────────── */

/**
 * Compute the worst-case queuing delay for a CBS-shaped stream.
 *
 * Theorem (IEEE 802.1Q-2018 Annex L):
 * For a CBS with idleSlope (I) and sendSlope (S), with maximum
 * interfering frame size M (from lower priority), the max delay is:
 *
 *   D_max = (M * 8) / I + (hiCredit) / I
 *
 * where hiCredit = I * (M * 8) / (I - S) in the worst case.
 *
 * Total: D_max = (M * 8) / (I - S)
 *
 * @param cbs                  CBS configuration
 * @param max_interference_bits Maximum interfering frame size in bits
 * @param max_frame_bits       Maximum own frame size in bits
 * @return                     Maximum delay in nanoseconds
 */
uint64_t tsn_cbs_max_delay(const tsn_cbs_config_t *cbs,
                           uint64_t max_interference_bits,
                           uint64_t max_frame_bits);

/* ────────────────────────────────────────────────────────────
 * L5: TAS GCL Schedule Synthesis (Heuristic)
 * ──────────────────────────────────────────────────────────── */

/**
 * Synthesize a GCL for a set of scheduled streams on a single port.
 * Uses a first-fit decreasing heuristic:
 *   1. Sort streams by frame size (descending)
 *   2. Place each stream in the first available time window
 *   3. Ensure guard bands between conflicting streams
 *
 * This is a simplified version of the NP-hard "No-Wait
 * Job-Shop Scheduling" problem mapped to TAS GCL synthesis.
 *
 * Known result (Craciunas et al. 2016): The TAS schedule synthesis
 * problem for arbitrary topologies is NP-complete via reduction
 * from Job-Shop Scheduling. This function solves the single-port
 * case heuristically.
 *
 * @param scheduler   Port scheduler (GCL output)
 * @param streams     Array of streams to schedule
 * @param num_streams Number of streams
 * @return            0 on success, -1 if infeasible
 */
int tsn_tas_schedule_single_port(tsn_port_scheduler_t *scheduler,
                                 tsn_stream_schedule_t *streams,
                                 uint16_t num_streams);

/**
 * Simple offline schedule synthesis for a multi-port bridge.
 * For each port, call tsn_tas_schedule_single_port.
 *
 * @param scheduler       Array of per-port schedulers
 * @param num_ports       Number of ports
 * @param streams         All streams to schedule
 * @param num_streams     Number of streams
 * @return                Number of successfully scheduled streams
 */
uint16_t tsn_tas_schedule_bridge(tsn_port_scheduler_t *schedulers,
                                 uint8_t num_ports,
                                 tsn_stream_schedule_t *streams,
                                 uint16_t num_streams);

/* ────────────────────────────────────────────────────────────
 * L6: Frame Preemption Hold/Release
 * ──────────────────────────────────────────────────────────── */

/**
 * Compute the minimum guard band needed for frame preemption
 * (IEEE 802.1Qbu / 802.3br).
 *
 * The guard band must be at least the time to transmit the
 * maximum non-preemptable frame fragment (64 bytes at minimum
 * for Ethernet):
 *   guard_band = (64 * 8) / link_speed + 1  minimum fragment
 *
 * With 802.3br, the minimum fragment is 64 bytes (not including
 * preamble), so guard band = (64 * 8 + overhead) / link_rate.
 *
 * @param link_speed_mbps   Link speed in Mbps
 * @param max_fragment_bytes Max non-preemptable fragment size
 * @return                  Guard band duration in nanoseconds
 */
uint64_t tsn_preemption_guard_band(uint16_t link_speed_mbps,
                                   uint16_t max_fragment_bytes);

/**
 * Determine whether an express frame can preempt a preemptable frame.
 * Express frame must fit within the available time before the
 * next scheduled gate-close event for an express queue.
 */
bool tsn_preemption_possible(uint64_t time_to_gate_close_ns,
                             uint64_t express_frame_tx_time_ns);

/**
 * Calculate the transmission time for a frame of given size on a link.
 */
uint64_t tsn_transmission_time_ns(uint16_t frame_size_bytes,
                                  uint16_t link_speed_mbps);

/**
 * Initialize a port scheduler with defaults.
 */
void tsn_port_scheduler_init(tsn_port_scheduler_t *scheduler,
                             uint16_t port_speed_mbps,
                             uint64_t cycle_time_ns);

/**
 * Find the GCL entry index active at a given time in the cycle.
 * Returns -1 if cycle_time_ns is 0 or no entry found.
 */
int tsn_gcl_get_active_entry(const tsn_gate_control_list_t *gcl,
                             uint64_t time_in_cycle);

#endif /* TSN_SCHEDULER_H */
