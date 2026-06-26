/**
 * @file line_driver.h
 * @brief Physical layer line driver and receiver models
 *
 * Knowledge coverage: L1 voltage level definitions, L2 differential vs
 *   single-ended signaling, L3 transmission line behavior,
 *   L6 eye diagram analysis, L7 industrial noise modeling
 * Reference: TI SN65HVD08; Maxim MAX485; "High-Speed Digital Design" - Johnson
 */

#ifndef LINE_DRIVER_H
#define LINE_DRIVER_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* L1 Line Driver Types */

typedef enum {
    DRIVER_RS232_TXD,
    DRIVER_RS232_RTS,
    DRIVER_RS485_A_B,
    DRIVER_RS485_DE,
    DRIVER_TTL_UART
} driver_type_t;

typedef enum {
    EDGE_RISING,
    EDGE_FALLING,
    EDGE_NONE
} signal_edge_t;

typedef enum {
    NOISE_NONE,
    NOISE_WHITE_GAUSSIAN,
    NOISE_IMPULSE,
    NOISE_SINUSOIDAL,
    NOISE_CROSSTALK,
    NOISE_GROUND_SHIFT
} noise_type_t;

/* L1/L3 Data Structures */

/** Electrical model of a line driver (Thevenin equivalent) */
typedef struct {
    driver_type_t type;
    double   output_high_voltage;
    double   output_low_voltage;
    double   output_resistance_ohm;
    double   short_circuit_current_ma;
    double   rise_time_ns;
    double   fall_time_ns;
    double   propagation_delay_ns;
    double   slew_rate_v_us;
    bool     tri_state;
    double   leakage_current_ua;
} line_driver_model_t;

/** Electrical model of a line receiver */
typedef struct {
    driver_type_t type;
    double   input_impedance_ohm;
    double   input_capacitance_pf;
    double   threshold_positive_mv;
    double   threshold_negative_mv;
    double   hysteresis_mv;
    double   propagation_delay_ns;
    double   common_mode_range_min_v;
    double   common_mode_range_max_v;
    bool     fail_safe;
} line_receiver_model_t;

/** RS-485 differential pair state */
typedef struct {
    double   voltage_a;
    double   voltage_b;
    double   differential;
    double   common_mode;
    double   offset_mv;
    double   noise_coupled_mv;
} differential_pair_t;

/** Sampled waveform for signal analysis */
typedef struct {
    double  *time_ns;
    double  *voltage;
    uint32_t sample_count;
    uint32_t sample_capacity;
    double   sample_interval_ns;
    double   duration_ns;
} signal_waveform_t;

/** Noise source model */
typedef struct {
    noise_type_t type;
    double   amplitude_mv;
    double   frequency_hz;
    double   duty_cycle;
    double   coupling_factor;
    bool     repetitive;
    double   repetition_period_ms;
} noise_model_t;

/** Transmission line cable segment model (RLCG) */
typedef struct {
    double   length_m;
    double   resistance_per_m;
    double   inductance_per_m_nh;
    double   capacitance_per_m_pf;
    double   conductance_per_m_us;
    double   characteristic_impedance_ohm;
    double   propagation_delay_ns_per_m;
    double   attenuation_db_per_100m;
} cable_segment_t;

/** Signal integrity analysis result */
typedef struct {
    double   overshoot_percent;
    double   undershoot_percent;
    double   settling_time_ns;
    double   ringback_percent;
    double   monotonic_rise;
    double   monotonic_fall;
    bool     within_margin;
} signal_integrity_result_t;

/** Industrial noise environment characterization */
typedef struct {
    double   background_noise_rms_mv;
    double   impulsive_noise_peak_mv;
    double   impulsive_rate_per_sec;
    double   power_line_harmonics_mv;
    double   cross_talk_coupling_db;
    bool     heavy_industrial_environment;
} noise_environment_t;

/* L5/L6 API Declarations */

void line_driver_model_default(driver_type_t type, line_driver_model_t *driver);
void line_receiver_model_default(driver_type_t type, line_receiver_model_t *receiver);
void cable_segment_default(cable_segment_t *cable, double length_m);
void noise_model_default(noise_type_t type, noise_model_t *noise);
void noise_environment_default_industrial(noise_environment_t *env);
void noise_environment_default_office(noise_environment_t *env);

double line_driver_compute_rise_time(const line_driver_model_t *driver,
                                      double load_capacitance_pf);
double line_driver_compute_power(const line_driver_model_t *driver,
                                  double load_resistance);
int  differential_pair_update(differential_pair_t *pair,
                               double voltage_a, double voltage_b);
bool differential_pair_decode(const differential_pair_t *pair,
                               double threshold_mv, bool *logic_out);
int  signal_waveform_init(signal_waveform_t *wf, uint32_t capacity,
                           double sample_interval_ns);
void signal_waveform_free(signal_waveform_t *wf);
int  signal_waveform_add_sample(signal_waveform_t *wf, double time_ns,
                                 double voltage);
int  signal_waveform_generate_bit(signal_waveform_t *wf, bool bit_value,
                                   double bit_start_ns, double bit_period_ns,
                                   const line_driver_model_t *driver);
int  signal_waveform_measure_eye(const signal_waveform_t *wf,
                                  double bit_period_ns,
                                  double *eye_height_mv_out,
                                  double *eye_width_ns_out,
                                  double *jitter_pp_ns_out);
double noise_model_generate(const noise_model_t *noise, double time_ms);
double noise_environment_apply(const noise_environment_t *env, double signal_mv,
                                double time_ms, uint32_t *seed);
int  cable_segment_transfer_function(const cable_segment_t *cable,
                                      double frequency_hz,
                                      double *magnitude_db_out,
                                      double *phase_deg_out);
double cable_segment_critical_length(const cable_segment_t *cable,
                                      double signal_rise_time_ns);
int  analyze_signal_integrity(const signal_waveform_t *wf,
                               double voh, double vol,
                               signal_integrity_result_t *result_out);
double compute_common_mode_noise_rejection(const differential_pair_t *pair,
                                            double cm_noise_mv);
double line_driver_simulate_rs485_waveform(double t_ns, double bit_start_ns,
                                            double bit_period_ns,
                                            bool bit_value,
                                            const line_driver_model_t *driver,
                                            double cable_length_m);
double compute_eye_q_factor(double eye_height_mv, double noise_rms_mv);
double estimate_ber_from_q_factor(double q_factor);

#endif /* LINE_DRIVER_H */