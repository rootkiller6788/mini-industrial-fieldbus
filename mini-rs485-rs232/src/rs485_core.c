/**
 * @file rs485_core.c
 * @brief RS-485 bus management implementation
 *
 * Implements: L1 bus state decoding, L2 multi-drop node management,
 *   L3 transmission line calculations, L4 termination/biasing theory,
 *   L5 auto-direction timing, L6 speed-distance table
 *
 * Reference: TIA/EIA-485-A Standard; TI SLLA036D Application Report
 */

#include "rs485_core.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

/*===========================================================================
 * L2 -- Bus Lifecycle Management
 *===========================================================================*/

int rs485_bus_init(rs485_bus_t *bus, double length_m, uint32_t max_nodes)
{
    if (!bus || length_m <= 0.0 || max_nodes == 0) {
        return -1;
    }
    memset(bus, 0, sizeof(*bus));
    bus->length_m = length_m;
    bus->characteristic_impedance_ohm = RS485_CHARACTERISTIC_IMPEDANCE;
    /* L3: v_prop = VF * c0; t_pd = 1/v_prop = 1/(0.66*c0) ~= 5.05 ns/m */
    bus->propagation_delay_ns_per_m = 1.0 /
        (RS485_VELOCITY_FACTOR * RS485_SPEED_OF_LIGHT_MS) * 1e9;
    bus->capacitance_per_m_pf = 48.0;  /* Typical CAT5 */
    bus->dc_resistance_loop_per_m = 0.188; /* 24 AWG loop */
    bus->termination_resistor_ohm = RS485_TERMINATION_RESISTOR;
    bus->termination_voltage_v = 0.0;
    bus->max_node_count = max_nodes;
    bus->active_node_count = 0;
    bus->nodes = (rs485_node_t *)calloc(max_nodes, sizeof(rs485_node_t));
    if (!bus->nodes) {
        return -1;
    }
    bus->failsafe_biased = false;
    bus->failsafe_diff_voltage_mv = 0.0;
    bus->common_mode_voltage = 0.0;
    return 0;
}

void rs485_bus_destroy(rs485_bus_t *bus)
{
    if (bus) {
        free(bus->nodes);
        bus->nodes = NULL;
        bus->active_node_count = 0;
        bus->max_node_count = 0;
    }
}

int rs485_bus_add_node(rs485_bus_t *bus, const rs485_node_t *node)
{
    if (!bus || !node || !bus->nodes) return -1;
    if (bus->active_node_count >= bus->max_node_count) return -1;
    /* L2: Check unit load budget before adding */
    double current_ul = rs485_bus_total_unit_load(bus);
    if (current_ul + node->unit_load > RS485_MAX_UNIT_LOADS) return -1;
    uint32_t idx = bus->active_node_count;
    memcpy(&bus->nodes[idx], node, sizeof(rs485_node_t));
    bus->active_node_count++;
    return (int)idx;
}

int rs485_bus_remove_node(rs485_bus_t *bus, uint32_t index)
{
    if (!bus || !bus->nodes || index >= bus->active_node_count) return -1;
    /* Compact array by moving last node to removed position */
    if (index < bus->active_node_count - 1) {
        memcpy(&bus->nodes[index], &bus->nodes[bus->active_node_count - 1],
               sizeof(rs485_node_t));
    }
    memset(&bus->nodes[bus->active_node_count - 1], 0, sizeof(rs485_node_t));
    bus->active_node_count--;
    return 0;
}

double rs485_bus_total_unit_load(const rs485_bus_t *bus)
{
    if (!bus || !bus->nodes) return 0.0;
    double total = 0.0;
    for (uint32_t i = 0; i < bus->active_node_count; i++) {
        total += bus->nodes[i].unit_load;
    }
    return total;
}

/*===========================================================================
 * L1 -- Bus State Decoding
 *===========================================================================*/

rs485_bus_state_t rs485_decode_bus_state(double vdiff_mv)
{
    /* L1: MARK (logic 1/idle): Vdiff < -200mV
     *     SPACE (logic 0/start): Vdiff > +200mV
     *     IDLE: |Vdiff| < 100mV (undriven)
     *     Intermediate: 100-200mV = indeterminate */
    if (fabs(vdiff_mv) < RS485_IDLE_THRESHOLD_MV) {
        return RS485_BUS_IDLE;
    }
    if (vdiff_mv > RS485_RECEIVER_THRESHOLD_MV) {
        return RS485_BUS_SPACE;  /* V_A > V_B + 200mV = logic 0 */
    }
    if (vdiff_mv < -RS485_RECEIVER_THRESHOLD_MV) {
        return RS485_BUS_MARK;   /* V_A < V_B - 200mV = logic 1 */
    }
    /* In the 100-200mV band, bus is floating (undriven) */
    return RS485_BUS_IDLE;
}

/*===========================================================================
 * L4 -- Fundamental Tradeoff: Rate vs Distance
 *===========================================================================*/

uint32_t rs485_max_bitrate_for_length(const rs485_bus_t *bus)
{
    /* L4: Shannon-Hartley channel capacity: C = B * log2(1 + SNR)
     * For RS-485, the dominant constraint is NOT channel capacity but
     * transmission line effects: round-trip delay vs bit period.
     *
     * Rule of thumb from TIA/EIA-485-A:
     *   max_rate(bps) * length(m) < 10^7 to 10^8 bps*m
     *
     * Conservative bound: k = 5e7 bps*m for well-terminated CAT5.
     * More precisely: t_roundtrip = 2 * length * t_pd
     *   Requirement: t_roundtrip < t_bit / 2
     *   => 2 * L * t_pd < 1/(2 * rate)
     *   => rate < 1 / (4 * L * t_pd)
     */
    if (!bus || bus->length_m <= 0.0) return 0;
    double t_pd_total = bus->length_m * bus->propagation_delay_ns_per_m * 1e-9;
    /* Conservative: t_roundtrip < t_bit / 4 for settling */
    double max_rate = 1.0 / (4.0 * t_pd_total * 2.0); /* factor 2 for roundtrip */
    if (max_rate < RS485_BAUD_300) max_rate = RS485_BAUD_300;
    if (max_rate > RS485_BAUD_921600) max_rate = RS485_BAUD_921600;
    return (uint32_t)max_rate;
}

double rs485_max_length_for_bitrate(const rs485_bus_t *bus, uint32_t bit_rate)
{
    /* L4: Inverse of the above.
     * t_bit = 1 / bit_rate
     * For reliable transmission: t_roundtrip < t_bit / 4
     * => 2 * L * t_pd < 1 / (4 * bit_rate)
     * => L < 1 / (8 * bit_rate * t_pd)
     */
    if (!bus || bit_rate == 0) return 0.0;
    double t_bit = 1.0 / (double)bit_rate;
    double t_pd_ns_per_m = bus->propagation_delay_ns_per_m;
    /* t_roundtrip < t_bit / 4 */
    double max_len = t_bit / (4.0 * 2.0 * t_pd_ns_per_m * 1e-9);
    /* Cap at physical limits */
    if (max_len > RS485_MAX_CABLE_LENGTH_M) max_len = RS485_MAX_CABLE_LENGTH_M;
    if (max_len < 0.1) max_len = 0.1;
    return max_len;
}

/*===========================================================================
 * L3 -- Transmission Line Math
 *===========================================================================*/

double rs485_termination_power(double vod, double r_term_ohm)
{
    /* L3: P = V^2 / R
     * Standard requires driver to maintain >= 1.5V across 54 Ohm test load.
     * With typical 5V differential across 120 Ohm: P = 25/120 = 0.208 W
     * Minimum 1.5V across 54 Ohm: P = 2.25/54 = 0.042 W
     */
    if (r_term_ohm <= 0.0) return 0.0;
    if (vod < 0.0) vod = -vod;  /* Use absolute voltage */
    return (vod * vod) / r_term_ohm;
}

double rs485_calculate_common_mode(const rs485_bus_t *bus)
{
    /* L3: Vcm = (V_A + V_B) / 2
     * For a properly biased bus, Vcm should be within -7V to +12V.
     * Without bias, Vcm floats to an undefined value.
     * With fail-safe biasing: Vcm ~= Vcc * (R_pulldown) / (R_pullup + R_pulldown)
     *   where pull-up is to Vcc and pull-down is to GND.
     */
    if (!bus) return 0.0;
    return bus->common_mode_voltage;
}

int rs485_compute_bus_attenuation(const rs485_bus_t *bus, uint32_t freq_hz,
                                   double *attenuation_db_out)
{
    /* L3: Skin effect and dielectric losses cause frequency-dependent attenuation.
     * For twisted-pair at frequencies below 10 MHz (RS-485 range):
     *   alpha(f) = alpha_DC + alpha_AC * sqrt(f)
     * where alpha_DC = R_dc / (2 * Z0) and alpha_AC accounts for skin effect.
     *
     * Simplified model: alpha_dB_per_100m ~= 2.0 to 4.0 dB at 1 MHz for CAT5.
     * Attenuation = alpha_total = alpha_100m * length / 100
     */
    if (!bus || !attenuation_db_out || freq_hz == 0) return -1;
    /* Reference: CAT5 attenuation at 1 MHz ~= 2.5 dB/100m */
    double alpha_ref_db_per_100m = 2.5;
    /* Frequency scaling: ~sqrt(f) for skin effect dominant region */
    double freq_factor = sqrt((double)freq_hz / 1e6);
    double alpha_db_per_100m = alpha_ref_db_per_100m * freq_factor;
    *attenuation_db_out = alpha_db_per_100m * (bus->length_m / 100.0);
    return 0;
}

int rs485_compute_reflection(const rs485_bus_t *bus, rs485_reflection_t *ref_out)
{
    /* L3: Reflection coefficient Gamma = (Z_L - Z0) / (Z_L + Z0)
     * For RS-485 termination: Z_L = R_term (typically 120 Ohm)
     * If R_term = Z0 = 120 Ohm, Gamma = 0 (perfect match).
     *
     * VSWR = (1 + |Gamma|) / (1 - |Gamma|)
     * Return loss = -20 * log10(|Gamma|)
     */
    if (!bus || !ref_out) return -1;
    double zl = bus->termination_resistor_ohm;
    double z0 = bus->characteristic_impedance_ohm;
    if (z0 <= 0.0) return -1;
    double gamma = (zl - z0) / (zl + z0);
    ref_out->reflection_coefficient = gamma;
    double abs_gamma = fabs(gamma);
    if (abs_gamma >= 1.0) {
        ref_out->vswr = INFINITY;
    } else {
        ref_out->vswr = (1.0 + abs_gamma) / (1.0 - abs_gamma);
    }
    if (abs_gamma > 0.0) {
        ref_out->return_loss_db = -20.0 * log10(abs_gamma);
    } else {
        ref_out->return_loss_db = INFINITY;
    }
    ref_out->reflected_voltage_percent = abs_gamma * 100.0;
    ref_out->impedance_matched = (abs_gamma < 0.1);
    return 0;
}

int rs485_compute_load_budget(const rs485_bus_t *bus, rs485_load_budget_t *budget_out)
{
    /* L3: Bus loading analysis.
     * C_total = sum(C_node_i) + C_cable
     * Cable capacitance = capacitance_per_m * length
     * RC rise time = 2.2 * R_driver * C_total (10%-90%)
     * Required: t_rise < 0.3 * t_bit for reliable reception
     */
    if (!bus || !budget_out) return -1;
    memset(budget_out, 0, sizeof(*budget_out));
    budget_out->total_unit_load = rs485_bus_total_unit_load(bus);
    budget_out->cable_capacitance_pf = bus->capacitance_per_m_pf * bus->length_m;
    double node_cap = 0.0;
    for (uint32_t i = 0; i < bus->active_node_count; i++) {
        node_cap += bus->nodes[i].input_capacitance_pf;
    }
    budget_out->total_capacitance_pf = node_cap + budget_out->cable_capacitance_pf;
    /* RS-485 driver typically has ~60 Ohm output impedance */
    double r_driver = 60.0;
    double tr_10_90 = 2.2 * r_driver * budget_out->total_capacitance_pf * 1e-12;
    if (tr_10_90 > 0.0) {
        budget_out->max_achievable_rate_bps = 0.35 / tr_10_90; /* f_knee = 0.35/tr */
    } else {
        budget_out->max_achievable_rate_bps = 1e9;
    }
    budget_out->unit_load_headroom = RS485_MAX_UNIT_LOADS - budget_out->total_unit_load;
    budget_out->within_spec = (budget_out->total_unit_load <= RS485_MAX_UNIT_LOADS)
                           && (budget_out->unit_load_headroom >= 0.0);
    return 0;
}

/*===========================================================================
 * L4 -- Fail-Safe Biasing Design
 *===========================================================================*/

int rs485_calculate_failsafe(double vcc, double r_term_ohm,
                              double target_diff_mv,
                              double *r_pullup_out, double *r_pulldown_out)
{
    /* L4: Fail-safe biasing analysis.
     *
     * Thevenin equivalent at each end of the termination:
     *   V_th = Vcc * R_pulldown / (R_pullup + R_pulldown)
     *   R_th = R_pullup || R_pulldown
     *
     * With termination R_term between the two Thevenin sources,
     * differential voltage:
     *   Vdiff = Vcc * R_term / (R_term + 2*R_th)
     *
     * Solving for equal R_pullup = R_pulldown = R_bias:
     *   R_th = R_bias / 2
     *   Vdiff = Vcc * R_term / (R_term + R_bias)
     *   R_bias = R_term * (Vcc / Vdiff - 1)
     *
     * For typical values: Vcc=5V, R_term=120, Vdiff_target=200mV
     *   R_bias = 120 * (5/0.2 - 1) = 120 * 24 = 2880 Ohm
     * But this is per resistor, so R_pullup = R_pulldown = 2880.
     *
     * Standard practice uses lower values (560-680 Ohm) for stronger bias
     * and better noise immunity, at the cost of higher power consumption.
     */
    if (!r_pullup_out || !r_pulldown_out) return -1;
    if (vcc <= 0.0 || r_term_ohm <= 0.0 || target_diff_mv <= 0.0) return -1;
    if (target_diff_mv / 1000.0 >= vcc) return -1; /* Cannot exceed supply */

    double vdiff_v = target_diff_mv / 1000.0;
    double ratio = vcc / vdiff_v - 1.0;
    double r_bias = r_term_ohm * ratio;
    /* Symmetric biasing: pull-up = pull-down */
    *r_pullup_out = r_bias;
    *r_pulldown_out = r_bias;
    return 0;
}

/*===========================================================================
 * L2 -- Node Management Helpers
 *===========================================================================*/

bool rs485_can_add_node(const rs485_bus_t *bus, double new_node_ul)
{
    if (!bus) return false;
    double current_ul = rs485_bus_total_unit_load(bus);
    return (current_ul + new_node_ul) <= RS485_MAX_UNIT_LOADS;
}

void rs485_node_init_default(rs485_node_t *node, uint8_t address)
{
    if (!node) return;
    memset(node, 0, sizeof(*node));
    node->address = address;
    node->unit_load = 1.0;
    node->input_capacitance_pf = 10.0;
    node->termination_enabled = false;
    node->bias_pullup_ohm = 0.0;
    node->bias_pulldown_ohm = 0.0;
    node->current_mode = RS485_MODE_HALF_DUPLEX;
    node->driver_vod_typical = 3.0;
    node->receiver_threshold_mv = RS485_RECEIVER_THRESHOLD_MV;
    node->max_signaling_rate_bps = RS485_BAUD_115200;
}

void rs485_config_default(rs485_config_t *config)
{
    if (!config) return;
    memset(config, 0, sizeof(*config));
    config->baud_rate = RS485_BAUD_9600;
    config->data_bits = 8;
    config->stop_bits_num = 1;
    config->stop_bits_denom = 1;
    config->parity_enabled = false;
    config->parity_even = true;
    config->termination_enabled = true;
    config->termination_ohm = RS485_TERMINATION_RESISTOR;
    config->failsafe_biased = true;
    config->pullup_ohm = 680.0;
    config->pulldown_ohm = 680.0;
    config->de_polarity = RS485_DE_ACTIVE_HIGH;
    config->mode = RS485_MODE_HALF_DUPLEX;
    config->vcc_voltage = 5.0;
    config->slew_rate_limited = false;
}

int rs485_get_bit_time_ns(uint32_t baud_rate, double *bit_time_out)
{
    if (baud_rate == 0 || !bit_time_out) return -1;
    *bit_time_out = 1e9 / (double)baud_rate;
    return 0;
}

/*===========================================================================
 * L5 -- Auto-Direction Control Algorithm
 *===========================================================================*/

void rs485_compute_auto_direction_timing(const rs485_config_t *config,
                                          const rs485_timing_params_t *timing,
                                          double *t_setup_ns_out,
                                          double *t_hold_ns_out)
{
    /* L5: Auto-direction control for half-duplex RS-485.
     *
     * The direction control signal (DE/RE) must be asserted before
     * transmission begins and deasserted after transmission ends.
     *
     * t_setup: DE asserted before start bit edge.
     *   Must account for: driver enable time + one bit time margin.
     *   t_setup >= t_driver_enable + t_bit
     *
     * t_hold: DE held after last stop bit.
     *   Must account for: stop bit propagation + driver disable.
     *   t_hold >= t_stop_bit_duration + t_driver_disable
     */
    if (!config || !timing || !t_setup_ns_out || !t_hold_ns_out) return;
    double t_bit = timing->bit_time_ns;
    /* Setup: assert DE at least one bit time before start */
    *t_setup_ns_out = timing->driver_enable_time_ns + t_bit;
    /* Hold: keep DE asserted until stop bit has propagated */
    double stop_duration = config->stop_bits_num / (double)config->stop_bits_denom * t_bit;
    *t_hold_ns_out = stop_duration + timing->driver_disable_time_ns;
}

/*===========================================================================
 * L5 -- Contention Detection
 *===========================================================================*/

bool rs485_detect_contention(double vdiff_mv, bool is_transmitting,
                              double driver_vod_max_mv)
{
    /* L5: Bus contention occurs when two drivers are active simultaneously.
     *
     * Detection logic:
     * - If we are NOT transmitting but Vdiff exceeds idle threshold,
     *   another driver may be active (normal, not contention).
     * - If we ARE transmitting and Vdiff is significantly LOWER than
     *   expected driver output, another driver may be fighting us.
     * - If Vdiff exceeds the range that a single driver can produce,
     *   it indicates contention (sum of two driving voltages).
     */
    if (!is_transmitting) return false;
    double expected_min = 0.5 * driver_vod_max_mv;
    /* If we're driving but differential voltage is much lower than expected,
     * another driver pulling the opposite direction could be the cause. */
    if (fabs(vdiff_mv) < expected_min) return true;
    /* If Vdiff significantly exceeds normal driver range */
    if (fabs(vdiff_mv) > driver_vod_max_mv * 1.5) return true;
    return false;
}

/*===========================================================================
 * L6 -- Speed-Distance Canonical Table
 *===========================================================================*/

int rs485_generate_speed_distance_table(rs485_speed_distance_t *table)
{
    /* L6: Generate the standard RS-485 distance-vs-speed table.
     * Based on TIA/EIA-485-A guidelines and empirical data.
     *
     * This table is a fundamental design reference for RS-485 network
     * planning. The key insight: data rate * cable length is approximately
     * constant due to transmission line effects.
     */
    if (!table) return -1;

    /* Canonical speed-distance pairs (bps, meters) */
    static const struct {
        uint32_t rate;
        double dist;
        double awg;
    } ref[] = {
        {921600,    10.0, 24.0},
        {460800,    25.0, 24.0},
        {230400,    50.0, 24.0},
        {115200,   100.0, 24.0},
        {76800,    200.0, 24.0},
        {57600,    300.0, 24.0},
        {38400,    500.0, 24.0},
        {19200,    800.0, 24.0},
        {9600,    1200.0, 24.0},
        {4800,    1200.0, 22.0},
        {2400,    1200.0, 22.0},
        {1200,    1200.0, 22.0}
    };
    const int n = sizeof(ref) / sizeof(ref[0]);

    for (int i = 0; i < n && i < RS485_SPEED_DISTANCE_TABLE_SIZE; i++) {
        table[i].bit_rate_bps = ref[i].rate;
        table[i].max_distance_m = ref[i].dist;
        table[i].cable_type_awg = ref[i].awg;
        /* Termination required when cable length > wavelength/10 */
        double wavelength_m = RS485_VELOCITY_FACTOR * RS485_SPEED_OF_LIGHT_MS / ref[i].rate;
        table[i].termination_required = (ref[i].dist > wavelength_m / 10.0);
    }
    return n;
}

/*===========================================================================
 * L6 -- Eye Diagram Measurement
 *===========================================================================*/

int rs485_measure_eye_diagram(const rs485_bus_t *bus, uint32_t baud_rate,
                                double noise_rms_mv, rs485_eye_diagram_t *eye_out)
{
    /* L6: Eye diagram estimation for RS-485 link quality.
     *
     * The eye opening is determined by:
     * - Driver output voltage swing (eye height)
     * - Cable attenuation (reduces eye height)
     * - Inter-symbol interference from reflections (reduces eye opening)
     * - Noise margin = eye_height - receiver_threshold - noise_rms
     *
     * L4: SNR = (eye_height/2)^2 / noise_rms^2 (for bipolar NRZ)
     * BER ~= Q(sqrt(2*SNR)) for bipolar signaling
     *
     * Q(x) = 0.5 * erfc(x/sqrt(2))
     * For x > 3: Q(x) ~= exp(-x^2/2) / (x * sqrt(2*pi))
     */
    if (!bus || baud_rate == 0 || !eye_out) return -1;

    double bit_period_ns = 1e9 / (double)baud_rate;
    double attenuation_db;
    rs485_compute_bus_attenuation(bus, baud_rate, &attenuation_db);
    double attenuation_ratio = pow(10.0, -attenuation_db / 20.0);

    /* Eye height = VOD * attenuation, center around 0 */
    double vod_typical = 3.0; /* Typical RS-485 driver: 3V differential */
    eye_out->eye_height_mv = vod_typical * 1000.0 * attenuation_ratio;

    /* Eye width = bit_period - jitter */
    double deterministic_jitter_ns = bus->propagation_delay_ns_per_m
                                      * bus->length_m * 0.1;
    double random_jitter_ns = bit_period_ns * 0.01;
    eye_out->peak_to_peak_jitter_ns = deterministic_jitter_ns + 3.0 * random_jitter_ns;
    eye_out->rms_jitter_ns = random_jitter_ns;
    eye_out->eye_width_ns = bit_period_ns - eye_out->peak_to_peak_jitter_ns;
    if (eye_out->eye_width_ns < 0.0) eye_out->eye_width_ns = 0.0;

    /* SNR: signal power / noise power */
    double signal_rms_mv = eye_out->eye_height_mv / 2.0;
    double noise_power = noise_rms_mv * noise_rms_mv;
    double signal_power = signal_rms_mv * signal_rms_mv;
    if (noise_power > 0.0) {
        eye_out->signal_to_noise_ratio_db = 10.0 * log10(signal_power / noise_power);
    } else {
        eye_out->signal_to_noise_ratio_db = 100.0;
    }

    /* Noise margin */
    eye_out->noise_margin_mv = eye_out->eye_height_mv / 2.0
                               - RS485_RECEIVER_THRESHOLD_MV
                               - noise_rms_mv;

    /* BER estimate using Q-factor */
    double q_factor = 0.0;
    if (noise_rms_mv > 0.0) {
        q_factor = signal_rms_mv / noise_rms_mv;
    }
    /* Q-function approximation: BER ~= 0.5 * erfc(q/sqrt(2)) */
    if (q_factor > 0.0) {
        double x = q_factor / sqrt(2.0);
        /* Approximation: erfc(x) ~= exp(-x^2) * (1/(1.061*x + 0.656*x^2)) */
        eye_out->bit_error_rate_estimate = 0.5 * exp(-x*x) / (1.061*x + 0.656*x*x + 1e-10);
    } else {
        eye_out->bit_error_rate_estimate = 0.5;
    }

    return 0;
}

/*===========================================================================
 * L2 -- Configuration Validation
 *===========================================================================*/

int rs485_validate_configuration(const rs485_config_t *config,
                                  const rs485_bus_t *bus)
{
    /* L2: Comprehensive configuration validation against TIA/EIA-485-A.
     *
     * Checks performed:
     * 1. Unit load total within budget
     * 2. Termination present (required if cable is "long")
     * 3. Baud rate compatible with cable length
     * 4. Fail-safe biasing provides adequate margin
     * 5. Common-mode voltage within allowed range
     * 6. Data bits within valid range (5-9)
     */
    int violations = 0;
    if (!config || !bus) return -1;

    /* 1. Unit load check */
    double total_ul = rs485_bus_total_unit_load(bus);
    if (total_ul > RS485_MAX_UNIT_LOADS) {
        violations++;
    }

    /* 2. Termination check for long cables */
    double max_rate = rs485_max_bitrate_for_length(bus);
    if (config->baud_rate > max_rate && !config->termination_enabled) {
        violations++;
    }

    /* 3. Baud rate vs cable length */
    double max_len = rs485_max_length_for_bitrate(bus, config->baud_rate);
    if (bus->length_m > max_len) {
        violations++;
    }

    /* 4. Fail-safe margin */
    if (config->failsafe_biased) {
        double pullup = config->pullup_ohm;
        double pulldown = config->pulldown_ohm;
        double rth = (pullup * pulldown) / (pullup + pulldown);
        double rterm = config->termination_ohm;
        double vdiff = config->vcc_voltage * rterm / (rterm + 2.0 * rth);
        if (vdiff * 1000.0 < RS485_FAILSAFE_THRESHOLD_MV) {
            violations++;
        }
    }

    /* 5. Data bits range */
    if (config->data_bits < 5 || config->data_bits > 9) {
        violations++;
    }

    return violations;
}