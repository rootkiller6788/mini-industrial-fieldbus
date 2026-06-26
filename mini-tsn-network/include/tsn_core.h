/**
 * tsn_core.h — TSN Core Definitions & Frame Structures
 *
 * IEEE 802.1 Time-Sensitive Networking (TSN) is a set of standards
 * extending Ethernet for deterministic, low-latency communication.
 *
 * Knowledge Coverage: L1 Definitions, L2 Core Concepts, L3 Math, L4 Theorems
 * Reference: IEEE 802.1Q-2018, IEEE 802.1AS-2020, Le Boudec & Thiran (2001)
 */

#ifndef TSN_CORE_H
#define TSN_CORE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* ────────────────────────────────────────────────────────────
 * L1: Core Data Structures — IEEE 802.1Q Standard Types
 * ──────────────────────────────────────────────────────────── */

/** IEEE 802.1Q VLAN tag (4 bytes) */
typedef struct {
    uint16_t tpid;
    uint16_t tci;
} tsn_vlan_tag_t;

/** IEEE 802.1AS gPTP timestamp (80-bit per 802.1AS-2020) */
typedef struct {
    int64_t  seconds;
    int32_t  nanoseconds;
    uint16_t fractional_ns;
} tsn_timestamp_t;

/** TSN stream identification per IEEE 802.1Qcc */
typedef struct {
    uint64_t stream_id;
    uint8_t  dest_mac[6];
    uint16_t vlan_id;
    uint8_t  priority;
    uint8_t  traffic_class;
    uint32_t max_frame_size;
    uint32_t min_frame_size;
    uint32_t max_interval_frames;
    uint64_t interval_ns;
} tsn_stream_id_t;

/** TSN Talker configuration per IEEE 802.1Qcc */
typedef struct {
    uint64_t  stream_id;
    uint8_t   src_mac[6];
    uint8_t   dest_mac[6];
    uint16_t  vlan_id;
    uint8_t   priority;
    uint32_t  max_frame_size;
    uint32_t  max_frames_per_interval;
    int32_t   interval_ns;
    int32_t   max_latency_ns;
    uint32_t  accumulated_latency;
    uint8_t   num_seamless_trees;
    bool      frer_enabled;
} tsn_talker_t;

/** TSN Listener configuration per IEEE 802.1Qcc */
typedef struct {
    uint64_t  stream_id;
    uint8_t   src_mac[6];
    uint8_t   dest_mac[6];
    uint16_t  vlan_id;
    bool      frer_enabled;
    int32_t   max_latency_ns;
    uint8_t   num_listeners;
    uint32_t  sequence_history_len;
} tsn_listener_t;

/** TSN Frame — Complete Ethernet frame with TSN extensions */
#define TSN_MAX_PAYLOAD      1500
#define TSN_MIN_PAYLOAD        46
#define TSN_FRAME_OVERHEAD     42
#define TSN_MAX_FRAME_SIZE   1542
#define TSN_MIN_FRAME_SIZE     88

typedef struct {
    uint8_t  dest_mac[6];
    uint8_t  src_mac[6];
    uint16_t ethertype;
    tsn_vlan_tag_t vlan;
    uint16_t payload_ethertype;
    uint8_t  payload[TSN_MAX_PAYLOAD];
    uint16_t payload_len;
    uint32_t sequence_number;
    tsn_timestamp_t ingress_ts;
    tsn_timestamp_t egress_ts;
    uint8_t  priority;
    bool     is_preemptable;
} tsn_frame_t;

/* ────────────────────────────────────────────────────────────
 * L2: Core Concepts — Traffic Classes, Gate Control
 * ──────────────────────────────────────────────────────────── */

/** TSN traffic classes (priority → queue mapping) */
typedef enum {
    TSN_CLASS_BEST_EFFORT   = 0,
    TSN_CLASS_EXCELLENT      = 1,
    TSN_CLASS_CRITICAL_AP    = 2,
    TSN_CLASS_VIDEO          = 3,
    TSN_CLASS_VOICE          = 4,
    TSN_CLASS_CONTROL        = 5,
    TSN_CLASS_INTERNET_CTRL  = 6,
    TSN_CLASS_NETWORK_CTRL   = 7,
    TSN_NUM_CLASSES          = 8
} tsn_traffic_class_t;

const char *tsn_traffic_class_name(tsn_traffic_class_t tc);
int64_t tsn_traffic_class_latency_target(tsn_traffic_class_t tc);

/** IEEE 802.1Qbv gate state */
typedef enum {
    TSN_GATE_CLOSED = 0,
    TSN_GATE_OPEN   = 1,
} tsn_gate_state_t;

/** Gate control entry for TAS (802.1Qbv) */
typedef struct {
    tsn_gate_state_t gate_states[8];
    uint64_t         time_interval_ns;
} tsn_gate_control_entry_t;

/** Gate Control List — the complete TAS transmission schedule */
#define TSN_MAX_GCL_ENTRIES 256

typedef struct {
    tsn_gate_control_entry_t entries[TSN_MAX_GCL_ENTRIES];
    uint16_t                 num_entries;
    uint64_t                 cycle_time_ns;
    uint64_t                 base_time_ns;
} tsn_gate_control_list_t;

/* ────────────────────────────────────────────────────────────
 * L3: Mathematical Structures — Network Calculus for TSN
 * ──────────────────────────────────────────────────────────── */

/** Arrival curve α(t) = min(C·t + M, b + r·t) for t > 0, α(0)=0 */
typedef struct {
    double   rate;
    double   burst;
    double   latency;
    uint64_t max_packet;
} tsn_arrival_curve_t;

/** Service curve β(t) = R·max(0, t − T) */
typedef struct {
    double   rate;
    double   latency;
    double   max_service;
    uint64_t min_packet_service;
} tsn_service_curve_t;

/** IEEE 802.1Q Bridge model */
#define TSN_MAX_PORTS         16
#define TSN_MAX_QUEUES         8
#define TSN_MAX_STREAMS      128
#define TSN_BRIDGE_ID_LEN      8

typedef struct {
    uint8_t  bridge_id[TSN_BRIDGE_ID_LEN];
    uint8_t  num_ports;
    uint16_t port_speed_mbps[TSN_MAX_PORTS];
    uint32_t bridge_delay_ns;
    bool     tas_enabled;
    bool     cbs_enabled;
    bool     preemption_enabled;
    bool     frer_enabled;
    uint32_t guard_band_ns;
} tsn_bridge_t;

/* ────────────────────────────────────────────────────────────
 * L4: Fundamental Laws — Deterministic Network Calculus Theorems
 * ──────────────────────────────────────────────────────────── */

/**
 * Rate-Latency Service Curve:
 *   β(t) = R · max(0, t − T)
 *
 * Theorem (Le Boudec & Thiran 2001): For rate-latency server with rate R
 * and latency T, worst-case delay for flow with affine arrival curve
 * α(t) = b + r·t (r ≤ R) is: D_max = T + b / R
 */
double tsn_rate_latency_service(double rate, double latency, double t);

/**
 * Affine Arrival Curve:
 *   α(t) = min(C·t + M, b + r·t) for t > 0; α(0) = 0
 */
double tsn_affine_arrival_curve(double rate, double burst,
                                double link_rate, double max_frame, double t);

/**
 * Compute the worst-case delay bound via network calculus.
 * D_max = T + b / R  (for r ≤ R)
 * B_max = b + r·T
 * Returns 0 on success, -1 if r > R (unstable).
 */
int tsn_compute_delay_bound(const tsn_arrival_curve_t *arrival,
                            const tsn_service_curve_t *service,
                            double *output_delay,
                            double *output_backlog);

/**
 * Min-Plus Convolution: (f ⊗ g)(t) = inf_{0 ≤ s ≤ t} {f(s) + g(t − s)}
 */
void tsn_min_plus_convolution(const double *f, const double *g,
                              double *result, size_t n, double dt);

/**
 * Min-Plus Deconvolution: (f ⊘ g)(t) = sup_{u ≥ 0} {f(t + u) − g(u)}
 */
void tsn_min_plus_deconvolution(const double *f, const double *g,
                                double *result, size_t n, double dt);

/**
 * Horizontal deviation: h(f,g) = sup_t inf{d: f(t) ≤ g(t+d)}
 * This gives the worst-case delay directly.
 */
double tsn_horizontal_deviation(const double *fa, const double *fb,
                                size_t n, double dt);

/* ────────────────────────────────────────────────────────────
 * Core TSN Frame Operations
 * ──────────────────────────────────────────────────────────── */

void tsn_frame_init(tsn_frame_t *frame,
                    const uint8_t dest_mac[6],
                    const uint8_t src_mac[6],
                    uint16_t vlan_id,
                    uint8_t priority);

uint16_t tsn_frame_total_size(const tsn_frame_t *frame);
uint64_t tsn_frame_tx_time_ns(const tsn_frame_t *frame, uint16_t speed_mbps);
int tsn_frame_validate(const tsn_frame_t *frame);
void tsn_frame_stamp_ingress(tsn_frame_t *frame, const tsn_timestamp_t *ts);
void tsn_frame_stamp_egress(tsn_frame_t *frame, const tsn_timestamp_t *ts);
int64_t tsn_frame_one_way_delay(const tsn_frame_t *frame);

bool tsn_strict_priority_admission(const tsn_stream_id_t *stream,
                                   const tsn_bridge_t *bridge,
                                   int64_t max_delay);

/* ────────────────────────────────────────────────────────────
 * gPTP Timestamp Operations (IEEE 802.1AS)
 * ──────────────────────────────────────────────────────────── */

void tsn_parse_gptp_timestamp(const uint8_t raw[14], tsn_timestamp_t *ts);
void tsn_serialize_gptp_timestamp(const tsn_timestamp_t *ts, uint8_t raw[14]);
int tsn_timestamp_compare(const tsn_timestamp_t *a, const tsn_timestamp_t *b);
void tsn_timestamp_add_ns(tsn_timestamp_t *ts, int64_t offset_ns);
int64_t tsn_timestamp_diff_ns(const tsn_timestamp_t *a,
                              const tsn_timestamp_t *b);
void tsn_timestamp_normalize(tsn_timestamp_t *ts);
double tsn_timestamp_to_double(const tsn_timestamp_t *ts);
void tsn_timestamp_from_double(tsn_timestamp_t *ts, double sec);

#endif /* TSN_CORE_H */
