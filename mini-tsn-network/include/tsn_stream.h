/**
 * tsn_stream.h — TSN Stream Reservation & Management
 *
 * Implements IEEE 802.1Qat Stream Reservation Protocol (SRP)
 * and IEEE 802.1Qcc Stream Reservation enhancements.
 *
 * Knowledge Coverage:
 *   L1: Stream descriptor, SR class, reservation status
 *   L2: SRP talker/listener registration, MSRP
 *   L3: Resource allocation as bin-packing (NP-hard in general)
 *   L4: Advertised/accumulated latency accumulation law
 *   L5: Stream admission control, worst-case analysis
 *   L6: End-to-end stream establishment problem
 *
 * Reference: IEEE 802.1Q-2018 §35 (SRP), IEEE 802.1Qcc
 */

#ifndef TSN_STREAM_H
#define TSN_STREAM_H

#include "tsn_core.h"
#include "tsn_scheduler.h"

/* ────────────────────────────────────────────────────────────
 * L1: Stream Reservation Data Structures
 * ──────────────────────────────────────────────────────────── */

/** SR class (Stream Reservation class) per 802.1Qat §35.2.2.8 */
typedef enum {
    TSN_SR_CLASS_A = 0,  /* Class A: lowest latency, 125us interval */
    TSN_SR_CLASS_B = 1,  /* Class B: 250us interval */
    TSN_SR_CLASS_NONE = 255,
} tsn_sr_class_t;

/** SRP reservation status */
typedef enum {
    TSN_SRP_IDLE       = 0,  /* No reservation */
    TSN_SRP_TALKING    = 1,  /* Talker advertise sent */
    TSN_SRP_LISTENING  = 2,  /* Listener ready sent */
    TSN_SRP_REGISTERED = 3,  /* Reservation established */
    TSN_SRP_FAILED     = 4,  /* Reservation failed */
} tsn_srp_status_t;

/** Full stream reservation descriptor */
typedef struct {
    tsn_talker_t              talker;
    tsn_listener_t            listener;
    tsn_stream_id_t           stream_id;
    tsn_sr_class_t            sr_class;
    tsn_srp_status_t          status;
    uint8_t                   priority;
    uint64_t                  bandwidth_bps;       /* Required bandwidth */
    uint32_t                  max_latency_ns;       /* Required max latency */
    uint32_t                  frames_per_interval;   /* Maximum frames/interval */
    uint32_t                  interval_ns;           /* Measurement interval */
    /* Accumulated along path (updated by each bridge) */
    uint32_t                  accumulated_latency_ns;
    uint8_t                   accumulated_hops;
    /* Failure information */
    uint8_t                   failure_bridge_id[8];
    uint8_t                   failure_code;         /* See TSN_SRP_FAIL_* */
} tsn_stream_reservation_t;

/** SRP failure codes */
#define TSN_SRP_FAIL_BANDWIDTH     1  /* Insufficient bandwidth */
#define TSN_SRP_FAIL_LATENCY       2  /* Latency requirement not met */
#define TSN_SRP_FAIL_PRIORITY      3  /* Incompatible priority */
#define TSN_SRP_FAIL_TOPOLOGY      4  /* No path to listener */
#define TSN_SRP_FAIL_RESOURCES     5  /* Bridge resource exhausted */
#define TSN_SRP_FAIL_POLICY        6  /* Administrative policy reject */

/** Bridge resource pool tracked for SRP */
typedef struct {
    uint64_t total_bandwidth_bps;          /* Per-port link capacity */
    uint64_t reserved_bandwidth_bps;       /* Already reserved */
    uint32_t max_streams;                  /* Max supported streams */
    uint32_t reserved_streams;             /* Currently reserved count */
    uint32_t max_msrp_reservations;        /* Max MSRP registrations */
    uint32_t reserved_msrp;                /* Current MSRP count */
    /* Per-priority bandwidth tracking */
    uint64_t reserved_per_priority[TSN_NUM_CLASSES];
    uint64_t max_per_priority[TSN_NUM_CLASSES]; /* Typically 75% of link */
} tsn_bridge_resources_t;

/** SRP domain configuration */
typedef struct {
    uint8_t  sr_class_a_priority;  /* Default: 3 */
    uint8_t  sr_class_b_priority;  /* Default: 2 */
    uint16_t sr_class_a_vid;       /* Default: 2 */
    uint16_t sr_class_b_vid;       /* Default: 3 */
    uint32_t sr_class_a_delta_bw;  /* Class A max per-port BW % */
    uint32_t sr_class_b_delta_bw;  /* Class B max per-port BW % */
} tsn_srp_domain_t;

/* ────────────────────────────────────────────────────────────
 * L2: SRP Talker/Listener Registration
 * ──────────────────────────────────────────────────────────── */

/**
 * Initialize an SRP domain with standard defaults.
 */
void tsn_srp_domain_init(tsn_srp_domain_t *domain);

/**
 * Create a talker advertisement (stream reservation request).
 */
void tsn_srp_talker_advertise(tsn_stream_reservation_t *reservation,
                              const tsn_talker_t *talker);

/**
 * Create a listener ready message (stream reservation accept).
 */
void tsn_srp_listener_ready(tsn_stream_reservation_t *reservation,
                            const tsn_listener_t *listener);

/**
 * Initialize a stream reservation with default values.
 */
void tsn_stream_reservation_init(tsn_stream_reservation_t *reservation,
                                 uint64_t stream_id);

/* ────────────────────────────────────────────────────────────
 * L3: Bridge Resource Management
 * ──────────────────────────────────────────────────────────── */

/**
 * Initialize bridge resource tracking.
 */
void tsn_bridge_resources_init(tsn_bridge_resources_t *resources,
                               uint64_t link_bandwidth_bps,
                               uint32_t max_streams);

/**
 * Check if a stream can be admitted on this bridge port.
 * Performs:
 *   1. Bandwidth check (is there enough remaining capacity?)
 *   2. Stream count check (max streams exceeded?)
 *   3. Priority bandwidth check (per-class limit?)
 *
 * @return 0 if admission is possible, negative error code otherwise
 */
int tsn_bridge_admission_check(const tsn_bridge_resources_t *resources,
                               const tsn_stream_reservation_t *stream,
                               const tsn_srp_domain_t *domain);

/**
 * Reserve resources for a stream.
 * Must be called after admission check passes.
 */
void tsn_bridge_reserve(tsn_bridge_resources_t *resources,
                        const tsn_stream_reservation_t *stream);

/**
 * Release resources for a stream (on teardown).
 */
void tsn_bridge_release(tsn_bridge_resources_t *resources,
                        const tsn_stream_reservation_t *stream);

/* ────────────────────────────────────────────────────────────
 * L4: Accumulated Latency Law
 * ──────────────────────────────────────────────────────────── */

/**
 * Update the accumulated latency along a stream's path.
 *
 * Latency accumulation per 802.1Qcc §46.2.3:
 *   accumulated_latency += bridge_delay + link_delay
 *
 * where bridge_delay = internal forwarding delay (constant per bridge),
 * link_delay = propagation delay on the link.
 *
 * This linear accumulation is valid because per-hop delay bounds
 * are independent under the pay-bursts-only-once property of
 * network calculus (Le Boudec & Thiran 2001, Theorem 1.4.4).
 *
 * @param reservation   Stream with current accumulated latency
 * @param bridge_delay_ns Internal bridge forwarding delay
 * @param link_delay_ns Link propagation delay
 * @param tx_time_ns    Transmission time on this hop
 */
void tsn_accumulate_latency(tsn_stream_reservation_t *reservation,
                            uint32_t bridge_delay_ns,
                            uint32_t link_delay_ns,
                            uint32_t tx_time_ns);

/**
 * Check if the accumulated latency exceeds the stream's requirement.
 * @return true if requirement is still satisfiable
 */
bool tsn_latency_requirement_met(const tsn_stream_reservation_t *reservation);

/* ────────────────────────────────────────────────────────────
 * L5: End-to-End Admission Control
 * ──────────────────────────────────────────────────────────── */

/**
 * Perform end-to-end admission control for a stream.
 * Checks all bridges along the path for resource availability.
 *
 * This is the worst-case analysis ensuring deterministic guarantees.
 *
 * @param path_resources Array of bridge resources along the path
 * @param num_hops       Number of hops (bridges)
 * @param stream         The stream to admit
 * @param domain         SRP domain configuration
 * @param output_latency Output: accumulated end-to-end latency
 * @return               0 if admitted, negative error code otherwise
 */
int tsn_end_to_end_admission(tsn_bridge_resources_t *path_resources,
                             uint8_t num_hops,
                             tsn_stream_reservation_t *stream,
                             const tsn_srp_domain_t *domain,
                             uint32_t *output_latency);

/**
 * Compute the per-hop worst-case latency for a stream.
 *
 * For strict priority (no TAS/CBS):
 *   D_k = (M_lower / C) + sum_{i>k} (M_i * N_i / C)
 *
 * where k is the stream priority, C is link capacity,
 * M_lower is the maximum interfering lower-priority frame,
 * M_i is the max frame size of higher-priority class i,
 * N_i is the burst size of class i.
 */
uint32_t tsn_per_hop_latency_strict_prio(const tsn_stream_reservation_t *stream,
                                         uint64_t link_bandwidth_bps,
                                         uint64_t mtu_bytes);

/**
 * Compute the end-to-end worst-case latency across a path.
 * Sums per-hop latencies (this is conservative but standard).
 */
uint32_t tsn_end_to_end_latency(const tsn_stream_reservation_t *stream,
                                const uint32_t *per_hop_latencies,
                                uint8_t num_hops);

/* ────────────────────────────────────────────────────────────
 * L6: Stream Establishment and Teardown
 * ──────────────────────────────────────────────────────────── */

/**
 * Full stream establishment procedure:
 *   1. Talker sends advertise
 *   2. Bridges check admission and reserve resources
 *   3. Listener sends ready
 *   4. Reservation becomes active
 *
 * Returns the final status.
 */
tsn_srp_status_t tsn_stream_establish(tsn_stream_reservation_t *reservation,
                                      tsn_bridge_resources_t *path_resources,
                                      uint8_t num_hops,
                                      const tsn_srp_domain_t *domain);

/**
 * Tear down an established stream.
 * Releases all reserved resources along the path.
 */
void tsn_stream_teardown(tsn_stream_reservation_t *reservation,
                         tsn_bridge_resources_t *path_resources,
                         uint8_t num_hops);

/**
 * Check if stream descriptor is compatible with SR class.
 * Class A: max_interval 125us, max_frames_per_interval ≤ 1
 * Class B: max_interval 250us, max_frames_per_interval ≤ 2
 */
bool tsn_sr_class_validate(tsn_sr_class_t sr_class,
                           const tsn_stream_id_t *stream);

#endif /* TSN_STREAM_H */
