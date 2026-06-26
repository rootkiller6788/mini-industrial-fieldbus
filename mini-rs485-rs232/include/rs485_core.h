/**
 * @file rs485_core.h
 * @brief RS-485 (TIA/EIA-485-A) differential multi-point serial interface
 *
 * Knowledge coverage: L1 definitions, L2 core concepts,
 *   L3 transmission line math, L4 termination theory, L5 direction control
 * Reference: TIA/EIA-485-A Standard; TI SLLA036D; Axelson (2007)
 */

#ifndef RS485_CORE_H
#define RS485_CORE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* L1 DEFINITIONS -- Core RS-485 Parameters */

#define RS485_MAX_UNIT_LOADS          32
#define RS485_MAX_QUARTER_LOADS      128
#define RS485_CHARACTERISTIC_IMPEDANCE 120.0
#define RS485_TERMINATION_RESISTOR   120.0
#define RS485_RECEIVER_THRESHOLD_MV  200.0
#define RS485_VCM_MIN                (-7.0)
#define RS485_VCM_MAX                12.0
#define RS485_VOD_MIN                1.5
#define RS485_VOD_MAX                5.0
#define RS485_SPEED_DISTANCE_TABLE_SIZE 12
#define RS485_UNIT_LOAD_CURRENT_MA   1.0
#define RS485_FAILSAFE_THRESHOLD_MV  200.0
#define RS485_VELOCITY_FACTOR        0.66
#define RS485_SPEED_OF_LIGHT_MS      299792458.0
#define RS485_KNEE_FACTOR            0.35
#define RS485_MAX_CABLE_LENGTH_M     1200.0
#define RS485_IDLE_THRESHOLD_MV      100.0

#define RS485_BAUD_300              300
#define RS485_BAUD_600              600
#define RS485_BAUD_1200            1200
#define RS485_BAUD_2400            2400
#define RS485_BAUD_4800            4800
#define RS485_BAUD_9600            9600
#define RS485_BAUD_14400          14400
#define RS485_BAUD_19200          19200
#define RS485_BAUD_28800          28800
#define RS485_BAUD_38400          38400
#define RS485_BAUD_57600          57600
#define RS485_BAUD_76800          76800
#define RS485_BAUD_115200        115200
#define RS485_BAUD_230400        230400
#define RS485_BAUD_460800        460800
#define RS485_BAUD_921600        921600

/* L1 Enumerations */

typedef enum {
    RS485_TOPOLOGY_MULTIDROP,
    RS485_TOPOLOGY_MULTIPOINT,
    RS485_TOPOLOGY_REPEATED,
    RS485_TOPOLOGY_STAR
} rs485_topology_t;

typedef enum {
    RS485_MODE_RX,
    RS485_MODE_TX,
    RS485_MODE_HALF_DUPLEX,
    RS485_MODE_FULL_DUPLEX,
    RS485_MODE_AUTO_DIRECTION
} rs485_mode_t;

typedef enum {
    RS485_UL_FULL       = 1,
    RS485_UL_HALF       = 2,
    RS485_UL_QUARTER    = 4,
    RS485_UL_EIGHTH     = 8
} rs485_unit_load_t;

typedef enum {
    RS485_DE_ACTIVE_HIGH,
    RS485_DE_ACTIVE_LOW
} rs485_de_polarity_t;

typedef enum {
    RS485_BUS_IDLE,
    RS485_BUS_MARK,
    RS485_BUS_SPACE,
    RS485_BUS_CONTENTION,
    RS485_BUS_FAULT
} rs485_bus_state_t;

/* L1 Core Data Structures */

typedef struct {
    uint8_t  address;
    double   unit_load;
    double   input_capacitance_pf;
    bool     termination_enabled;
    double   bias_pullup_ohm;
    double   bias_pulldown_ohm;
    rs485_mode_t current_mode;
    double   driver_vod_typical;
    double   receiver_threshold_mv;
    uint32_t max_signaling_rate_bps;
} rs485_node_t;

/** L3: Z0 = sqrt((R+jwL)/(G+jwC)) ~= 120 Ohm for CAT5 */
typedef struct {
    double   length_m;
    double   characteristic_impedance_ohm;
    double   propagation_delay_ns_per_m;
    double   capacitance_per_m_pf;
    double   dc_resistance_loop_per_m;
    double   termination_resistor_ohm;
    double   termination_voltage_v;
    uint32_t max_node_count;
    uint32_t active_node_count;
    rs485_node_t *nodes;
    bool     failsafe_biased;
    double   failsafe_diff_voltage_mv;
    double   common_mode_voltage;
} rs485_bus_t;

/** L4: Rate-Length product limited by transmission line effects */
typedef struct {
    uint32_t bit_rate_bps;
    double   max_distance_m;
    double   cable_type_awg;
    bool     termination_required;
} rs485_speed_distance_t;

/** L3: f_knee = 0.35/t_rise determines bandwidth */
typedef struct {
    double   driver_prop_delay_ns;
    double   driver_rise_time_ns;
    double   driver_fall_time_ns;
    double   receiver_prop_delay_ns;
    double   driver_enable_time_ns;
    double   driver_disable_time_ns;
    double   bit_time_ns;
    double   sampling_point_ns;
} rs485_timing_params_t;

typedef struct {
    uint64_t framing_errors;
    uint64_t parity_errors;
    uint64_t overrun_errors;
    uint64_t noise_glitch_count;
    uint64_t contention_events;
    uint64_t break_conditions;
    uint64_t total_bytes_rx;
    uint64_t total_bytes_tx;
} rs485_error_counters_t;

typedef struct {
    uint32_t baud_rate;
    uint8_t  data_bits;
    uint8_t  stop_bits_num;
    uint8_t  stop_bits_denom;
    bool     parity_enabled;
    bool     parity_even;
    bool     termination_enabled;
    double   termination_ohm;
    bool     failsafe_biased;
    double   pullup_ohm;
    double   pulldown_ohm;
    rs485_de_polarity_t de_polarity;
    rs485_mode_t mode;
    double   vcc_voltage;
    bool     slew_rate_limited;
} rs485_config_t;

/** L6: Eye diagram is standard serial link quality metric */
typedef struct {
    double   eye_height_mv;
    double   eye_width_ns;
    double   peak_to_peak_jitter_ns;
    double   rms_jitter_ns;
    double   signal_to_noise_ratio_db;
    double   bit_error_rate_estimate;
    double   noise_margin_mv;
} rs485_eye_diagram_t;

/** L3: Gamma=(ZL-Z0)/(ZL+Z0), VSWR=(1+|Gamma|)/(1-|Gamma|) */
typedef struct {
    double   reflection_coefficient;
    double   vswr;
    double   return_loss_db;
    double   reflected_voltage_percent;
    bool     impedance_matched;
} rs485_reflection_t;

/** L3: C_total = sum(C_node_i) + C_cable */
typedef struct {
    double   total_unit_load;
    double   total_capacitance_pf;
    double   cable_capacitance_pf;
    double   max_achievable_rate_bps;
    double   unit_load_headroom;
    bool     within_spec;
} rs485_load_budget_t;

/* L2/L5 API Declarations */

int  rs485_bus_init(rs485_bus_t *bus, double length_m, uint32_t max_nodes);
void rs485_bus_destroy(rs485_bus_t *bus);
int  rs485_bus_add_node(rs485_bus_t *bus, const rs485_node_t *node);
int  rs485_bus_remove_node(rs485_bus_t *bus, uint32_t index);
double rs485_bus_total_unit_load(const rs485_bus_t *bus);
rs485_bus_state_t rs485_decode_bus_state(double vdiff_mv);
uint32_t rs485_max_bitrate_for_length(const rs485_bus_t *bus);
double rs485_max_length_for_bitrate(const rs485_bus_t *bus, uint32_t bit_rate);
double rs485_termination_power(double vod, double r_term_ohm);
int  rs485_calculate_failsafe(double vcc, double r_term_ohm,
                               double target_diff_mv,
                               double *r_pullup_out, double *r_pulldown_out);
bool rs485_can_add_node(const rs485_bus_t *bus, double new_node_ul);
void rs485_compute_auto_direction_timing(const rs485_config_t *config,
                                          const rs485_timing_params_t *timing,
                                          double *t_setup_ns_out,
                                          double *t_hold_ns_out);
bool rs485_detect_contention(double vdiff_mv, bool is_transmitting,
                              double driver_vod_max_mv);
int  rs485_generate_speed_distance_table(rs485_speed_distance_t *table);
double rs485_calculate_common_mode(const rs485_bus_t *bus);
int  rs485_validate_configuration(const rs485_config_t *config,
                                   const rs485_bus_t *bus);
void rs485_node_init_default(rs485_node_t *node, uint8_t address);
int  rs485_get_bit_time_ns(uint32_t baud_rate, double *bit_time_out);
void rs485_config_default(rs485_config_t *config);
int  rs485_compute_bus_attenuation(const rs485_bus_t *bus, uint32_t freq_hz,
                                    double *attenuation_db_out);
int  rs485_measure_eye_diagram(const rs485_bus_t *bus, uint32_t baud_rate,
                                double noise_rms_mv, rs485_eye_diagram_t *eye_out);
int  rs485_compute_reflection(const rs485_bus_t *bus, rs485_reflection_t *ref_out);
int  rs485_compute_load_budget(const rs485_bus_t *bus, rs485_load_budget_t *budget_out);

#endif /* RS485_CORE_H */