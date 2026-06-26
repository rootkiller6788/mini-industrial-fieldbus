/**
 * tsn_clock.h — IEEE 802.1AS gPTP Clock Synchronization
 *
 * Implements the Generalized Precision Time Protocol (gPTP)
 * for distributed clock synchronization across a TSN network.
 *
 * Knowledge Coverage:
 *   L1: tsn_gptp_clock_t, gPTP message types, clock quality levels
 *   L2: BMCA (Best Master Clock Algorithm), clock master/slave roles
 *   L3: Clock servo PI/PID control loop, synchronization state machine
 *   L4: Two-way delay measurement theorem:
 *       meanPathDelay = ((t4-t1) - (t3-t2)) / 2
 *   L5: BMCA data set comparison, clock rate adjustment
 *   L6: gPTP sync convergence problem
 *
 * Reference: IEEE 802.1AS-2020 §10, §11
 */

#ifndef TSN_CLOCK_H
#define TSN_CLOCK_H

#include "tsn_core.h"

/* ────────────────────────────────────────────────────────────
 * L1: gPTP Clock Data Structures
 * ──────────────────────────────────────────────────────────── */

/** Clock quality levels per IEEE 802.1AS-2020 §6.4 */
typedef enum {
    TSN_CLOCK_CLASS_6   = 6,   /* PRTC locked (Primary Reference Time) */
    TSN_CLOCK_CLASS_7   = 7,   /* PRTC unlocked in holdover */
    TSN_CLOCK_CLASS_13  = 13,  /* Application-specific: ARB locked */
    TSN_CLOCK_CLASS_14  = 14,  /* Application-specific: ARB holdover */
    TSN_CLOCK_CLASS_52  = 52,  /* Degradation A */
    TSN_CLOCK_CLASS_58  = 58,  /* Degradation B — default for bridges */
    TSN_CLOCK_CLASS_187 = 187, /* Degradation C */
    TSN_CLOCK_CLASS_193 = 193, /* Degradation D */
    TSN_CLOCK_CLASS_248 = 248, /* Default (no grandmaster) */
    TSN_CLOCK_CLASS_255 = 255, /* Slave-only clock */
} tsn_clock_class_t;

/** Clock accuracy enumeration (802.1AS-2020 §6.4.3.5) */
typedef enum {
    TSN_CLOCK_ACCURACY_25NS     = 32,  /* Within 25 ns */
    TSN_CLOCK_ACCURACY_100NS    = 33,  /* Within 100 ns */
    TSN_CLOCK_ACCURACY_250NS    = 34,  /* Within 250 ns */
    TSN_CLOCK_ACCURACY_1US      = 35,  /* Within 1 us */
    TSN_CLOCK_ACCURACY_2_5US    = 36,  /* Within 2.5 us */
    TSN_CLOCK_ACCURACY_10US     = 37,  /* Within 10 us */
    TSN_CLOCK_ACCURACY_25US     = 38,  /* Within 25 us */
    TSN_CLOCK_ACCURACY_100US    = 39,  /* Within 100 us */
    TSN_CLOCK_ACCURACY_250US    = 40,  /* Within 250 us */
    TSN_CLOCK_ACCURACY_1MS      = 41,  /* Within 1 ms */
    TSN_CLOCK_ACCURACY_2_5MS    = 42,  /* Within 2.5 ms */
    TSN_CLOCK_ACCURACY_10MS     = 43,  /* Within 10 ms */
    TSN_CLOCK_ACCURACY_25MS     = 44,  /* Within 25 ms */
    TSN_CLOCK_ACCURACY_100MS    = 45,  /* Within 100 ms */
    TSN_CLOCK_ACCURACY_250MS    = 46,  /* Within 250 ms */
    TSN_CLOCK_ACCURACY_1S       = 47,  /* Within 1 s */
    TSN_CLOCK_ACCURACY_10S      = 48,  /* Within 10 s */
    TSN_CLOCK_ACCURACY_UNKNOWN  = 254, /* Accuracy unknown */
} tsn_clock_accuracy_t;

/** gPTP message types */
typedef enum {
    TSN_PTP_SYNC        = 0,  /* Sync message */
    TSN_PTP_DELAY_REQ   = 1,  /* Delay Request */
    TSN_PTP_PDELAY_REQ  = 2,  /* Peer Delay Request */
    TSN_PTP_PDELAY_RESP = 3,  /* Peer Delay Response */
    TSN_PTP_FOLLOW_UP   = 8,  /* Follow Up (carries t1) */
    TSN_PTP_DELAY_RESP  = 9,  /* Delay Response */
    TSN_PTP_PDELAY_RESP_FUP = 10, /* Peer Delay Response Follow Up */
    TSN_PTP_ANNOUNCE    = 11, /* Announce (for BMCA) */
    TSN_PTP_SIGNALING   = 12, /* Signaling message */
} tsn_ptp_message_type_t;

/** BMCA port state */
typedef enum {
    TSN_PORT_MASTER       = 0,  /* Port is time transmitter */
    TSN_PORT_SLAVE        = 1,  /* Port is time receiver */
    TSN_PORT_PASSIVE      = 2,  /* Port neither master nor slave */
    TSN_PORT_DISABLED     = 3,  /* Port disabled */
    TSN_PORT_FAULTY       = 4,  /* Port faulty */
    TSN_PORT_PRE_MASTER   = 5,  /* Pre-master (transitional) */
    TSN_PORT_UNCALIBRATED = 6,  /* Not yet synchronized */
} tsn_port_state_t;

/** gPTP clock identity (8-byte EUI-64) */
typedef struct {
    uint8_t id[8];
} tsn_clock_identity_t;

/** Clock quality data set (802.1AS-2020 §10.6.2.2) */
typedef struct {
    tsn_clock_identity_t  grandmaster_identity;
    uint16_t              grandmaster_priority1;
    tsn_clock_class_t     grandmaster_clock_class;
    tsn_clock_accuracy_t  grandmaster_clock_accuracy;
    uint32_t              grandmaster_offset_scaled_log_variance;
    uint16_t              grandmaster_priority2;
    uint8_t               steps_removed;  /* Hops from grandmaster */
} tsn_clock_quality_t;

/** gPTP clock instance — models a single gPTP-capable node */
#define TSN_MAX_PORTS_PER_CLOCK 16

typedef struct {
    tsn_clock_identity_t identity;
    uint8_t              domain_number;    /* gPTP domain (default 0) */
    uint16_t             priority1;
    uint16_t             priority2;
    tsn_clock_class_t    clock_class;
    tsn_clock_accuracy_t clock_accuracy;
    uint32_t             offset_scaled_log_variance;
    tsn_port_state_t     port_states[TSN_MAX_PORTS_PER_CLOCK];
    uint8_t              num_ports;
    bool                 is_grandmaster;
    tsn_timestamp_t      local_time;       /* Current clock value */
    double               rate_ratio;       /* Frequency offset relative to GM */
    int64_t              mean_path_delay_ns; /* Mean path delay to parent */
    tsn_timestamp_t      last_sync_ingress;  /* t1 from last Sync */
    tsn_timestamp_t      last_sync_egress;   /* t2 at receipt */
    int64_t              offset_from_master_ns; /* Current offset estimate */
    double               neighbor_rate_ratio;  /* Rate ratio to neighbor */
    /* PI servo parameters for clock correction */
    double               servo_kp;         /* Proportional gain */
    double               servo_ki;         /* Integral gain */
    double               servo_integral;   /* Accumulated integral term */
} tsn_gptp_clock_t;

/* ────────────────────────────────────────────────────────────
 * L2: BMCA — Best Master Clock Algorithm
 * ──────────────────────────────────────────────────────────── */

/**
 * Compare two clock quality data sets for BMCA.
 * Returns: negative if `a` is better master, positive if `b` is better,
 * zero if equal quality.
 *
 * BMCA comparison order (802.1AS-2020 §10.3.6):
 *   1. priority1 (lower is better)
 *   2. clockClass (lower is better)
 *   3. clockAccuracy (lower is better)
 *   4. offsetScaledLogVariance (lower is better)
 *   5. priority2 (lower is better)
 *   6. clockIdentity (lower is better — tiebreaker)
 */
int tsn_bmca_compare(const tsn_clock_quality_t *a, const tsn_clock_quality_t *b);

/**
 * Run the BMCA on a clock with updated port announce information.
 * Determines the recommended state for each port based on
 * the best received Announce message on each port.
 *
 * @param clock           Local clock (updated with new states)
 * @param port_qualities  Array of best quality seen on each port
 * @return                Index of port recommended as slave, or -1 if GM
 */
int tsn_bmca_run(tsn_gptp_clock_t *clock,
                 const tsn_clock_quality_t port_qualities[]);

/* ────────────────────────────────────────────────────────────
 * L3: Clock Servo — PI Control Loop
 * ──────────────────────────────────────────────────────────── */

/**
 * Initialize a gPTP clock with default parameters.
 * @param clock       Clock instance to initialize
 * @param identity    8-byte EUI-64 identity
 * @param num_ports   Number of gPTP-capable ports
 */
void tsn_clock_init(tsn_gptp_clock_t *clock,
                    const tsn_clock_identity_t *identity,
                    uint8_t num_ports);

/**
 * Update the clock servo with a new offset measurement.
 * Implements a PI controller:
 *   correction = Kp * offset + Ki * integral
 *   integral += offset
 *
 * The correction is applied as a rate adjustment:
 *   rate_ratio -= correction / sync_interval
 *
 * @param clock            Local clock
 * @param offset_ns         Measured offset from master (ns)
 * @param sync_interval_ns  Time since last sync (ns)
 */
void tsn_clock_servo_update(tsn_gptp_clock_t *clock,
                            int64_t offset_ns,
                            int64_t sync_interval_ns);

/**
 * Process a received Sync message.
 * Records t2 (time of receipt). The t1 value comes separately in
 * the Follow_Up message.
 */
void tsn_clock_process_sync(tsn_gptp_clock_t *clock,
                            const tsn_timestamp_t *t2);

/**
 * Process a received Follow_Up message carrying t1.
 * Completes the offset computation:
 *   offset = (t2 - t1) - meanPathDelay
 */
void tsn_clock_process_follow_up(tsn_gptp_clock_t *clock,
                                 const tsn_timestamp_t *t1);

/* ────────────────────────────────────────────────────────────
 * L4: Two-Way Delay Measurement Theorem
 * ──────────────────────────────────────────────────────────── */

/**
 * Compute the mean path delay using the two-way exchange.
 *
 * Theorem (IEEE 802.1AS-2020 §11.2.3):
 * Given timestamps t1 (Sync departure at master), t2 (Sync arrival at slave),
 * t3 (Delay_Req departure at slave), t4 (Delay_Req arrival at master):
 *
 *   meanPathDelay = ((t4 − t1) − (t3 − t2)) / 2
 *
 * This assumes symmetric path delay.
 * The slave-to-master offset at Sync time is:
 *   offset = (t2 − t1) − meanPathDelay
 *
 * @param t1  Sync departure time (master clock)
 * @param t2  Sync arrival time (slave clock)
 * @param t3  Delay_Req departure time (slave clock)
 * @param t4  Delay_Req arrival time (master clock)
 * @return    Mean path delay in nanoseconds
 */
int64_t tsn_compute_mean_path_delay(const tsn_timestamp_t *t1,
                                    const tsn_timestamp_t *t2,
                                    const tsn_timestamp_t *t3,
                                    const tsn_timestamp_t *t4);

/**
 * Compute the slave offset from master using the two-way exchange.
 *   offset_from_master = (t2 − t1) − meanPathDelay
 *
 * @param t1,t2,t3,t4  As above
 * @param mean_delay_ns Output: mean path delay
 * @param offset_ns    Output: slave offset from master
 */
void tsn_compute_offset_and_delay(const tsn_timestamp_t *t1,
                                   const tsn_timestamp_t *t2,
                                   const tsn_timestamp_t *t3,
                                   const tsn_timestamp_t *t4,
                                   int64_t *mean_delay_ns,
                                   int64_t *offset_ns);

/**
 * Run the peer-to-peer delay measurement (Pdelay).
 *
 * Theorem (Pdelay measurement, 802.1AS-2020 §11.4):
 *   Pdelay = ((t4 − t1) − (t3 − t2)) / 2
 * This is identical to the two-way formula but runs per-link
 * rather than end-to-end.
 *
 * @param t1  Pdelay_Req departure
 * @param t2  Pdelay_Req arrival at responder
 * @param t3  Pdelay_Resp departure at responder
 * @param t4  Pdelay_Resp arrival at requestor
 * @return    Peer delay in nanoseconds
 */
int64_t tsn_compute_pdelay(const tsn_timestamp_t *t1,
                           const tsn_timestamp_t *t2,
                           const tsn_timestamp_t *t3,
                           const tsn_timestamp_t *t4);

/**
 * Compute neighbor rate ratio from successive Sync messages.
 *
 * Theorem (802.1AS-2020 §10.5.2.2):
 * Given two successive Sync events at t1_prev and t1_curr,
 * received at t2_prev and t2_curr:
 *   neighborRateRatio = (t1_curr − t1_prev) / (t2_curr − t2_prev)
 *
 * @param t1_prev,t2_prev  First Sync pair
 * @param t1_curr,t2_curr  Second Sync pair
 * @return                 Rate ratio (unitless, ≈1.0 for no offset)
 */
double tsn_compute_neighbor_rate_ratio(const tsn_timestamp_t *t1_prev,
                                       const tsn_timestamp_t *t2_prev,
                                       const tsn_timestamp_t *t1_curr,
                                       const tsn_timestamp_t *t2_curr);

/* ────────────────────────────────────────────────────────────
 * L5: Clock Servo Tuning
 * ──────────────────────────────────────────────────────────── */

/**
 * Set PI servo gains for clock synchronization.
 * Typical values: Kp = 0.1, Ki = 0.001 for stable convergence.
 */
void tsn_clock_set_servo_gains(tsn_gptp_clock_t *clock,
                               double kp, double ki);

/**
 * Get the current estimated offset from the grandmaster.
 */
int64_t tsn_clock_get_offset(const tsn_gptp_clock_t *clock);

/**
 * Advance the local clock by a time increment.
 * Also applies the rate correction factor.
 */
void tsn_clock_advance(tsn_gptp_clock_t *clock, int64_t delta_ns);

/**
 * Get the current local time of the clock.
 */
const tsn_timestamp_t *tsn_clock_get_time(const tsn_gptp_clock_t *clock);

/**
 * Check if the clock is synchronized (offset within threshold).
 */
bool tsn_clock_is_synchronized(const tsn_gptp_clock_t *clock,
                               int64_t threshold_ns);

/* ────────────────────────────────────────────────────────────
 * gPTP Message construction/parsing
 * ──────────────────────────────────────────────────────────── */

/** gPTP Announce message TLV */
typedef struct {
    tsn_clock_quality_t clock_quality;
    uint16_t            message_type;
    uint8_t             domain_number;
    uint16_t            sequence_id;
} tsn_ptp_announce_t;

/** gPTP Sync/Follow_Up common header */
typedef struct {
    tsn_timestamp_t origin_timestamp;  /* t1 in Sync, preciseOriginTimestamp in Follow_Up */
    uint16_t        sequence_id;
    uint8_t         domain_number;
    uint16_t        correction_field_ns;  /* Residence + path delay */
} tsn_ptp_sync_info_t;

/** Initialize an Announce message with clock quality data. */
void tsn_ptp_announce_init(tsn_ptp_announce_t *announce,
                           const tsn_gptp_clock_t *clock);

/** Initialize Sync info: set origin_timestamp to current clock time. */
void tsn_ptp_sync_info_init(tsn_ptp_sync_info_t *sync,
                            const tsn_timestamp_t *origin_ts);

/** Update the correction field: add residence time and link delay. */
void tsn_ptp_add_correction(tsn_ptp_sync_info_t *sync,
                            int64_t residence_ns, int64_t link_delay_ns);

#endif /* TSN_CLOCK_H */
