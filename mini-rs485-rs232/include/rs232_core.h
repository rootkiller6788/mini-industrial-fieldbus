/**
 * @file rs232_core.h
 * @brief RS-232 (TIA/EIA-232-F) single-ended serial interface
 *
 * Knowledge coverage: L1 definitions, L2 core concepts,
 *   L3 voltage signaling math, L4 channel capacity, L5 flow control
 * Reference: TIA/EIA-232-F; Axelson "Serial Port Complete" (2007)
 */

#ifndef RS232_CORE_H
#define RS232_CORE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* L1 DEFINITIONS -- RS-232 Voltage Levels */

/** MARK (logic 1): -3V to -15V driver, -3V to -25V receiver */
#define RS232_VOLTAGE_MARK_MIN       (-15.0)
#define RS232_VOLTAGE_MARK_MAX       (-3.0)
/** SPACE (logic 0): +3V to +15V driver, +3V to +25V receiver */
#define RS232_VOLTAGE_SPACE_MIN       3.0
#define RS232_VOLTAGE_SPACE_MAX      15.0
/** Transition region (-3V to +3V = indeterminate) */
#define RS232_TRANSITION_REGION_MIN  (-3.0)
#define RS232_TRANSITION_REGION_MAX   3.0
/** Driver output voltage swing (min +/-5V with 3-7k load) */
#define RS232_DRIVER_MIN_SWING_V      5.0
/** Max cable capacitance (2500 pF per standard) */
#define RS232_MAX_CABLE_CAPACITANCE_PF 2500.0
/** Max data rate */
#define RS232_MAX_DATA_RATE_BPS       115200
/** Standard RS-232 baud rates */
#define RS232_BAUD_300               300
#define RS232_BAUD_1200             1200
#define RS232_BAUD_2400             2400
#define RS232_BAUD_4800             4800
#define RS232_BAUD_9600             9600
#define RS232_BAUD_14400           14400
#define RS232_BAUD_19200           19200
#define RS232_BAUD_38400           38400
#define RS232_BAUD_57600           57600
#define RS232_BAUD_115200         115200
/** Driver output resistance (300 Ohm min) */
#define RS232_DRIVER_OUTPUT_RESISTANCE_MIN 300.0
/** Receiver input resistance (3-7 kOhm typical) */
#define RS232_RECEIVER_INPUT_RESISTANCE    5000.0
/** Max recommended cable length (15m at 20kbps) */
#define RS232_MAX_CABLE_LENGTH_M          15.0
/** Driver slew rate (30 V/us typical for MAX232) */
#define RS232_DRIVER_SLEW_RATE_V_PER_US   30.0

/* L1 Handshake Signals */

typedef enum {
    RS232_SIGNAL_RTS,
    RS232_SIGNAL_CTS,
    RS232_SIGNAL_DTR,
    RS232_SIGNAL_DSR,
    RS232_SIGNAL_DCD,
    RS232_SIGNAL_RI,
    RS232_SIGNAL_TXD,
    RS232_SIGNAL_RXD,
    RS232_SIGNAL_MAX
} rs232_signal_t;

typedef enum {
    RS232_ASSERTED,
    RS232_DEASSERTED,
    RS232_UNKNOWN
} rs232_signal_state_t;

typedef enum {
    RS232_FLOW_NONE,
    RS232_FLOW_RTS_CTS,
    RS232_FLOW_DTR_DSR,
    RS232_FLOW_XON_XOFF
} rs232_flow_control_t;

typedef enum {
    RS232_CONN_DB9,
    RS232_CONN_DB25,
    RS232_CONN_RJ45,
    RS232_CONN_CUSTOM
} rs232_connector_t;

typedef enum {
    RS232_VARIANT_STANDARD,
    RS232_VARIANT_LOW_VOLT,
    RS232_VARIANT_TTL,
    RS232_VARIANT_CMOS
} rs232_variant_t;

/* L1 Core Data Structures */

/** Measured RS-232 voltage levels for each signal line */
typedef struct {
    double   txd_voltage;
    double   rxd_voltage;
    double   rts_voltage;
    double   cts_voltage;
    double   dtr_voltage;
    double   dsr_voltage;
    double   dcd_voltage;
    double   ri_voltage;
} rs232_signal_levels_t;

/** Complete RS-232 port configuration */
typedef struct {
    uint32_t baud_rate;
    uint8_t  data_bits;
    uint8_t  stop_bits_num;
    uint8_t  stop_bits_denom;
    bool     parity_enabled;
    bool     parity_even;
    rs232_flow_control_t flow_control;
    rs232_variant_t variant;
    rs232_connector_t connector;
    bool     dtr_asserted_on_open;
    bool     rts_asserted_on_open;
} rs232_port_config_t;

/** RS-232 link quality assessment */
typedef struct {
    double   noise_margin_mark_mv;
    double   noise_margin_space_mv;
    double   cable_capacitance_pf;
    double   max_achievable_rate_bps;
    double   slew_rate_vus;
    bool     signal_quality_pass;
} rs232_link_quality_t;

/** UART frame description for RS-232 */
typedef struct {
    uint8_t  data_bits;
    uint8_t  stop_bits;
    bool     parity_enabled;
    bool     parity_even;
    bool     two_stop_bits;
    bool     use_1p5_stop;
    uint32_t baud_rate;
} rs232_framing_t;

/** Break condition state tracking */
typedef struct {
    bool     break_requested;
    bool     break_detected;
    double   break_duration_ms;
    uint32_t break_min_duration_ms;
} rs232_break_state_t;

/** RS-232 cable electrical model */
typedef struct {
    double   length_m;
    double   capacitance_per_m_pf;
    double   total_capacitance_pf;
    double   resistance_ohm;
    double   inductance_per_m_nh;
    bool     shielded;
    double   shield_to_ground_pf;
} rs232_cable_model_t;

/* L2/L5 API Declarations */

void rs232_port_config_default(rs232_port_config_t *config);
int  rs232_decode_voltage_to_logic(double voltage, bool *logic_out);
rs232_signal_state_t rs232_classify_signal(double voltage);
double rs232_logic_to_voltage_mark(bool logic_level, rs232_variant_t variant);
double rs232_logic_to_voltage_space(bool logic_level, rs232_variant_t variant);
int  rs232_calculate_max_rate(const rs232_cable_model_t *cable,
                               rs232_variant_t variant, double *rate_out);
int  rs232_calculate_max_length(const rs232_cable_model_t *cable,
                                 uint32_t baud_rate, double *length_out);
int  rs232_assess_link_quality(const rs232_signal_levels_t *levels,
                                rs232_variant_t variant,
                                rs232_link_quality_t *quality_out);
void rs232_init_signal_levels(rs232_signal_levels_t *levels);
void rs232_cable_model_default(rs232_cable_model_t *cable, double length_m);
int  rs232_framing_validate(const rs232_framing_t *framing);
uint32_t rs232_framing_bits_per_byte(const rs232_framing_t *framing);
double rs232_framing_byte_time_ms(const rs232_framing_t *framing);
double rs232_framing_efficiency(const rs232_framing_t *framing);
double rs232_calculate_slew_rate(double v_swing, double rise_time_ns);

#endif /* RS232_CORE_H */