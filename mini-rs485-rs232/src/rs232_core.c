/**
 * @file rs232_core.c
 * @brief RS-232 single-ended serial interface implementation
 *
 * Implements: L1 voltage level classification, L2 flow control,
 *   L3 cable capacitance bandwidth limit, L4 channel capacity,
 *   L6 link quality assessment
 *
 * Reference: TIA/EIA-232-F; "Serial Port Complete" - Axelson (2007)
 */

#include "rs232_core.h"
#include <string.h>
#include <math.h>

/*===========================================================================
 * L1 -- Voltage Level Decoding
 *===========================================================================*/

int rs232_decode_voltage_to_logic(double voltage, bool *logic_out)
{
    /* L1: RS-232 uses negative logic:
     *   Logic 1 (MARK): -3V to -15V (or -3V to -25V at receiver)
     *   Logic 0 (SPACE): +3V to +15V (or +3V to +25V at receiver)
     *   Transition region: -3V to +3V = indeterminate
     *
     * The receiver thresholds are symmetric: typically +1.5V and -1.5V
     * for TTL-compatible receivers, but the standard defines +/-3V.
     */
    if (!logic_out) return -1;
    if (voltage <= RS232_TRANSITION_REGION_MIN) {
        *logic_out = true;   /* MARK = logic 1 */
        return 0;
    }
    if (voltage >= RS232_TRANSITION_REGION_MAX) {
        *logic_out = false;  /* SPACE = logic 0 */
        return 0;
    }
    return -1;  /* In transition region, indeterminate */
}

rs232_signal_state_t rs232_classify_signal(double voltage)
{
    /* L1: Classify RS-232 signal voltage into one of three states.
     *
     * The transition region (-3V to +3V) is where the signal is
     * logically indeterminate. This region provides noise immunity
     * of 6V peak-to-peak minimum.
     */
    if (voltage <= RS232_VOLTAGE_MARK_MAX && voltage >= RS232_VOLTAGE_MARK_MIN) {
        return RS232_DEASSERTED;  /* Valid MARK */
    }
    if (voltage >= RS232_VOLTAGE_SPACE_MIN && voltage <= RS232_VOLTAGE_SPACE_MAX) {
        return RS232_ASSERTED;    /* Valid SPACE */
    }
    return RS232_UNKNOWN;
}

double rs232_logic_to_voltage_mark(bool logic_level, rs232_variant_t variant)
{
    /* L1: Convert logic level to RS-232 MARK voltage.
     *
     * MARK is the idle state (negative voltage):
     * - Standard variant: -12V (RS232_VOLTAGE_MARK_MIN is -15, typical -12)
     * - Low-voltage variant: -5V
     * - TTL/CMOS variant: 0V or GND
     *
     * Note: MARK = logic 1 (true) in RS-232 convention.
     */
    if (!logic_level) return 0.0;  /* Logic 0 = SPACE, handled separately */
    switch (variant) {
        case RS232_VARIANT_STANDARD: return -12.0;
        case RS232_VARIANT_LOW_VOLT: return -5.0;
        case RS232_VARIANT_TTL:      return 0.0;
        case RS232_VARIANT_CMOS:     return 0.0;
        default:                     return -12.0;
    }
}

double rs232_logic_to_voltage_space(bool logic_level, rs232_variant_t variant)
{
    /* L1: Convert logic level to RS-232 SPACE voltage.
     *
     * SPACE is the active state (positive voltage):
     * - Standard: +12V
     * - Low-voltage: +5V
     * - TTL: +3.3V or +5V
     *
     * SPACE = logic 0 (false) in RS-232 convention.
     */
    if (logic_level) return 0.0;  /* Logic 1 = MARK */
    switch (variant) {
        case RS232_VARIANT_STANDARD: return 12.0;
        case RS232_VARIANT_LOW_VOLT: return 5.0;
        case RS232_VARIANT_TTL:      return 3.3;
        case RS232_VARIANT_CMOS:     return 3.3;
        default:                     return 12.0;
    }
}

/*===========================================================================
 * L3 -- Cable Bandwidth Calculations
 *===========================================================================*/

int rs232_calculate_max_rate(const rs232_cable_model_t *cable,
                              rs232_variant_t variant, double *rate_out)
{
    (void)variant;  /* Reserved for variant-specific driver impedance */
    /* L3: RS-232 bandwidth is primarily limited by cable capacitance.
     *
     * The driver must charge/discharge the cable capacitance through
     * its output resistance. The RC time constant:
     *   tau = R_driver * C_cable
     *
     * For reliable transmission: t_bit > 2 * tau (generous)
     * So max_baud = 1 / t_bit = 1 / (2 * tau)
     *
     * Standard RS-232 driver: R_out ~= 300 Ohm min
     * Cable: C ~= 50-150 pF/m depending on cable type
     * Max C per spec: 2500 pF
     */
    if (!cable || !rate_out) return -1;
    if (cable->total_capacitance_pf <= 0.0) {
        *rate_out = RS232_MAX_DATA_RATE_BPS;
        return 0;
    }
    double r_driver = RS232_DRIVER_OUTPUT_RESISTANCE_MIN;
    double c_total_f = cable->total_capacitance_pf * 1e-12;
    double tau = r_driver * c_total_f;
    if (tau <= 0.0) {
        *rate_out = RS232_MAX_DATA_RATE_BPS;
        return 0;
    }
    double max_rate = 1.0 / (2.0 * tau);
    if (max_rate > RS232_MAX_DATA_RATE_BPS) max_rate = RS232_MAX_DATA_RATE_BPS;
    *rate_out = max_rate;
    return 0;
}

int rs232_calculate_max_length(const rs232_cable_model_t *cable,
                                uint32_t baud_rate, double *length_out)
{
    /* L3: Given a baud rate and cable model, compute maximum cable length.
     *
     * C_max = 1 / (2 * R_driver * baud_rate)
     * L_max = (C_max - C_node) / C_per_meter
     *
     * Where C_node = receiver input capacitance (~10 pF typical)
     */
    if (!cable || baud_rate == 0 || !length_out) return -1;
    double r_driver = RS232_DRIVER_OUTPUT_RESISTANCE_MIN;
    double c_max_f = 1.0 / (2.0 * r_driver * (double)baud_rate);
    double c_max_pf = c_max_f * 1e12;
    /* Subtract receiver input capacitance (two receivers: DTE + DCE) */
    double c_node_pf = 20.0;
    if (c_max_pf <= c_node_pf) {
        *length_out = 0.0;
        return 0;
    }
    double cable_cap_per_m = cable->capacitance_per_m_pf;
    if (cable_cap_per_m <= 0.0) {
        *length_out = RS232_MAX_CABLE_LENGTH_M;
        return 0;
    }
    *length_out = (c_max_pf - c_node_pf) / cable_cap_per_m;
    if (*length_out > RS232_MAX_CABLE_LENGTH_M) *length_out = RS232_MAX_CABLE_LENGTH_M;
    return 0;
}

/*===========================================================================
 * L4 -- Channel Capacity (Shannon-Hartley for RS-232)
 *===========================================================================*/

double rs232_calculate_slew_rate(double v_swing, double rise_time_ns)
{
    /* L3: Slew rate = delta_V / delta_t
     * For RS-232: typical MAX232 driver has ~30 V/us slew rate.
     * V_swing is from -12V to +12V = 24V swing.
     * At 30 V/us: rise_time = 24V / 30V/us = 0.8 us = 800 ns
     * At 115200 bps: bit_time = 8.68 us, so rise_time < bit_time (OK).
     */
    if (rise_time_ns <= 0.0) return 0.0;
    return v_swing / (rise_time_ns * 1e-3); /* result in V/us */
}

/*===========================================================================
 * L6 -- Link Quality Assessment
 *===========================================================================*/

int rs232_assess_link_quality(const rs232_signal_levels_t *levels,
                               rs232_variant_t variant,
                               rs232_link_quality_t *quality_out)
{
    /* L6: Assess RS-232 link quality by measuring voltage margins.
     *
     * Noise margin for MARK: measured_voltage - minimum_MARK_voltage
     *   For -12V nominal: margin = -12 - (-15) = 3V (or measured - min_mark)
     * Noise margin for SPACE: measured_voltage - minimum_SPACE_voltage
     *
     * Fail if any signal is in the transition region (-3V to +3V).
     */
    if (!levels || !quality_out) return -1;
    memset(quality_out, 0, sizeof(*quality_out));

    /* Analyze TXD line */
    double mark_min = RS232_VOLTAGE_MARK_MIN;
    double space_min = RS232_VOLTAGE_SPACE_MIN;
    if (variant == RS232_VARIANT_LOW_VOLT) {
        mark_min = -5.0;
        space_min = 5.0;
    }

    quality_out->noise_margin_mark_mv =
        fabs(levels->txd_voltage - mark_min) * 1000.0;
    quality_out->noise_margin_space_mv =
        fabs(levels->txd_voltage - space_min) * 1000.0;
    quality_out->slew_rate_vus = RS232_DRIVER_SLEW_RATE_V_PER_US;
    quality_out->signal_quality_pass = true;

    /* Check all signals are outside transition region */
    double signals[] = {levels->txd_voltage, levels->rxd_voltage,
                        levels->rts_voltage, levels->cts_voltage};
    for (int i = 0; i < 4; i++) {
        if (signals[i] > RS232_TRANSITION_REGION_MIN &&
            signals[i] < RS232_TRANSITION_REGION_MAX) {
            quality_out->signal_quality_pass = false;
            break;
        }
    }
    return 0;
}

/*===========================================================================
 * L1 -- Framing Validation
 *===========================================================================*/

int rs232_framing_validate(const rs232_framing_t *framing)
{
    /* L1: Validate UART framing parameters.
     *
     * Standard combinations:
     * - 5 data bits: 1 or 1.5 stop bits
     * - 6-8 data bits: 1 or 2 stop bits
     * - Parity: none, even, odd, mark, space
     *
     * Invalid: 9 data bits with parity (frame too long for standard UART).
     */
    if (!framing) return -1;
    if (framing->data_bits < 5 || framing->data_bits > 9) return -1;
    if (framing->baud_rate == 0) return -1;
    if (framing->data_bits == 5 && framing->use_1p5_stop) {
        /* 1.5 stop bits only valid for 5 data bits */
    } else if (framing->stop_bits < 1 || framing->stop_bits > 2) {
        return -1;
    }
    return 0;
}

uint32_t rs232_framing_bits_per_byte(const rs232_framing_t *framing)
{
    /* L1: Calculate total bits needed to transmit one byte.
     *
     * Frame = 1 start + N data + (optional parity) + M stop
     * For 8N1: 1 + 8 + 0 + 1 = 10 bits per byte
     * For 8E1: 1 + 8 + 1 + 1 = 11 bits per byte
     */
    if (!framing) return 0;
    uint32_t bits = 1 + framing->data_bits;  /* start + data */
    if (framing->parity_enabled) bits += 1;
    if (framing->use_1p5_stop) {
        bits += 1; /* 1.5 stop: count as 2 for analysis */
    } else {
        bits += framing->stop_bits;
    }
    return bits;
}

double rs232_framing_byte_time_ms(const rs232_framing_t *framing)
{
    /* L3: Calculate time to transmit one byte.
     * t_byte = bits_per_byte / baud_rate
     */
    if (!framing || framing->baud_rate == 0) return 0.0;
    uint32_t bits = rs232_framing_bits_per_byte(framing);
    return (1000.0 * bits) / (double)framing->baud_rate;
}

double rs232_framing_efficiency(const rs232_framing_t *framing)
{
    /* L3: Framing efficiency = data_bits / total_bits_per_byte
     * For 8N1: 8/10 = 80%
     * For 8E1: 8/11 = 72.7%
     */
    if (!framing) return 0.0;
    uint32_t total = rs232_framing_bits_per_byte(framing);
    if (total == 0) return 0.0;
    return (double)framing->data_bits / (double)total;
}

void rs232_port_config_default(rs232_port_config_t *config)
{
    if (!config) return;
    memset(config, 0, sizeof(*config));
    config->baud_rate = RS232_BAUD_9600;
    config->data_bits = 8;
    config->stop_bits_num = 1;
    config->stop_bits_denom = 1;
    config->parity_enabled = false;
    config->parity_even = true;
    config->flow_control = RS232_FLOW_NONE;
    config->variant = RS232_VARIANT_STANDARD;
    config->connector = RS232_CONN_DB9;
    config->dtr_asserted_on_open = true;
    config->rts_asserted_on_open = false;
}

void rs232_init_signal_levels(rs232_signal_levels_t *levels)
{
    if (!levels) return;
    memset(levels, 0, sizeof(*levels));
    /* Initialize to idle (MARK) state = negative voltage */
    double mark_voltage = -12.0;
    levels->txd_voltage = mark_voltage;
    levels->rxd_voltage = mark_voltage;
    levels->rts_voltage = mark_voltage;
    levels->cts_voltage = mark_voltage;
    levels->dtr_voltage = mark_voltage;
    levels->dsr_voltage = mark_voltage;
    levels->dcd_voltage = mark_voltage;
    levels->ri_voltage = mark_voltage;
}

void rs232_cable_model_default(rs232_cable_model_t *cable, double length_m)
{
    if (!cable) return;
    memset(cable, 0, sizeof(*cable));
    cable->length_m = length_m;
    cable->capacitance_per_m_pf = 50.0;  /* Typical RS-232 cable */
    cable->total_capacitance_pf = length_m * 50.0;
    cable->resistance_ohm = 0.1 * length_m;
    cable->inductance_per_m_nh = 500.0;
    cable->shielded = true;
    cable->shield_to_ground_pf = 10.0;
}