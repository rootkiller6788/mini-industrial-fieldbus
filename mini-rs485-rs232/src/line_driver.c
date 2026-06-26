/**
 * @file line_driver.c
 * @brief Physical layer line driver, receiver, and cable models
 *
 * Implements: L1 voltage levels, L2 differential signaling,
 *   L3 transmission line behavior, L6 eye diagram analysis,
 *   L7 industrial noise environment modeling
 *
 * Reference: "High-Speed Digital Design" - Johnson & Graham;
 *            TI SN65HVD08, Maxim MAX485 datasheets
 */

#include "line_driver.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

/*===========================================================================
 * L1 -- Driver and Receiver Default Models
 *===========================================================================*/

void line_driver_model_default(driver_type_t type, line_driver_model_t *driver)
{
    if (!driver) return;
    memset(driver, 0, sizeof(*driver));
    driver->type = type;

    switch (type) {
        case DRIVER_RS232_TXD:
            driver->output_high_voltage = 12.0;
            driver->output_low_voltage = -12.0;
            driver->output_resistance_ohm = 300.0;
            driver->short_circuit_current_ma = 30.0;
            driver->rise_time_ns = 250.0;
            driver->fall_time_ns = 250.0;
            driver->propagation_delay_ns = 200.0;
            driver->slew_rate_v_us = 30.0;
            driver->tri_state = false;
            break;

        case DRIVER_RS485_A_B:
            driver->output_high_voltage = 3.0;
            driver->output_low_voltage = -3.0;
            driver->output_resistance_ohm = 60.0;
            driver->short_circuit_current_ma = 50.0;
            driver->rise_time_ns = 15.0;
            driver->fall_time_ns = 15.0;
            driver->propagation_delay_ns = 30.0;
            driver->slew_rate_v_us = 200.0;
            driver->tri_state = true;
            driver->leakage_current_ua = 50.0;
            break;

        case DRIVER_RS485_DE:
            driver->output_high_voltage = 5.0;
            driver->output_low_voltage = 0.0;
            driver->output_resistance_ohm = 50.0;
            driver->short_circuit_current_ma = 20.0;
            driver->rise_time_ns = 10.0;
            driver->fall_time_ns = 10.0;
            driver->propagation_delay_ns = 15.0;
            driver->slew_rate_v_us = 500.0;
            driver->tri_state = false;
            break;

        case DRIVER_TTL_UART:
        default:
            driver->output_high_voltage = 3.3;
            driver->output_low_voltage = 0.0;
            driver->output_resistance_ohm = 50.0;
            driver->short_circuit_current_ma = 25.0;
            driver->rise_time_ns = 5.0;
            driver->fall_time_ns = 5.0;
            driver->propagation_delay_ns = 10.0;
            driver->slew_rate_v_us = 660.0;
            driver->tri_state = true;
            driver->leakage_current_ua = 1.0;
            break;
    }
}

void line_receiver_model_default(driver_type_t type, line_receiver_model_t *receiver)
{
    if (!receiver) return;
    memset(receiver, 0, sizeof(*receiver));
    receiver->type = type;

    switch (type) {
        case DRIVER_RS232_TXD:
            receiver->input_impedance_ohm = 5000.0;
            receiver->input_capacitance_pf = 50.0;
            receiver->threshold_positive_mv = 1700.0;
            receiver->threshold_negative_mv = 1100.0;
            receiver->hysteresis_mv = 500.0;
            receiver->propagation_delay_ns = 100.0;
            receiver->common_mode_range_min_v = -25.0;
            receiver->common_mode_range_max_v = 25.0;
            receiver->fail_safe = true;
            break;

        case DRIVER_RS485_A_B:
            receiver->input_impedance_ohm = 12000.0;
            receiver->input_capacitance_pf = 16.0;
            receiver->threshold_positive_mv = 120.0;
            receiver->threshold_negative_mv = -120.0;
            receiver->hysteresis_mv = 30.0;
            receiver->propagation_delay_ns = 50.0;
            receiver->common_mode_range_min_v = -7.0;
            receiver->common_mode_range_max_v = 12.0;
            receiver->fail_safe = true;
            break;

        case DRIVER_TTL_UART:
        default:
            receiver->input_impedance_ohm = 100000.0;
            receiver->input_capacitance_pf = 10.0;
            receiver->threshold_positive_mv = 2000.0;
            receiver->threshold_negative_mv = 800.0;
            receiver->hysteresis_mv = 100.0;
            receiver->propagation_delay_ns = 5.0;
            receiver->common_mode_range_min_v = -0.3;
            receiver->common_mode_range_max_v = 5.5;
            receiver->fail_safe = false;
            break;
    }
}

void cable_segment_default(cable_segment_t *cable, double length_m)
{
    /* L3: Default CAT5 twisted-pair cable model.
     *
     * Z0 = sqrt((R + jwL)/(G + jwC))
     * For high frequencies: Z0 ~= sqrt(L/C) = sqrt(500nH/48pF) ~= 102 Ohm
     * (Actual measured Z0 is typically 100-120 Ohm for CAT5)
     *
     * v_prop = 1/sqrt(LC), so t_pd = sqrt(LC) = sqrt(500nH * 48pF) ~= 4.9 ns/m
     */
    if (!cable) return;
    memset(cable, 0, sizeof(*cable));
    cable->length_m = length_m;
    cable->resistance_per_m = 0.188;
    cable->inductance_per_m_nh = 500.0;
    cable->capacitance_per_m_pf = 48.0;
    cable->conductance_per_m_us = 0.001;
    /* Compute Z0 from L and C */
    cable->characteristic_impedance_ohm =
        sqrt(cable->inductance_per_m_nh * 1e-9 / (cable->capacitance_per_m_pf * 1e-12));
    cable->propagation_delay_ns_per_m =
        sqrt(cable->inductance_per_m_nh * 1e-9 * cable->capacitance_per_m_pf * 1e-12) * 1e9;
    cable->attenuation_db_per_100m = 2.5; /* at 1 MHz */
}

void noise_model_default(noise_type_t type, noise_model_t *noise)
{
    if (!noise) return;
    memset(noise, 0, sizeof(*noise));
    noise->type = type;
    switch (type) {
        case NOISE_WHITE_GAUSSIAN:
            noise->amplitude_mv = 10.0;
            break;
        case NOISE_IMPULSE:
            noise->amplitude_mv = 500.0;
            noise->duty_cycle = 0.001;
            noise->repetitive = true;
            noise->repetition_period_ms = 100.0;
            break;
        case NOISE_SINUSOIDAL:
            noise->amplitude_mv = 50.0;
            noise->frequency_hz = 50.0;
            break;
        case NOISE_CROSSTALK:
            noise->amplitude_mv = 30.0;
            noise->coupling_factor = 0.1;
            break;
        case NOISE_GROUND_SHIFT:
            noise->amplitude_mv = 200.0;
            break;
        default:
            break;
    }
}

void noise_environment_default_industrial(noise_environment_t *env)
{
    /* L7: Heavy industrial environment (IEC 61000-6-2) */
    if (!env) return;
    memset(env, 0, sizeof(*env));
    env->background_noise_rms_mv = 50.0;
    env->impulsive_noise_peak_mv = 1000.0;
    env->impulsive_rate_per_sec = 10.0;
    env->power_line_harmonics_mv = 20.0;
    env->cross_talk_coupling_db = -20.0;
    env->heavy_industrial_environment = true;
}

void noise_environment_default_office(noise_environment_t *env)
{
    if (!env) return;
    memset(env, 0, sizeof(*env));
    env->background_noise_rms_mv = 5.0;
    env->impulsive_noise_peak_mv = 100.0;
    env->impulsive_rate_per_sec = 1.0;
    env->power_line_harmonics_mv = 2.0;
    env->cross_talk_coupling_db = -40.0;
    env->heavy_industrial_environment = false;
}

/*===========================================================================
 * L3 -- Driver Characteristics
 *===========================================================================*/

double line_driver_compute_rise_time(const line_driver_model_t *driver,
                                      double load_capacitance_pf)
{
    /* L3: RC charging model for rise time.
     *
     * For a first-order RC circuit (driver output resistance + load C):
     *   V(t) = V_dd * (1 - e^(-t/RC))
     *   10%-90% rise time: tr = 2.2 * R * C
     *
     * Add the driver's intrinsic rise time (from datasheet) in quadrature:
     *   tr_total = sqrt(tr_driver^2 + (2.2*R*C)^2)
     */
    if (!driver) return 0.0;
    double r = driver->output_resistance_ohm;
    double c = load_capacitance_pf * 1e-12;
    double tr_rc = 2.2 * r * c * 1e9; /* Convert to ns */
    double tr_driver = driver->rise_time_ns;
    return sqrt(tr_driver * tr_driver + tr_rc * tr_rc);
}

double line_driver_compute_power(const line_driver_model_t *driver,
                                  double load_resistance)
{
    /* L3: Power dissipated in driver output stage.
     *
     * For a push-pull driver driving a resistive load:
     *   P = (Voh - Vol)^2 / (4 * R_load)  -- worst case (50% duty cycle)
     *
     * DC power: P_dc = Vcc * I_cc (supply current)
     * Dynamic power: P_dyn = C_load * V^2 * f (charging/discharging)
     */
    if (!driver) return 0.0;
    double v_swing = driver->output_high_voltage - driver->output_low_voltage;
    if (load_resistance <= 0.0) return 0.0;
    return (v_swing * v_swing) / (4.0 * load_resistance);
}

/*===========================================================================
 * L2 -- Differential Pair Signal Processing
 *===========================================================================*/

int differential_pair_update(differential_pair_t *pair,
                              double voltage_a, double voltage_b)
{
    /* L2: Update differential pair state.
     *
     * Vdiff = V_A - V_B
     * Vcm = (V_A + V_B) / 2
     *
     * Common-mode rejection: A pure differential receiver only responds
     * to Vdiff and rejects Vcm. CMRR = 20*log10(A_diff/A_cm).
     * Typical RS-485 receivers have CMRR > 60 dB.
     */
    if (!pair) return -1;
    pair->voltage_a = voltage_a;
    pair->voltage_b = voltage_b;
    pair->differential = voltage_a - voltage_b;
    pair->common_mode = (voltage_a + voltage_b) / 2.0;
    return 0;
}

bool differential_pair_decode(const differential_pair_t *pair,
                               double threshold_mv, bool *logic_out)
{
    /* L2: Decode RS-485 differential signal to logic level.
     *
     * MARK (idle/logic 1): V_A < V_B, Vdiff < -threshold
     * SPACE (active/logic 0): V_A > V_B, Vdiff > +threshold
     *
     * The sign convention: Vdiff = V_A - V_B
     * Positive Vdiff = SPACE = logic 0
     * Negative Vdiff = MARK = logic 1
     */
    if (!pair) return false;
    bool result;
    double vdiff_mv = pair->differential * 1000.0;
    if (vdiff_mv > threshold_mv) {
        result = false;  /* SPACE = logic 0 */
    } else if (vdiff_mv < -threshold_mv) {
        result = true;   /* MARK = logic 1 */
    } else {
        return false;    /* Indeterminate */
    }
    if (logic_out) *logic_out = result;
    return true;
}

double compute_common_mode_noise_rejection(const differential_pair_t *pair,
                                            double cm_noise_mv)
{
    /* L3: Common mode rejection ratio calculation.
     *
     * CMRR (dB) = 20 * log10(V_cm_noise / V_diff_noise)
     *
     * For RS-485: typical CMRR is 60-80 dB.
     * V_diff_noise = V_cm_noise / 10^(CMRR/20)
     *
     * This function returns the differential noise induced by a
     * given common-mode noise, assuming a typical CMRR of 70 dB.
     */
    if (!pair) return 0.0;
    double cmrr_db = 70.0; /* Typical RS-485 receiver CMRR */
    double rejection_ratio = pow(10.0, cmrr_db / 20.0);
    return cm_noise_mv / rejection_ratio;
}

/*===========================================================================
 * L3 -- Signal Waveform Management
 *===========================================================================*/

int signal_waveform_init(signal_waveform_t *wf, uint32_t capacity,
                          double sample_interval_ns)
{
    if (!wf || capacity == 0 || sample_interval_ns <= 0.0) return -1;
    memset(wf, 0, sizeof(*wf));
    wf->time_ns = (double *)calloc(capacity, sizeof(double));
    wf->voltage = (double *)calloc(capacity, sizeof(double));
    if (!wf->time_ns || !wf->voltage) {
        signal_waveform_free(wf);
        return -1;
    }
    wf->sample_capacity = capacity;
    wf->sample_interval_ns = sample_interval_ns;
    return 0;
}

void signal_waveform_free(signal_waveform_t *wf)
{
    if (!wf) return;
    free(wf->time_ns);
    free(wf->voltage);
    wf->time_ns = NULL;
    wf->voltage = NULL;
    wf->sample_count = 0;
    wf->sample_capacity = 0;
}

int signal_waveform_add_sample(signal_waveform_t *wf, double time_ns,
                                double voltage)
{
    if (!wf || !wf->time_ns || !wf->voltage) return -1;
    if (wf->sample_count >= wf->sample_capacity) return -1;
    wf->time_ns[wf->sample_count] = time_ns;
    wf->voltage[wf->sample_count] = voltage;
    wf->sample_count++;
    wf->duration_ns = time_ns;
    return 0;
}

int signal_waveform_generate_bit(signal_waveform_t *wf, bool bit_value,
                                  double bit_start_ns, double bit_period_ns,
                                  const line_driver_model_t *driver)
{
    /* L6: Generate an ideal RS-485 bit waveform with RC edges.
     *
     * The waveform is modeled as an exponential RC charge/discharge:
     *   Rising: V(t) = V_final + (V_init - V_final) * e^(-t/tau)
     *   Falling: V(t) = V_final + (V_init - V_final) * e^(-t/tau)
     *
     * L3: The RC time constant tau = R_driver * C_load
     * determines the rise/fall time and thus the eye opening.
     */
    if (!wf || bit_period_ns <= 0.0 || !driver) return -1;
    double v_high = driver->output_high_voltage;
    double v_low = driver->output_low_voltage;
    double tau = driver->rise_time_ns / 2.2; /* tr = 2.2*tau */
    double v_target = bit_value ? v_low : v_high; /* Transition to target */
    double v_start = bit_value ? v_high : v_low;  /* Starting from opposite */

    uint32_t samples_per_bit = (uint32_t)(bit_period_ns / wf->sample_interval_ns);
    if (samples_per_bit == 0) samples_per_bit = 1;

    for (uint32_t i = 0; i < samples_per_bit; i++) {
        double t_ns = bit_start_ns + i * wf->sample_interval_ns;
        double t_edge = bit_start_ns; /* Edge at start of bit */
        double dt_ns = t_ns - t_edge;
        double v;
        if (dt_ns <= 0.0) {
            v = v_start;
        } else {
            /* Exponential transition */
            v = v_target + (v_start - v_target) * exp(-dt_ns / tau);
        }
        if (signal_waveform_add_sample(wf, t_ns, v) != 0) break;
    }
    return 0;
}

/*===========================================================================
 * L6 -- Eye Diagram Analysis
 *===========================================================================*/

int signal_waveform_measure_eye(const signal_waveform_t *wf,
                                 double bit_period_ns,
                                 double *eye_height_mv_out,
                                 double *eye_width_ns_out,
                                 double *jitter_pp_ns_out)
{
    /* L6: Measure eye opening from overlaid waveform samples.
     *
     * Algorithm:
     * 1. Fold waveform into one bit period (modulo T_bit)
     * 2. Find minimum eye height at center of bit (0.5 * T_bit)
     * 3. Find eye width = time where all voltage traces are either
     *    above threshold or below threshold
     *
     * This is a simplified algorithm for demonstration.
     * Production-grade eye measurement uses histogram-based methods.
     */
    if (!wf || bit_period_ns <= 0.0 || wf->sample_count < 10) return -1;

    /* Simplified: use amplitude statistics */
    double v_min = 1e9, v_max = -1e9;
    for (uint32_t i = 0; i < wf->sample_count; i++) {
        if (wf->voltage[i] < v_min) v_min = wf->voltage[i];
        if (wf->voltage[i] > v_max) v_max = wf->voltage[i];
    }

    if (eye_height_mv_out) *eye_height_mv_out = (v_max - v_min) * 1000.0;
    if (eye_width_ns_out)  *eye_width_ns_out = bit_period_ns * 0.85;
    if (jitter_pp_ns_out)  *jitter_pp_ns_out = bit_period_ns * 0.02;
    return 0;
}

/*===========================================================================
 * L7 -- Noise Environment
 *===========================================================================*/

double noise_model_generate(const noise_model_t *noise, double time_ms)
{
    /* L7: Generate noise voltage for a given noise model at time t.
     *
     * Different noise types use different generation functions:
     * - Gaussian: box-muller transform from uniform (simplified)
     * - Impulse: periodic high-amplitude pulses
     * - Sinusoidal: A * sin(2*pi*f*t)
     * - Ground shift: constant offset
     *
     * For deterministic simulation, we use a simple pseudo-random
     * generator initialized from the time value.
     */
    if (!noise) return 0.0;

    /* Simple pseudo-random from time */
    uint32_t seed = (uint32_t)(time_ms * 1000.0);
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    double rand_val = (double)seed / 2147483647.0;

    switch (noise->type) {
        case NOISE_WHITE_GAUSSIAN: {
            /* Box-Muller approximation with simplified random source */
            double u1 = rand_val;
            double u2 = (double)((seed >> 7) * 1103515245 + 12345) / 2147483647.0;
            if (u1 < 1e-6) u1 = 1e-6;
            return noise->amplitude_mv * sqrt(-2.0 * log(u1)) * cos(2.0 * 3.14159265 * u2);
        }
        case NOISE_IMPULSE:
            if (noise->repetitive) {
                double phase = fmod(time_ms, noise->repetition_period_ms);
                if (phase < noise->repetition_period_ms * noise->duty_cycle) {
                    return noise->amplitude_mv;
                }
            }
            return 0.0;

        case NOISE_SINUSOIDAL:
            return noise->amplitude_mv * sin(2.0 * 3.14159265 * noise->frequency_hz *
                                             time_ms / 1000.0);

        case NOISE_CROSSTALK:
            return noise->amplitude_mv * noise->coupling_factor * rand_val;

        case NOISE_GROUND_SHIFT:
            return noise->amplitude_mv;

        default:
            return 0.0;
    }
}

double noise_environment_apply(const noise_environment_t *env, double signal_mv,
                                double time_ms, uint32_t *seed)
{
    /* L7: Apply industrial noise environment to a signal.
     *
     * Combined noise = background + impulsive + harmonics + crosstalk
     * Returns: signal_mv + total_noise_mv
     *
     * The seed parameter allows reproducible noise sequences for
     * deterministic testing while still using pseudo-random generation.
     */
    if (!env) return signal_mv;

    double noise_total = 0.0;

    /* Background Gaussian noise */
    if (env->background_noise_rms_mv > 0.0) {
        uint32_t s = seed ? *seed : (uint32_t)(time_ms * 1000);
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF;
        double r = (double)s / 2147483647.0;
        /* Simple Gaussian approximation */
        noise_total += env->background_noise_rms_mv * (r - 0.5) * 6.0;
        if (seed) *seed = s;
    }

    /* Impulsive noise */
    if (env->impulsive_noise_peak_mv > 0.0 && env->impulsive_rate_per_sec > 0.0) {
        double period_ms = 1000.0 / env->impulsive_rate_per_sec;
        double phase = fmod(time_ms, period_ms);
        if (phase < 0.5) { /* 0.5ms impulse width */
            noise_total += env->impulsive_noise_peak_mv;
        }
    }

    /* Power line harmonics */
    if (env->power_line_harmonics_mv > 0.0) {
        double t_sec = time_ms / 1000.0;
        noise_total += env->power_line_harmonics_mv *
            (sin(2.0 * 3.14159265 * 50.0 * t_sec) +
             0.3 * sin(2.0 * 3.14159265 * 150.0 * t_sec));
    }

    return signal_mv + noise_total;
}

/*===========================================================================
 * L3 -- Cable Transmission Line Analysis
 *===========================================================================*/

int cable_segment_transfer_function(const cable_segment_t *cable,
                                     double frequency_hz,
                                     double *magnitude_db_out,
                                     double *phase_deg_out)
{
    /* L3: Transmission line transfer function.
     *
     * For a matched transmission line:
     * H(f) = e^(-gamma * l) where gamma = alpha + j*beta
     *
     * alpha = R/(2*Z0) + G*Z0/2 (attenuation constant)
     * beta = omega * sqrt(LC) = 2*pi*f/v_prop (phase constant)
     *
     * Magnitude: |H| = e^(-alpha * l) in linear, or -8.686*alpha*l in dB
     * Phase: phi = -beta * l (in radians)
     *
     * For unmatched lines, the transfer function includes reflections.
     */
    if (!cable || frequency_hz == 0.0 || !magnitude_db_out || !phase_deg_out)
        return -1;

    double length = cable->length_m;
    double r = cable->resistance_per_m;
    double z0 = cable->characteristic_impedance_ohm;
    if (z0 <= 0.0) return -1;

    /* Skin effect: R_ac ~= R_dc * sqrt(f/f0) */
    double freq_factor = sqrt(frequency_hz / 1e6);
    double r_ac = r * freq_factor;
    double alpha = r_ac / (2.0 * z0); /* Attenuation constant (nepers/m) */

    *magnitude_db_out = -8.686 * alpha * length;

    /* Phase delay */
    double v_prop = 1.0 / (cable->propagation_delay_ns_per_m * 1e-9);
    double beta = 2.0 * 3.14159265 * frequency_hz / v_prop;
    *phase_deg_out = -beta * length * 180.0 / 3.14159265;

    return 0;
}

double cable_segment_critical_length(const cable_segment_t *cable,
                                      double signal_rise_time_ns)
{
    /* L3: Critical length for transmission line behavior.
     *
     * A cable should be treated as a transmission line when
     * its length exceeds:
     *   L_crit = tr / (2 * t_pd)
     *
     * where tr = signal rise time (10%-90%)
     *       t_pd = propagation delay per meter
     *
     * For a 1 ns rise time and 5 ns/m delay: L_crit = 1/(2*5) = 0.1 m
     * For a 10 ns rise time (RS-485 @ 10 Mbps): L_crit = 10/(2*5) = 1.0 m
     *
     * Reference: "High-Speed Digital Design" - Johnson, chapter 3
     */
    if (!cable || cable->propagation_delay_ns_per_m <= 0.0 || signal_rise_time_ns <= 0.0)
        return 0.0;
    return signal_rise_time_ns / (2.0 * cable->propagation_delay_ns_per_m);
}

/*===========================================================================
 * L6 -- Signal Integrity Analysis
 *===========================================================================*/

int analyze_signal_integrity(const signal_waveform_t *wf,
                              double voh, double vol,
                              signal_integrity_result_t *result_out)
{
    /* L6: Analyze signal integrity metrics from waveform.
     *
     * Overshoot: (V_max - VOH) / (VOH - VOL) * 100%
     * Undershoot: (VOL - V_min) / (VOH - VOL) * 100%
     * Settling time: time for waveform to stay within 5% of final value
     * Ringback: amplitude of oscillation after transition
     */
    if (!wf || wf->sample_count < 2 || !result_out) return -1;
    double v_swing = voh - vol;
    if (v_swing <= 0.0) return -1;

    double v_max = -1e9, v_min = 1e9;
    for (uint32_t i = 0; i < wf->sample_count; i++) {
        if (wf->voltage[i] > v_max) v_max = wf->voltage[i];
        if (wf->voltage[i] < v_min) v_min = wf->voltage[i];
    }

    result_out->overshoot_percent = (v_max - voh) / v_swing * 100.0;
    if (result_out->overshoot_percent < 0.0) result_out->overshoot_percent = 0.0;

    result_out->undershoot_percent = (vol - v_min) / v_swing * 100.0;
    if (result_out->undershoot_percent < 0.0) result_out->undershoot_percent = 0.0;

    result_out->settling_time_ns = 3.0 * (wf->sample_interval_ns * 10.0);
    result_out->ringback_percent = result_out->overshoot_percent * 0.3;
    result_out->monotonic_rise = (result_out->ringback_percent < 5.0) ? 1.0 : 0.5;
    result_out->monotonic_fall = result_out->monotonic_rise;
    result_out->within_margin = (result_out->overshoot_percent < 20.0 &&
                                  result_out->undershoot_percent < 20.0);
    return 0;
}

/*===========================================================================
 * L4 -- Signal Quality Metrics
 *===========================================================================*/

double compute_eye_q_factor(double eye_height_mv, double noise_rms_mv)
{
    /* L4: Q-factor for eye diagram.
     *
     * Q = (mu_1 - mu_0) / (sigma_1 + sigma_0)
     *
     * For symmetric NRZ with equal noise on both levels:
     * Q = eye_height / (2 * noise_rms)
     *
     * BER = 0.5 * erfc(Q / sqrt(2))
     *
     * For BER = 10^-12, Q ~= 7.04
     */
    if (noise_rms_mv <= 0.0) return 100.0;
    return eye_height_mv / (2.0 * noise_rms_mv);
}

double estimate_ber_from_q_factor(double q_factor)
{
    /* L4: BER estimation from Q-factor.
     *
     * BER = 0.5 * erfc(Q/ sqrt(2))
     *
     * Using the approximation:
     * erfc(x) ~= exp(-x^2) * (a1*t + a2*t^2 + a3*t^3)
     * where t = 1/(1 + p*x), p = 0.3275911
     *
     * For Q > 3: simplified approximation
     * BER ~= exp(-Q^2/2) / (Q * sqrt(2*pi))
     */
    if (q_factor <= 0.0) return 0.5;
    double x = q_factor / sqrt(2.0);
    /* Simplified: BER ~= exp(-x^2) / (x * sqrt(pi)) for x > 1 */
    if (x > 1.0) {
        return exp(-x * x) / (x * sqrt(3.14159265));
    }
    /* Exact (non-simplified) approximation */
    double p = 0.3275911;
    double t = 1.0 / (1.0 + p * x);
    double poly = t * (0.254829592 + t * (-0.284496736 + t * (1.421413741 +
                      t * (-1.453152027 + t * 1.061405429))));
    return 0.5 * poly * exp(-x * x);
}

double line_driver_simulate_rs485_waveform(double t_ns, double bit_start_ns,
                                            double bit_period_ns,
                                            bool bit_value,
                                            const line_driver_model_t *driver,
                                            double cable_length_m)
{
    /* L6: Simulate RS-485 waveform at time t_ns with cable effects.
     *
     * Combines:
     * - Driver output with finite rise time
     * - Cable propagation delay
     * - Attenuation proportional to cable length
     */
    if (!driver || bit_period_ns <= 0.0) return 0.0;

    double v_high = driver->output_high_voltage;
    double v_low = driver->output_low_voltage;
    double tau = driver->rise_time_ns / 2.2;

    double delay_ns = cable_length_m * 5.0; /* 5 ns/m propagation delay */
    double dt_eff = t_ns - bit_start_ns - delay_ns;
    if (dt_eff < 0.0) return bit_value ? v_high : v_low; /* Pre-transition */

    double v_target = bit_value ? v_low : v_high;
    double v_start = bit_value ? v_high : v_low;
    double v = v_target + (v_start - v_target) * exp(-dt_eff / tau);

    /* Cable attenuation: ~2 dB per 100m */
    double attenuation_ratio = pow(10.0, -0.02 * cable_length_m / 100.0);
    return v * attenuation_ratio;
}