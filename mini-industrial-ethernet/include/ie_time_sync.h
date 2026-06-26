#ifndef IE_TIME_SYNC_H
#define IE_TIME_SYNC_H
#include <stdint.h>
#include <stddef.h>
#include "ie_frame.h"

typedef enum { PTP_CLOCK_ORDINARY=0, PTP_CLOCK_BOUNDARY=1, PTP_CLOCK_TRANSPARENT_E2E=2, PTP_CLOCK_TRANSPARENT_P2P=3 } ptp_clock_type_t;
typedef enum { PTP_PORT_INITIALIZING=0, PTP_PORT_MASTER=5, PTP_PORT_PASSIVE=6, PTP_PORT_SLAVE=8 } ptp_port_state_t;

typedef struct { uint64_t seconds; uint32_t nanoseconds; } ptp_timestamp_t;
typedef struct { uint8_t id[8]; } ptp_clock_id_t;
typedef struct { uint8_t clock_class; uint8_t clock_accuracy; uint16_t offset_scaled_log_variance; } ptp_clock_quality_t;

typedef enum {
    PTP_ACCURACY_25NS=32, PTP_ACCURACY_100NS=33, PTP_ACCURACY_1US=35,
    PTP_ACCURACY_10US=37, PTP_ACCURACY_100US=39, PTP_ACCURACY_1MS=41, PTP_ACCURACY_UNKNOWN=0xFE
} ptp_clock_accuracy_t;

/** PTP default dataset (from IEEE 1588-2008 Clause 8.2.1).
 *  Contains all configurable parameters for a PTP instance. */
typedef struct {
    uint8_t  domain_number;
    uint8_t  priority1, priority2;
    uint8_t  clock_class;
    uint8_t  clock_accuracy;
    uint16_t offset_scaled_log_variance;
    int8_t   log_announce_interval;
    int8_t   log_sync_interval;
    int8_t   log_min_delay_req_interval;
    uint8_t  announce_receipt_timeout;
    uint8_t  delay_mechanism; /**< 1=E2E, 2=P2P */
} ptp_default_ds_t;

typedef struct { uint8_t transport_specific:4, message_type:4, reserved0; uint8_t version_ptp; uint16_t message_length; uint8_t domain_number; uint8_t reserved1; uint16_t flags; int64_t correction_field; ptp_clock_id_t source_port_identity; uint16_t sequence_id; uint8_t control_field; int8_t log_message_interval; } ptp_header_t;

typedef struct { ptp_timestamp_t t1, t2, t3, t4; double offset_from_master_ns, mean_path_delay_ns; int sync_received, delay_resp_received; } ptp_slave_state_t;

typedef struct {
    double kp, ki, offset_integral, freq_correction, max_freq_correction;
    int converged; double convergence_threshold_ns;
    int convergence_count, convergence_required;
} ptp_pi_servo_t;

typedef struct {
    ptp_clock_id_t identity; uint8_t priority1, clock_class, clock_accuracy;
    uint16_t offset_scaled_log_variance; uint8_t priority2, steps_removed;
    ptp_clock_id_t grandmaster_identity;
} ptp_bmca_dataset_t;

/** PTP clock statistics for monitoring synchronization quality. */
typedef struct {
    double mean_offset_ns, std_offset_ns;
    double max_offset_ns, min_offset_ns;
    double mean_path_delay_ns, std_path_delay_ns;
    uint64_t sync_count, follow_up_count;
    uint64_t delay_req_count, delay_resp_count;
    uint64_t announce_count;
    int      gm_changes; /**< Grandmaster changes (instability indicator) */
} ptp_clock_stats_t;

/* ---- PTP Core API ---- */
int    ptp_compute_offset_and_delay(ptp_slave_state_t *state);
double ptp_crlb_timestamp_std_ns(double snr_db, double bandwidth_hz);
double ptp_cascade_error_ns(double per_hop_error_ns, int n_hops);
double ptp_asymmetry_error_ns(double len_fwd_m, double len_rev_m, int is_fiber);

/* ---- PI Clock Servo ---- */
void   ptp_pi_servo_init(ptp_pi_servo_t *servo, double kp, double ki, double max_freq_correction_ppb);
double ptp_pi_servo_update(ptp_pi_servo_t *servo, double offset_ns, double dt_s);
int    ptp_pi_servo_is_locked(const ptp_pi_servo_t *servo);
void   ptp_pi_servo_reset(ptp_pi_servo_t *servo);

/* ---- BMCA ---- */
int ptp_bmca_compare(const ptp_bmca_dataset_t *a, const ptp_bmca_dataset_t *b);
int ptp_bmca_select_master(const ptp_bmca_dataset_t *datasets, int num_clocks);

/** Run full BMCA including announce message processing.
 *  Foreign master datasets are compared against the local clock.
 *  Returns 1 if local clock should become master, 0 if slave. */
int ptp_bmca_state_decision(const ptp_bmca_dataset_t *local,
                            const ptp_bmca_dataset_t *foreign_masters,
                            int num_foreign);

/* ---- Transparent Clock ---- */
double ptp_residence_time_ns(double t_ingress_ns, double t_egress_ns);
double ptp_total_correction_ns(const double *residence_times, int n_hops);

/* ---- Timestamp Operations ---- */
double ptp_ts_to_ns(const ptp_timestamp_t *ts);
void   ptp_ns_to_ts(double ns, ptp_timestamp_t *ts);
double ptp_ts_diff_ns(const ptp_timestamp_t *a, const ptp_timestamp_t *b);

/** Add two PTP timestamps (e.g., timestamp + correction).
 *  Handles nanosecond overflow/carry into seconds. */
ptp_timestamp_t ptp_ts_add(const ptp_timestamp_t *a, double ns_offset);

/** Compare two PTP timestamps. Returns -1, 0, 1 for <, ==, >. */
int ptp_ts_compare(const ptp_timestamp_t *a, const ptp_timestamp_t *b);

/* ---- Identity and Dataset Initialization ---- */
void ptp_init_clock_id_from_mac(ptp_clock_id_t *id, const ie_mac_addr_t *mac);
void ptp_init_default_dataset(ptp_bmca_dataset_t *ds, const ptp_clock_id_t *id, int steps_to_gm);
void ptp_init_default_ds(ptp_default_ds_t *ds);

/* ---- Statistics ---- */
void ptp_clock_stats_init(ptp_clock_stats_t *stats);
void ptp_clock_stats_update(ptp_clock_stats_t *stats, double offset_ns, double delay_ns);

/** Estimate the PTP synchronization accuracy from statistics.
 *  Uses 3-sigma rule: accuracy = mean_offset + 3 * std_offset.
 *  This bounds 99.7% of samples for normally distributed errors. */
double ptp_estimate_accuracy_ns(const ptp_clock_stats_t *stats);

#endif
