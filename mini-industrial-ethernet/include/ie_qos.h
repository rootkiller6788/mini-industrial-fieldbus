#ifndef IE_QOS_H
#define IE_QOS_H
#include <stdint.h>
#include <stddef.h>
#include "ie_frame.h"

#define IE_QOS_NUM_QUEUES 8
#define IE_QOS_MAX_FRAMES_PER_QUEUE 64
#define IE_QOS_MAX_FRAME_SIZE 2048

/** Priority queue with byte accounting and drop statistics. */
typedef struct {
    uint8_t  frames[64][2048];
    uint16_t frame_lens[64];
    int      head, tail, count, total_bytes;
    int      dropped, max_frames, max_bytes;
} ie_priority_queue_t;

/** Per-port QoS scheduler with 8 priority queues. */
typedef struct {
    ie_priority_queue_t queues[8];
    double              line_rate_bps;
    uint64_t            total_tx_bytes, total_tx_frames, total_dropped;
} ie_qos_port_t;

/** WFQ scheduler with per-queue weights and virtual finish times. */
typedef struct {
    double weights[8], virtual_times[8], total_weight;
} ie_wfq_scheduler_t;

/** Credit-Based Shaper configuration (IEEE 802.1Qav). */
typedef struct {
    double idle_slope_bps, send_slope_bps;
    double credit_bits, hi_credit_bits, lo_credit_bits;
    int    credit_enabled;
} ie_cbs_config_t;

/** Time-Aware Shaper (TAS) gate control entry (IEEE 802.1Qbv).
 *  Defines a time window when specific queues are open/closed.
 *  Used in TSN for hard real-time scheduling (e.g., PROFINET IRT). */
typedef struct {
    uint64_t time_base_ns;
    uint64_t cycle_time_ns;
    uint8_t  gate_states[8];
    uint16_t num_entries;
} ie_tas_gate_list_t;

/** Traffic shaping statistics for performance monitoring. */
typedef struct {
    uint64_t frames_transmitted[8];
    uint64_t bytes_transmitted[8];
    uint64_t frames_dropped[8];
    uint64_t bytes_dropped[8];
    double   avg_queue_delay_ns[8];
    double   max_queue_delay_ns[8];
} ie_qos_stats_t;

/* ---- Priority Queue Operations ---- */
void ie_qos_port_init(ie_qos_port_t *port, double line_rate_bps, int queue_bytes, int queue_frames);
int  ie_qos_enqueue(ie_qos_port_t *port, const ie_frame_t *frame, uint8_t pcp);
int  ie_qos_dequeue_sp(ie_qos_port_t *port, ie_frame_t *frame);
int  ie_qos_queue_depth(const ie_qos_port_t *port, uint8_t pcp);
int  ie_qos_total_queued_bytes(const ie_qos_port_t *port);
void ie_qos_flush(ie_qos_port_t *port);

/* ---- Weighted Fair Queuing ---- */
void ie_wfq_init(ie_wfq_scheduler_t *wfq, const double weights[8]);
int  ie_wfq_select_queue(ie_wfq_scheduler_t *wfq, const ie_qos_port_t *port);
void ie_wfq_update_virtual_time(ie_wfq_scheduler_t *wfq, int queue_idx, int frame_len_bytes, double line_rate_bps);

/** Compute the guaranteed bandwidth share for a queue under WFQ.
 *  share_bps = weight[q] / total_weight * line_rate.
 *  This is the minimum bandwidth the queue receives in the long term. */
double ie_wfq_guaranteed_bw(const ie_wfq_scheduler_t *wfq, int queue_idx, double line_rate_bps);

/* ---- Credit-Based Shaper (802.1Qav) ---- */
void   ie_cbs_init(ie_cbs_config_t *cbs, double reserved_bps, double line_rate_bps, double max_interference);
int    ie_cbs_frame_eligible(const ie_cbs_config_t *cbs, double wait_time_ns);
void   ie_cbs_credit_spend(ie_cbs_config_t *cbs, int frame_len_bytes);
void   ie_cbs_credit_idle(ie_cbs_config_t *cbs, double idle_time_ns);
double ie_cbs_max_latency_ns(const ie_cbs_config_t *cbs, int n_hops, double max_frame_bits_A, double max_frame_bits_B);
double ie_cbs_remaining_bw(const ie_cbs_config_t *cbs_list, int num_classes, double line_rate);

/** Check if CBS bandwidth reservation is feasible.
 *  Sum of all CBS reservations must be <= 75% of line rate (per 802.1Qav).
 *  Returns 1 if feasible, 0 if overloaded. */
int ie_cbs_is_feasible(const ie_cbs_config_t *cbs_list, int num_classes, double line_rate);

/* ---- Time-Aware Shaper (802.1Qbv) ---- */
void ie_tas_init(ie_tas_gate_list_t *tas, uint64_t cycle_time_ns);
int  ie_tas_add_gate_entry(ie_tas_gate_list_t *tas, uint64_t time_offset_ns, uint8_t gate_mask);
int  ie_tas_get_gate_state(const ie_tas_gate_list_t *tas, uint64_t current_time_ns);

/** Compute the maximum number of gate control entries for a given cycle.
 *  Each entry requires a guard band of at least max_interference_size / line_rate.
 *  Returns max number of gate entries. */
int ie_tas_max_entries(uint64_t cycle_time_ns, double line_rate_bps, size_t max_interference_bytes);

/* ---- Statistics ---- */
void ie_qos_stats_init(ie_qos_stats_t *stats);
void ie_qos_stats_record_tx(ie_qos_stats_t *stats, int queue_idx, int frame_len_bytes, double queue_delay_ns);
void ie_qos_stats_record_drop(ie_qos_stats_t *stats, int queue_idx, int frame_len_bytes);

/** Estimate the worst-case queue delay using the (sigma,rho) traffic model.
 *  For a queue served at rate R with buffer size B:
 *    max_delay <= B / R
 *  This is the deterministic bound for FIFO scheduling. */
double ie_qos_max_queue_delay_ns(int queue_bytes, double line_rate_bps);

#endif
