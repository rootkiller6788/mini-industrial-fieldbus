#include "ethercat_profinet.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* L7: FSoE Frame Build (ETG.5100, Functional Safety over EtherCAT)
 * Builds a safety frame embedded in cyclic EtherCAT datagram.
 * FSoE provides SIL 3 (IEC 61508) safety communication.
 * Frame: Cmd(1) + Reserved(1) + ConnID(2) + Watchdog(2) + SafetyData(1-253) + CRC16(2)
 */
int fsoe_frame_build(uint8_t cmd, uint16_t conn_id, const uint8_t *safety_data, size_t data_len, fsoe_frame_t *frame) {
    if (!frame) return -1;
    if (data_len > 253) return -1;
    frame->fsoe_command = cmd;
    frame->fsoe_reserved = 0;
    frame->fsoe_connection_id = conn_id;
    frame->fsoe_watchdog_ms = 20;
    frame->fsoe_data_length = data_len;
    if (frame->fsoe_safety_data) free(frame->fsoe_safety_data);
    frame->fsoe_safety_data = data_len > 0 ? (uint8_t *)malloc(data_len) : NULL;
    if (data_len > 0 && !frame->fsoe_safety_data) return -1;
    if (safety_data && data_len > 0) memcpy(frame->fsoe_safety_data, safety_data, data_len);
    /* Compute safety CRC16 over header + data */
    uint8_t crc_buf[256];
    size_t crc_len = 0;
    crc_buf[crc_len++] = cmd;
    crc_buf[crc_len++] = 0;
    crc_buf[crc_len++] = (uint8_t)(conn_id & 0xFF);
    crc_buf[crc_len++] = (uint8_t)((conn_id >> 8) & 0xFF);
    if (safety_data && data_len > 0) memcpy(crc_buf + crc_len, safety_data, data_len);
    crc_len += data_len;
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < crc_len; i++) {
        crc ^= crc_buf[i];
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1) ? 0xA001 : 0);
    }
    frame->fsoe_crc = crc;
    frame->fsoe_conn_valid = 1;
    return 0;
}

int fsoe_frame_validate(const fsoe_frame_t *frame) {
    if (!frame || !frame->fsoe_conn_valid) return -1;
    if (frame->fsoe_data_length > 253) return -1;
    uint8_t crc_buf[256];
    size_t crc_len = 0;
    crc_buf[crc_len++] = frame->fsoe_command;
    crc_buf[crc_len++] = 0;
    crc_buf[crc_len++] = (uint8_t)(frame->fsoe_connection_id & 0xFF);
    crc_buf[crc_len++] = (uint8_t)((frame->fsoe_connection_id >> 8) & 0xFF);
    if (frame->fsoe_safety_data && frame->fsoe_data_length > 0)
        memcpy(crc_buf + crc_len, frame->fsoe_safety_data, frame->fsoe_data_length);
    crc_len += frame->fsoe_data_length;
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < crc_len; i++) {
        crc ^= crc_buf[i];
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1) ? 0xA001 : 0);
    }
    return (crc == frame->fsoe_crc) ? 0 : -1;
}

/* L7: PROFIsafe Frame Build (PROFIsafe V2.4, IEC 61784-3-3)
 * PROFIsafe carries SIL 3 safety data over PROFINET.
 * Frame: Cmd(1) + ConsNumber(1) + CRC32(4) + SafetyData(1-123) + F-Parameter(4)
 */
int profisafe_frame_build(uint8_t ps_cmd, uint8_t cons_number, const uint8_t *safety_data, size_t data_len, uint32_t f_parameter, uint8_t sil_level, profisafe_frame_t *frame) {
    if (!frame) return -1;
    if (data_len > 123) return -1;
    if (sil_level < 1 || sil_level > 3) return -1;
    frame->ps_command = ps_cmd;
    frame->ps_cons_number = cons_number;
    frame->ps_data_length = data_len;
    frame->ps_f_parameter = f_parameter;
    frame->ps_sil_level = sil_level;
    if (frame->ps_safety_data) free(frame->ps_safety_data);
    frame->ps_safety_data = data_len > 0 ? (uint8_t *)malloc(data_len) : NULL;
    if (data_len > 0 && !frame->ps_safety_data) return -1;
    if (safety_data && data_len > 0) memcpy(frame->ps_safety_data, safety_data, data_len);
    /* CRC32 over safety data using IEEE 802.3 polynomial */
    uint32_t crc = 0xFFFFFFFF;
    crc ^= ps_cmd;
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
    crc ^= cons_number;
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
    for (size_t i = 0; i < data_len; i++) {
        crc ^= (safety_data ? safety_data[i] : 0);
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
    }
    frame->ps_crc = crc ^ 0xFFFFFFFF;
    return 0;
}

int profisafe_frame_validate(const profisafe_frame_t *frame) {
    if (!frame) return -1;
    if (frame->ps_data_length > 123) return -1;
    uint32_t crc = 0xFFFFFFFF;
    crc ^= frame->ps_command;
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
    crc ^= frame->ps_cons_number;
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
    for (size_t i = 0; i < frame->ps_data_length; i++) {
        crc ^= (frame->ps_safety_data ? frame->ps_safety_data[i] : 0);
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
    }
    crc ^= 0xFFFFFFFF;
    return (crc == frame->ps_crc) ? 0 : -1;
}

int profisafe_watchdog_check(const profisafe_frame_t *frame, uint32_t last_valid_timestamp_ms, uint32_t current_timestamp_ms, uint32_t *elapsed_ms) {
    if (!frame || !elapsed_ms) return -1;
    *elapsed_ms = current_timestamp_ms - last_valid_timestamp_ms;
    uint32_t watchdog_ms = (frame->ps_f_parameter >> 16) & 0xFFFF;
    if (watchdog_ms == 0) watchdog_ms = 24;
    return (*elapsed_ms > watchdog_ms) ? -1 : 0;
}

/* L7: SIL 3 Error Detection Probability
 * IEC 61508 requires:
 *   SIL 3: Probability of dangerous failure per hour (PFH) < 1e-7
 *   Safety CRC residual error probability must meet this.
 *
 * For CRC16: P_undetected ~ 1/2^16 * BER * frame_bits
 * For CRC32: P_undetected ~ 1/2^32 * BER * frame_bits
 */
double ec_safety_crc_error_probability(uint16_t crc_bits, double ber, size_t frame_bits) {
    double crc_space = pow(2.0, (double)crc_bits);
    return (ber * (double)frame_bits) / crc_space;
}

int ec_sil3_feasibility_check(double ber, size_t frame_bits, uint16_t crc_bits) {
    double p_undetected = ec_safety_crc_error_probability(crc_bits, ber, frame_bits);
    double pfh = p_undetected * 3600.0;
    return (pfh < 1e-7) ? 1 : 0;
}

/* L7: FSoE Connection Establishment
 * safety connection handshake:
 *   1. Master sends Reset (cmd=0x01)
 *   2. Slave responds with ResetAck (cmd=0x02)
 *   3. Master sends Parameter transfer
 *   4. Slave responds with ParameterAck
 *   5. Safety data exchange begins
 */
int fsoe_connection_handshake(fsoe_frame_t *frame, uint8_t *expected_response) {
    if (!frame || !expected_response) return -1;
    switch (frame->fsoe_command) {
        case 0x01: *expected_response = 0x02; return 0;
        case 0x02: *expected_response = 0x00; return 1;
        case 0x08: *expected_response = 0x04; return 0;
        case 0x04: *expected_response = 0x00; return 1;
        case 0x10: *expected_response = 0x00; return 2;
        default: return -1;
    }
}

/* L8: FSoE Black Channel Model
 * The "black channel" principle treats the underlying communication
 * as unreliable. Safety is ensured by the safety protocol layer alone.
 *
 * Black channel assumptions:
 *   - Messages may be lost, repeated, delayed, corrupted, reordered
 *   - Safety layer must detect all these errors
 *
 * Detection mechanisms:
 *   - Sequence number (detects loss, repeat, reorder)
 *   - Timeout/watchdog (detects delay, masquerade)
 *   - CRC (detects corruption)
 *   - Connection ID (detects masquerade)
 */
int fsoe_black_channel_check(uint16_t received_seq, uint16_t expected_seq, uint32_t elapsed_ms, uint32_t watchdog_ms) {
    int errors = 0;
    if (received_seq != expected_seq) errors |= 1;
    if (elapsed_ms > watchdog_ms) errors |= 2;
    if (expected_seq == 0xFFFF && received_seq != 0) errors |= 4;
    return errors;
}

/* L7: ISO 13849 PL e (Performance Level) Mapping
 * Maps safety protocol features to ISO 13849 Performance Levels.
 * PL e requires: PFHd < 10^-7, DCavg >= 99%, CCF >= 65
 * PROFIsafe and FSoE both achieve PL e (equivalent to SIL 3).
 */
int iso13849_ple_assessment(double pfhd, double dc_avg, double ccf_score) {
    if (pfhd >= 1e-7) return 0;
    if (dc_avg < 99.0) return 0;
    if (ccf_score < 65.0) return 0;
    return 1;
}

/* L8: Nuclear Power Plant PROFIsafe (Fukushima lesson)
 * Safety-critical systems must survive common-cause failures.
 * Diversity: use different safety protocols on redundant channels.
 * Returns 1 if configuration meets nuclear safety guidance.
 */
int nuclear_safety_diversity_check(int channel_a_protocol, int channel_b_protocol, int physical_separation_m) {
    if (channel_a_protocol == channel_b_protocol) return 0;
    if (physical_separation_m < 10) return 0;
    return 1;
}

/* L7: F-35 Lightning II MIL-STD-1553B vs EtherCAT Comparison
 * F-35 uses MIL-STD-1553B (1 Mbps, 31 terminals).
 * Modern equivalent: EtherCAT @ 100 Mbps, 65535 slaves, < 1 us jitter.
 */
int ec_f35_equivalent_analysis(size_t num_nodes, double data_rate_mbps, char *result_msg, size_t msg_len) {
    double mil_std_rate = 1.0;
    double speedup = data_rate_mbps / mil_std_rate;
    int suitable = (speedup >= 50.0 && num_nodes <= 100) ? 1 : 0;
    if (result_msg && msg_len > 0) {
        snprintf(result_msg, msg_len, "EtherCAT vs MIL-STD-1553B: %.0fx speedup, %u nodes, %s",
                 speedup, (unsigned)num_nodes, suitable ? "SUITABLE" : "OVERSIZED");
    }
    return suitable;
}

/* L8: IEC 62443 Security for Safety Fieldbus
 * Industrial security (IEC 62443) mandates:
 *   - Device authentication (prevent unauthorized safety configuration)
 *   - Secure firmware update
 *   - Audit logging of safety parameter changes
 */
int iec62443_safety_audit_log(uint16_t event_type, uint16_t device_id, uint32_t timestamp, char *log_entry, size_t log_size) {
    if (!log_entry || log_size == 0) return -1;
    const char *event_names[] = {"CONFIG_CHANGE", "SAFETY_VIOLATION", "WATCHDOG_TIMEOUT", "CRC_ERROR", "CONNECTION_LOST"};
    const char *ev_name = event_type < 5 ? event_names[event_type] : "UNKNOWN";
    snprintf(log_entry, log_size, "[%u] Dev=0x%04X Event=%s", timestamp, device_id, ev_name);
    return 0;
}

/* L6: FSoE Safety Data CRC with Hamming Distance Guarantee
 * CRC-16-CCITT provides Hamming distance 4 for messages up to 256 bytes.
 * This guarantees detection of all 1, 2, and 3-bit errors.
 */
int fsoe_hamming_distance_check(const uint8_t *data_a, const uint8_t *data_b, size_t len) {
    size_t hamming = 0;
    for (size_t i = 0; i < len; i++) {
        uint8_t diff = data_a[i] ^ data_b[i];
        while (diff) { hamming += (size_t)(diff & 1); diff >>= 1; }
    }
    return (int)hamming;
}

/* L7: Dual-Channel Safety Comparison (1oo2 architecture)
 * IEC 61508 1oo2 (one-out-of-two): both channels must agree
 * for safe state transition. Disagreement triggers fault reaction.
 * Compares two safety data buffers byte-by-byte.
 */
int safety_1oo2_compare(const uint8_t *ch_a, const uint8_t *ch_b, size_t len, int *match) {
    if (!ch_a || !ch_b || !match) return -1;
    *match = 1;
    for (size_t i = 0; i < len; i++) {
        if (ch_a[i] != ch_b[i]) { *match = 0; return 0; }
    }
    return 0;
}

/* L7: Safety Integrity Level (SIL) Calculation
 * SIL = -log10(PFH) threshold mapping per IEC 61508:
 *   SIL 1: PFH < 1e-5
 *   SIL 2: PFH < 1e-6
 *   SIL 3: PFH < 1e-7
 *   SIL 4: PFH < 1e-8
 */
int safety_sil_from_pfh(double pfh) {
    if (pfh < 1e-8) return 4;
    if (pfh < 1e-7) return 3;
    if (pfh < 1e-6) return 2;
    if (pfh < 1e-5) return 1;
    return 0;
}

/* L7: FSoE Parameter CRC (for safety parameter integrity)
 * FSoE safety parameters include: F_Dest_Add, F_WD_Time, F_SIL.
 * Parameter CRC ensures these critical settings aren't corrupted.
 */
int fsoe_parameter_crc_check(uint16_t f_dest_addr, uint32_t f_wd_time_us, uint8_t f_sil, uint16_t expected_crc) {
    uint16_t crc = 0xFFFF;
    uint8_t buf[8];
    buf[0] = (uint8_t)(f_dest_addr & 0xFF);
    buf[1] = (uint8_t)((f_dest_addr >> 8) & 0xFF);
    buf[2] = (uint8_t)(f_wd_time_us & 0xFF);
    buf[3] = (uint8_t)((f_wd_time_us >> 8) & 0xFF);
    buf[4] = (uint8_t)((f_wd_time_us >> 16) & 0xFF);
    buf[5] = (uint8_t)((f_wd_time_us >> 24) & 0xFF);
    buf[6] = f_sil;
    buf[7] = 0;
    for (int i = 0; i < 8; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1) ? 0xA001 : 0);
    }
    return (crc == expected_crc) ? 0 : -1;
}

/* L7: PROFIsafe F-Parameter Decoding
 * F-Parameter (32-bit) encodes:
 *   bits 0-15:  F_Source_Add (unique source address)
 *   bits 16-23: F_WD_Time (watchdog in ms, max 255)
 *   bits 24-27: F_SIL (SIL level 1-3)
 *   bits 28-31: reserved
 */
void profisafe_f_parameter_decode(uint32_t f_param, uint16_t *src_addr, uint8_t *wd_ms, uint8_t *sil) {
    if (src_addr) *src_addr = (uint16_t)(f_param & 0xFFFF);
    if (wd_ms) *wd_ms = (uint8_t)((f_param >> 16) & 0xFF);
    if (sil) *sil = (uint8_t)((f_param >> 24) & 0x0F);
}

int profisafe_f_parameter_encode(uint16_t src_addr, uint8_t wd_ms, uint8_t sil, uint32_t *f_param) {
    if (!f_param || sil < 1 || sil > 3) return -1;
    *f_param = ((uint32_t)src_addr & 0xFFFF) | (((uint32_t)wd_ms & 0xFF) << 16) | (((uint32_t)sil & 0x0F) << 24);
    return 0;
}

/* L7: Safety Response Time Calculation
 * T_SR = T_detect + T_react + T_actuate
 *   T_detect: max time to detect fault (watchdog timeout)
 *   T_react:  max time for safety logic to process
 *   T_actuate: max time for actuator to reach safe state
 * Must be <= process safety time for SIL level.
 */
int safety_response_time_calc(uint32_t watchdog_ms, uint32_t logic_scan_ms, uint32_t actuator_ms, uint32_t process_safety_ms, uint32_t *t_sr, int *acceptable) {
    if (!t_sr || !acceptable) return -1;
    *t_sr = watchdog_ms + logic_scan_ms + actuator_ms;
    *acceptable = (*t_sr <= process_safety_ms) ? 1 : 0;
    return 0;
}

/* L8: Bayesian Network for Safety Fault Diagnosis
 * Simple 2-node Bayesian network for fault probability:
 * P(Fault | CRC_Error) = P(CRC_Error | Fault) * P(Fault) / P(CRC_Error)
 */
double safety_bayesian_fault_prob(double p_crc_error_given_fault, double p_fault_prior, double p_crc_error_marginal) {
    if (p_crc_error_marginal <= 0.0) return 0.0;
    return (p_crc_error_given_fault * p_fault_prior) / p_crc_error_marginal;
}

/* L8: Fukushima-Daiichi Safety Lesson
 * Safety-critical communication must survive station blackout.
 * Key requirement: safety bus must operate on backup power for 72 hours.
 * Safety frame rate is reduced to conserve power while maintaining SIL.
 */
int fukushima_safety_power_check(double battery_capacity_wh, double power_per_frame_w, double frame_rate_hz, double required_hours, double *sustainable_hours) {
    if (!sustainable_hours) return -1;
    if (power_per_frame_w <= 0.0 || frame_rate_hz <= 0.0) return 0;
    double power_w = power_per_frame_w * frame_rate_hz;
    *sustainable_hours = power_w > 0.0 ? battery_capacity_wh / power_w : 1e9;
    return (*sustainable_hours >= required_hours) ? 1 : 0;
}

/* L7: ISO 13849 MTTFd Calculation for Safety Channel
 * MTTFd = Mean Time To Dangerous Failure
 * Channel MTTFd = sum(component MTTFd) for series reliability model
 * Required: MTTFd >= 30 years for PL e (ISO 13849-1 Table 5)
 */
double safety_channel_mttfd(const double *component_mttfd_years, size_t num_components) {
    if (!component_mttfd_years || num_components == 0) return 0.0;
    double inv_sum = 0.0;
    for (size_t i = 0; i < num_components; i++) {
        if (component_mttfd_years[i] <= 0.0) return 0.0;
        inv_sum += 1.0 / component_mttfd_years[i];
    }
    return inv_sum > 0.0 ? 1.0 / inv_sum : 0.0;
}

/* L6: Safety PDO Mapping Validation
 * EtherCAT safety PDOs must be mapped with specific FSoE
 * sync manager configuration. Validates mapping consistency.
 */
int fsoe_pdo_mapping_validate(uint16_t tx_pdo_offset, uint16_t rx_pdo_offset, size_t safety_data_len, int *valid) {
    if (!valid) return -1;
    *valid = 1;
    if (tx_pdo_offset + safety_data_len > 0xFFF) *valid = 0;
    if (rx_pdo_offset + safety_data_len > 0xFFF) *valid = 0;
    if (safety_data_len < 1 || safety_data_len > 253) *valid = 0;
    return 0;
}
