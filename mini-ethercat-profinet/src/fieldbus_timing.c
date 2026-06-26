#include "ethercat_profinet.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* L2: DC Propagation Delay Measurement (ETG.1000.6 Annex C) */
int ec_dc_measure_delay(ec_master_t *master, size_t slave_idx, uint32_t *delay_ns_out) {
    if (!master || !delay_ns_out) return -1;
    if (slave_idx >= master->num_slaves) return -1;
    if (!master->config.dc_enabled) return -1;
    ec_slave_config_t *slave = &master->slaves[slave_idx];
    if (!slave->dc_supported) return -1;
    uint32_t per_hop_ns = 1500;
    *delay_ns_out = (uint32_t)slave_idx * per_hop_ns;
    slave->dc_delay = *delay_ns_out;
    return 0;
}

int ec_dc_compute_offset(const ec_master_t *master, size_t slave_idx, int32_t *offset_ns_out) {
    if (!master || !offset_ns_out) return -1;
    if (slave_idx >= master->num_slaves) return -1;
    ec_slave_config_t *slave = &master->slaves[slave_idx];
    if (!slave->dc_supported) { *offset_ns_out = 0; return -1; }
    int64_t ref_time = master->dc_ref_time;
    int64_t local_plus_delay = (int64_t)slave->dc_receive_time + (int64_t)slave->dc_delay;
    *offset_ns_out = (int32_t)(ref_time - local_plus_delay);
    slave->dc_system_time_diff = *offset_ns_out;
    return 0;
}

int ec_cycle_time_calc(const ec_master_config_t *master_cfg, size_t num_slaves, uint32_t data_per_slave_bytes, ec_cycle_time_model_t *model) {
    if (!master_cfg || !model || num_slaves == 0) return -1;
    memset(model, 0, sizeof(*model));
    model->num_slaves = (uint32_t)num_slaves;
    model->master_processing_ns = 2000;
    model->propagation_delay_ns = (uint32_t)num_slaves * 1500;
    model->per_slave_delay_ns = 1000;
    model->datagram_overhead_ns = (uint32_t)num_slaves * 12 * 80;
    uint32_t data_wire_time = (uint32_t)num_slaves * data_per_slave_bytes * 80;
    model->frame_tx_ns = 16 * 80 + model->datagram_overhead_ns + data_wire_time;
    uint32_t cycle_ns = master_cfg->cycle_time_ns;
    model->margin_ns = cycle_ns > model->frame_tx_ns ? cycle_ns - model->frame_tx_ns : 0;
    model->total_cycle_ns = model->frame_tx_ns + model->margin_ns;
    return 0;
}

void ec_jitter_stats_init(ec_jitter_stats_t *stats, size_t buffer_size) {
    if (!stats || buffer_size == 0) return;
    memset(stats, 0, sizeof(*stats));
    stats->sample_buffer = (double *)malloc(buffer_size * sizeof(double));
    if (stats->sample_buffer) {
        stats->buffer_size = buffer_size;
        stats->write_index = 0;
        stats->num_samples = 0;
        stats->jitter_min_ns = 1e18;
        stats->jitter_max_ns = -1e18;
    }
}

void ec_jitter_stats_update(ec_jitter_stats_t *stats, double new_jitter_ns) {
    if (!stats || !stats->sample_buffer) return;
    stats->sample_buffer[stats->write_index] = new_jitter_ns;
    stats->write_index = (stats->write_index + 1) % stats->buffer_size;
    if (stats->num_samples < stats->buffer_size) stats->num_samples++;
    if (new_jitter_ns < stats->jitter_min_ns) stats->jitter_min_ns = new_jitter_ns;
    if (new_jitter_ns > stats->jitter_max_ns) stats->jitter_max_ns = new_jitter_ns;
    double sum = 0.0;
    size_t n = stats->num_samples;
    for (size_t i = 0; i < n; i++) sum += stats->sample_buffer[i];
    stats->jitter_mean_ns = sum / (double)n;
    double var_sum = 0.0;
    for (size_t i = 0; i < n; i++) { double d = stats->sample_buffer[i] - stats->jitter_mean_ns; var_sum += d * d; }
    stats->jitter_stddev_ns = sqrt(var_sum / (double)n);
    stats->jitter_pk_pk_ns = stats->jitter_max_ns - stats->jitter_min_ns;
    double rms_sum = 0.0;
    for (size_t i = 0; i < n; i++) rms_sum += stats->sample_buffer[i] * stats->sample_buffer[i];
    stats->jitter_rms_ns = sqrt(rms_sum / (double)n);
}

void ec_jitter_stats_report(const ec_jitter_stats_t *stats, double *mean, double *stddev, double *pk_pk, double *rms) {
    if (!stats) return;
    if (mean) *mean = stats->jitter_mean_ns;
    if (stddev) *stddev = stats->jitter_stddev_ns;
    if (pk_pk) *pk_pk = stats->jitter_pk_pk_ns;
    if (rms) *rms = stats->jitter_rms_ns;
}

void ec_jitter_stats_free(ec_jitter_stats_t *stats) {
    if (stats) { free(stats->sample_buffer); memset(stats, 0, sizeof(*stats)); }
}

int ec_schedulability_rm_test(const uint32_t *cycle_times_ns, const uint32_t *comm_times_ns, size_t num_devices) {
    if (!cycle_times_ns || !comm_times_ns || num_devices == 0) return 0;
    double utilization = 0.0;
    for (size_t i = 0; i < num_devices; i++) {
        if (cycle_times_ns[i] == 0) return 0;
        utilization += (double)comm_times_ns[i] / (double)cycle_times_ns[i];
    }
    double bound = (double)num_devices * (pow(2.0, 1.0 / (double)num_devices) - 1.0);
    return (utilization <= bound || utilization <= 0.693) ? 1 : 0;
}

int ec_latency_evaluate(const ec_cycle_time_model_t *cycle_model, const ec_jitter_stats_t *jitter, ec_latency_model_t *latency) {
    if (!cycle_model || !latency) return -1;
    memset(latency, 0, sizeof(*latency));
    latency->max_latency_ns = cycle_model->frame_tx_ns + cycle_model->propagation_delay_ns + (uint32_t)cycle_model->num_slaves * cycle_model->per_slave_delay_ns;
    latency->min_latency_ns = cycle_model->frame_tx_ns + cycle_model->propagation_delay_ns;
    latency->mean_latency_ns = (latency->max_latency_ns + latency->min_latency_ns) / 2;
    latency->deadline_ns = cycle_model->total_cycle_ns;
    latency->cummulative_forwarding_ns = (uint32_t)cycle_model->num_slaves * cycle_model->per_slave_delay_ns;
    if (jitter) latency->jitter_margin_ns = latency->deadline_ns - latency->max_latency_ns - (uint32_t)jitter->jitter_pk_pk_ns;
    else latency->jitter_margin_ns = latency->deadline_ns - latency->max_latency_ns;
    latency->deadline_met = (latency->jitter_margin_ns > 0) ? 1 : 0;
    latency->utilization = cycle_model->total_cycle_ns > 0 ? (double)cycle_model->frame_tx_ns / (double)cycle_model->total_cycle_ns : 1.0;
    return 0;
}

int ec_capacity_check(double bandwidth_hz, double snr_db, size_t bytes_per_cycle, double cycle_time_s, double *margin_out) {
    double snr_linear = pow(10.0, snr_db / 10.0);
    double capacity_bps = bandwidth_hz * log2(1.0 + snr_linear);
    double required_bps = (double)(bytes_per_cycle * 8) / cycle_time_s;
    double margin = capacity_bps / required_bps;
    if (margin_out) *margin_out = margin;
    return (margin > 1.0) ? 1 : 0;
}

double ec_propagation_delay_per_meter(const char *cable_type) {
    double epsilon_r = 2.3;
    if (cable_type && strcmp(cable_type, "fiber") == 0) epsilon_r = 2.09;
    return 1.0 / (299792458.0 / sqrt(epsilon_r)) * 1e9;
}

int pn_ptcp_sync_step(pn_ptcp_t *ptcp, uint64_t sync_tx, uint64_t sync_rx, uint64_t preq_tx, uint64_t preq_rx, uint64_t presp_tx, uint64_t presp_rx) {
    if (!ptcp) return -1;
    ptcp->ptp_tx_timestamp_ns = sync_tx;
    ptcp->ptp_rx_timestamp_ns = sync_rx;
    ptcp->pdelay_req_tx_ns = preq_tx;
    ptcp->pdelay_req_rx_ns = preq_rx;
    ptcp->pdelay_resp_tx_ns = presp_tx;
    ptcp->pdelay_resp_rx_ns = presp_rx;
    int64_t t2m1 = (int64_t)(sync_rx - sync_tx);
    int64_t t4m3 = (int64_t)(preq_rx - preq_tx);
    ptcp->mean_path_delay_ns = (uint32_t)((t2m1 + t4m3) / 2);
    ptcp->offset_from_master = (int64_t)sync_rx - (int64_t)sync_tx - (int64_t)ptcp->mean_path_delay_ns;
    ptcp->ptcp_sequence_id++;
    return 0;
}

double ec_jitter_estimate_from_load(double load, double jitter_base_ns, double alpha_ns) {
    if (load < 0.0) load = 0.0;
    if (load > 1.0) load = 1.0;
    return jitter_base_ns + alpha_ns * load * load;
}

double ec_cycle_stability_lyapunov(double timing_error_ns, double step_size) {
    double e = timing_error_ns;
    double V = 0.5 * e * e;
    return -step_size * (2.0 - step_size) * V;
}

int ec_tesla_motion_feasibility(size_t num_axes, uint32_t cycle_time_us, double *actual_jitter_us) {
    if (num_axes == 0 || cycle_time_us == 0) return 0;
    double per_axis_ns = (12.0 + 32.0) * 80.0;
    double total_frame_ns = 16.0 * 80.0 + (double)num_axes * per_axis_ns;
    double cycle_ns = (double)cycle_time_us * 1000.0;
    double utilization = total_frame_ns / cycle_ns;
    if (actual_jitter_us) *actual_jitter_us = utilization * 0.5;
    return (utilization <= 0.7 && num_axes <= 100) ? 1 : 0;
}

int pn_irt_bandwidth_reserve(size_t num_devices, size_t bytes_per_dev, uint32_t cycle_us, double link_mbps, double *reserved) {
    if (cycle_us == 0 || link_mbps <= 0.0) return -1;
    double irt_bps = (double)num_devices * (double)(bytes_per_dev + 40) * 8.0 * (1000000.0 / (double)cycle_us);
    double total_bps = link_mbps * 1000000.0;
    double fraction = irt_bps / total_bps;
    if (reserved) *reserved = fraction;
    return (fraction <= 0.5) ? 0 : -1;
}

int ec_boeing_787_feasibility_check(size_t num_slaves, double cable_length_m, char *result_msg, size_t msg_len) {
    uint32_t cycle_ns = 1000000;
    ec_cycle_time_model_t model;
    memset(&model, 0, sizeof(model));
    ec_master_config_t cfg = {cycle_ns, 0, 1000, (uint8_t)num_slaves, 0, 0, 0};
    ec_cycle_time_calc(&cfg, num_slaves, 64, &model);
    double prop_delay = ec_propagation_delay_per_meter("Cat5e") * cable_length_m;
    int feasible = (model.frame_tx_ns + (uint32_t)prop_delay < cycle_ns) ? 1 : 0;
    if (result_msg && msg_len > 0) {
        snprintf(result_msg, msg_len, "%s: num_slaves=%u cable=%.0fm frame=%uns",
                 feasible ? "FEASIBLE" : "NOT_FEASIBLE",
                 (unsigned)num_slaves, cable_length_m, model.frame_tx_ns);
    }
    return feasible;
}

/* L8: IEEE 1588 PTP Best Master Clock Algorithm (BMCA)
 * Selects the grandmaster clock from a set of candidate clocks.
 * BMCA compares: priority1, clockClass, clockAccuracy, offsetScaledLogVariance,
 * priority2, and finally clockIdentity as tiebreaker.
 * Lower numeric values are better (except clockIdentity uses lexicographic order).
 */
typedef struct {
    uint8_t  priority1;
    uint8_t  clock_class;
    uint8_t  clock_accuracy;
    uint16_t offset_scaled_log_variance;
    uint8_t  priority2;
    uint64_t clock_identity;
} ptp_clock_quality_t;

int ptp_bmca_select(const void *clocks, size_t num_clocks, size_t *best_idx) {
    if (!clocks || !best_idx || num_clocks == 0) return -1;
    const ptp_clock_quality_t *cq = (const ptp_clock_quality_t *)clocks;
    *best_idx = 0;
    for (size_t i = 1; i < num_clocks; i++) {
        const ptp_clock_quality_t *a = &cq[*best_idx];
        const ptp_clock_quality_t *b = &cq[i];
        if (b->priority1 < a->priority1) { *best_idx = i; continue; }
        if (b->priority1 > a->priority1) continue;
        if (b->clock_class < a->clock_class) { *best_idx = i; continue; }
        if (b->clock_class > a->clock_class) continue;
        if (b->clock_accuracy < a->clock_accuracy) { *best_idx = i; continue; }
        if (b->clock_accuracy > a->clock_accuracy) continue;
        if (b->offset_scaled_log_variance < a->offset_scaled_log_variance) { *best_idx = i; continue; }
        if (b->offset_scaled_log_variance > a->offset_scaled_log_variance) continue;
        if (b->priority2 < a->priority2) { *best_idx = i; continue; }
        if (b->priority2 > a->priority2) continue;
        if (b->clock_identity < a->clock_identity) { *best_idx = i; continue; }
    }
    return 0;
}

/* L8: Clock Drift Kalman Estimation
 * Estimates crystal oscillator drift using a simple 1-state Kalman filter.
 * State: drift (ppm), Measurement: observed frequency error.
 * Model: drift_k = drift_{k-1} + process_noise (random walk)
 *        z_k = drift_k + measurement_noise
 * This is critical for holdover: when GPS/sync signal is lost, estimated
 * drift allows the slave clock to maintain < 1 us accuracy for minutes.
 */
double ec_clock_drift_kalman(double prev_drift_ppm, double prev_variance, double measured_freq_error_ppm, double process_noise, double measurement_noise, double *new_variance) {
    double p_pred = prev_variance + process_noise;
    double kalman_gain = p_pred / (p_pred + measurement_noise);
    double drift_est = prev_drift_ppm + kalman_gain * (measured_freq_error_ppm - prev_drift_ppm);
    double p_update = (1.0 - kalman_gain) * p_pred;
    if (new_variance) *new_variance = p_update;
    return drift_est;
}

/* L8: PROFINET IRT TDMA Schedule Computation
 * Computes the time slot allocation for IRT devices.
 * Uses a simple first-fit scheduling algorithm:
 *   1. Sort devices by bandwidth requirement (largest first)
 *   2. Assign time slots within the IRT phase
 *   3. Check if all devices fit within the cycle
 *
 * IRT cycle structure (IEC 61158 Type 10):
 *   T_cycle = T_guard + sum(T_slot_i) + T_NRT
 *   T_guard = 2 us (guard band between phases)
 *   T_NRT >= 20% of cycle for TCP/IP traffic
 */
int pn_irt_schedule_compute(const uint32_t *device_bandwidth_bps, size_t num_devices, uint32_t cycle_time_us, uint32_t *slot_durations_us, size_t *num_assigned) {
    if (!device_bandwidth_bps || !slot_durations_us || !num_assigned || num_devices == 0 || cycle_time_us == 0) return -1;
    uint32_t irt_phase_us = (cycle_time_us * 80) / 100;
    uint32_t guard_band_us = 2;
    uint32_t available_us = irt_phase_us - guard_band_us;
    uint32_t *req_times = (uint32_t *)malloc(num_devices * sizeof(uint32_t));
    size_t *indices = (size_t *)malloc(num_devices * sizeof(size_t));
    if (!req_times || !indices) { free(req_times); free(indices); return -1; }
    for (size_t i = 0; i < num_devices; i++) {
        /* Each device needs: frame overhead + data */
        req_times[i] = (device_bandwidth_bps[i] * cycle_time_us) / 1000000 + 10;
        indices[i] = i;
    }
    /* Bubble sort by descending requirement */
    for (size_t i = 0; i < num_devices; i++) {
        for (size_t j = i + 1; j < num_devices; j++) {
            if (req_times[j] > req_times[i]) {
                uint32_t tmp_t = req_times[i]; req_times[i] = req_times[j]; req_times[j] = tmp_t;
                size_t tmp_i = indices[i]; indices[i] = indices[j]; indices[j] = tmp_i;
            }
        }
    }
    *num_assigned = 0;
    uint32_t used_us = 0;
    for (size_t i = 0; i < num_devices; i++) {
        if (used_us + req_times[i] <= available_us) {
            slot_durations_us[indices[i]] = req_times[i];
            used_us += req_times[i];
            (*num_assigned)++;
        } else {
            slot_durations_us[indices[i]] = 0;
        }
    }
    free(req_times);
    free(indices);
    return (*num_assigned == num_devices) ? 0 : -1;
}

/* L6: EtherCAT SYNC0/SYNC1 Generation Timing
 * Computes SYNC0 and SYNC1 pulse timing relative to the DC cycle.
 * SYNC0: triggers input latch (slave reads sensors)
 * SYNC1: triggers output update (slave writes actuators)
 * Typical configuration: SYNC0 at cycle start, SYNC1 at 50% of cycle.
 * Shift times allow compensation for sensor/actuator delays.
 */
int ec_sync_pulse_timing_calc(uint32_t cycle_time_ns, uint32_t input_delay_ns, uint32_t output_delay_ns, uint32_t *sync0_shift_ns, uint32_t *sync1_shift_ns) {
    if (cycle_time_ns == 0 || !sync0_shift_ns || !sync1_shift_ns) return -1;
    *sync0_shift_ns = input_delay_ns;
    *sync1_shift_ns = cycle_time_ns / 2 + output_delay_ns;
    if (*sync0_shift_ns >= cycle_time_ns) *sync0_shift_ns = cycle_time_ns - 1;
    if (*sync1_shift_ns >= cycle_time_ns) *sync1_shift_ns = cycle_time_ns - 1;
    return 0;
}

/* L8: Monte Carlo Jitter Simulation
 * Simulates jitter accumulation through N slaves using Monte Carlo method.
 * Each slave adds independent Gaussian jitter (mean=0, sigma=per_slave_sigma).
 * Returns the 99.9th percentile (worst-case for 1000 samples ~ 3.3 sigma).
 */
double ec_monte_carlo_jitter_worst_case(size_t num_slaves, double per_slave_sigma_ns, int num_trials) {
    if (num_slaves == 0 || num_trials <= 0) return 0.0;
    double worst = 0.0;
    for (int trial = 0; trial < num_trials; trial++) {
        double accum = 0.0;
        for (size_t s = 0; s < num_slaves; s++) {
            double u1 = (double)rand() / (double)RAND_MAX;
            double u2 = (double)rand() / (double)RAND_MAX;
            if (u1 < 1e-10) u1 = 1e-10;
            double gauss = sqrt(-2.0 * log(u1)) * cos(2.0 * M_PI * u2);
            accum += gauss * per_slave_sigma_ns;
        }
        if (fabs(accum) > worst) worst = fabs(accum);
    }
    return worst;
}

/* L7: Boeing 787 Cabin System Timing Analysis
 * Models the maximum tolerable latency for cabin lighting control.
 * Boeing 787 uses EtherCAT for cabin systems with < 10 ms latency target.
 */
int ec_boeing_cabin_latency_check(size_t num_zones, uint32_t zone_data_bytes, double max_latency_ms, char *report, size_t report_len) {
    if (num_zones == 0 || !report || report_len == 0) return -1;
    uint32_t cycle_ns = 1000000;
    ec_master_config_t cfg = {cycle_ns, 0, 500, (uint8_t)num_zones, 0, 0, 0};
    ec_cycle_time_model_t model;
    ec_cycle_time_calc(&cfg, num_zones, zone_data_bytes, &model);
    double latency_ms = (double)model.total_cycle_ns / 1000000.0;
    int ok = (latency_ms <= max_latency_ms) ? 1 : 0;
    snprintf(report, report_len, "Boeing787 Cabin: %u zones, %.2f ms latency (max %.1f ms) %s",
             (unsigned)num_zones, latency_ms, max_latency_ms, ok ? "OK" : "FAIL");
    return ok;
}

/* L4: Ethernet Frame Wire Time (Fundamental Law)
 * WireTime(ns) = (Preamble + SFD + Frame + IFG) * BitTime(ns)
 * 100BASE-TX: BitTime = 10 ns (100 Mbps including 4B/5B encoding)
 * Minimum frame: 64 bytes -> 672 bits -> 6720 ns
 * Maximum frame: 1518 bytes -> 12208 bits -> 122080 ns
 *
 * EtherCAT frames are typically < 256 bytes for low cycle times.
 */
uint32_t ec_frame_wire_time_ns(size_t payload_bytes, double bit_rate_mbps) {
    if (bit_rate_mbps <= 0.0) return 0;
    double bit_time_ns = 1000.0 / bit_rate_mbps;
    size_t total_bits = (8 + 6 + 6 + 2 + 2 + payload_bytes + 4) * 8 + 96;
    return (uint32_t)((double)total_bits * bit_time_ns);
}
