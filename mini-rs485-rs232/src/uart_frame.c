/**
 * @file uart_frame.c
 * @brief UART frame construction, parsing, and bit-level operations
 *
 * Implements: L1 frame structure, L2 asynchronous timing,
 *   L3 bit timing math, L4 Nyquist sampling theorem for bit detection,
 *   L5 parity algorithm, L5 auto-baud detection, L5 majority voting
 *
 * Reference: "Serial Communications" - Axelson; "Embedded Systems" - Valvano
 */

#include "uart_frame.h"
#include <string.h>
#include <math.h>
#include <stdio.h>

/*===========================================================================
 * L5 -- Frame Construction Algorithm
 *===========================================================================*/

int uart_build_frame(uint8_t data, uart_format_t format, uart_frame_desc_t *frame_out)
{
    /* L5: Build a complete UART frame from a data byte.
     *
     * Frame structure:
     * [Start=0] [D0(LSB)] [D1] ... [Dn(MSB)] [Parity?] [Stop=1]
     *
     * The frame is assembled LSB-first as a bit sequence.
     * For 8N1: 0 | D0 D1 D2 D3 D4 D5 D6 D7 | 1 = 10 bits
     */
    if (!frame_out) return -1;

    uint8_t data_bits = 8;
    bool parity_enabled = false;
    bool parity_even = true;
    uint8_t stop_bits = 1;

    switch (format) {
        case UART_FORMAT_5N1:  data_bits = 5; break;
        case UART_FORMAT_6N1:  data_bits = 6; break;
        case UART_FORMAT_7N1:  data_bits = 7; break;
        case UART_FORMAT_7E1:  data_bits = 7; parity_enabled = true; parity_even = true; break;
        case UART_FORMAT_7O1:  data_bits = 7; parity_enabled = true; parity_even = false; break;
        case UART_FORMAT_8N1:  data_bits = 8; break;
        case UART_FORMAT_8N2:  data_bits = 8; stop_bits = 2; break;
        case UART_FORMAT_8E1:  data_bits = 8; parity_enabled = true; parity_even = true; break;
        case UART_FORMAT_8O1:  data_bits = 8; parity_enabled = true; parity_even = false; break;
        case UART_FORMAT_9N1:  data_bits = 9; break;
        default: return -1;
    }

    memset(frame_out, 0, sizeof(*frame_out));
    frame_out->data = data & ((1 << data_bits) - 1);
    frame_out->data_bits_count = data_bits;

    /* Build frame bits */
    uint16_t frame = 0;
    /* Start bit = 0 */
    uint8_t bit_pos = 0;
    /* Data bits, LSB first */
    for (uint8_t i = 0; i < data_bits; i++) {
        if (data & (1 << i)) {
            frame |= (1 << (bit_pos + 1));
        }
        bit_pos++;
    }
    bit_pos++; /* account for start bit */
    frame_out->num_bits = 1 + data_bits;

    /* Parity bit */
    if (parity_enabled) {
        bool parity_val;
        parity_type_t ptype = parity_even ? PARITY_EVEN : PARITY_ODD;
        uart_calculate_parity(frame_out->data, data_bits, ptype, &parity_val);
        if (parity_val) {
            frame |= ((uint16_t)1 << bit_pos);
        }
        frame_out->parity_type = ptype;
        frame_out->num_bits++;
        bit_pos++;
    } else {
        frame_out->parity_type = PARITY_NONE;
    }

    /* Stop bit(s) = 1 */
    for (uint8_t i = 0; i < stop_bits; i++) {
        frame |= ((uint16_t)1 << bit_pos);
        bit_pos++;
        frame_out->num_bits++;
    }

    frame_out->frame_bits = frame;
    frame_out->start_bit_valid = true;
    frame_out->stop_bit_valid = true;
    frame_out->parity_valid = true;
    frame_out->framing_error = false;
    frame_out->parity_error = false;
    return 0;
}

/*===========================================================================
 * L5 -- Frame Parsing Algorithm
 *===========================================================================*/

int uart_parse_frame(uint16_t raw_bits, uint8_t num_bits, parity_type_t parity,
                      uart_frame_desc_t *frame_out)
{
    /* L5: Parse a raw UART frame bit sequence.
     *
     * Steps:
     * 1. Check start bit = 0
     * 2. Extract data bits (LSB first)
     * 3. Check parity (if enabled)
     * 4. Check stop bit(s) = 1
     * 5. Report framing/parity errors
     */
    if (!frame_out || num_bits < 3) return -1;
    memset(frame_out, 0, sizeof(*frame_out));
    frame_out->frame_bits = raw_bits;
    frame_out->num_bits = num_bits;

    /* Bit 0 = start bit (should be 0) */
    bool start_bit = (raw_bits & 0x01) != 0;
    frame_out->start_bit_valid = !start_bit;
    if (start_bit) {
        frame_out->framing_error = true;
    }

    /* Determine data bits count:
     * With parity: num_bits = 1(start) + N(data) + 1(parity) + stop
     * Without parity: num_bits = 1(start) + N(data) + stop
     * Stop bits could be 1 or 2.
     */
    uint8_t total_overhead = 2; /* start + at least 1 stop */
    if (parity != PARITY_NONE) total_overhead += 1;
    frame_out->data_bits_count = num_bits - total_overhead;
    if (frame_out->data_bits_count > UART_MAX_DATA_BITS) {
        /* Maybe 2 stop bits */
        frame_out->data_bits_count = num_bits - total_overhead - 1;
    }
    frame_out->parity_type = parity;

    /* Extract data bits (bits 1 to 1+data_bits-1, LSB first) */
    uint8_t data = 0;
    for (uint8_t i = 0; i < frame_out->data_bits_count; i++) {
        if (raw_bits & ((uint16_t)1 << (i + 1))) {
            data |= (1 << i);
        }
    }
    frame_out->data = data;

    /* Check parity if enabled */
    if (parity != PARITY_NONE) {
        uint8_t parity_pos = 1 + frame_out->data_bits_count;
        bool received_parity = (raw_bits >> parity_pos) & 0x01;
        uart_check_parity(data, frame_out->data_bits_count,
                          received_parity, parity,
                          &frame_out->parity_valid);
        frame_out->parity_error = !frame_out->parity_valid;
    } else {
        frame_out->parity_valid = true;
    }

    /* Check stop bit (last bit should be 1) */
    uint8_t stop_pos = num_bits - 1;
    bool stop_bit = (raw_bits >> stop_pos) & 0x01;
    frame_out->stop_bit_valid = stop_bit;
    if (!stop_bit) {
        frame_out->framing_error = true;
    }

    return 0;
}

/*===========================================================================
 * L5 -- Parity Generation and Checking
 *===========================================================================*/

int uart_calculate_parity(uint16_t data_bits, uint8_t bit_count,
                           parity_type_t type, bool *parity_out)
{
    /* L5: Parity generation algorithm.
     *
     * Even parity: parity bit = XOR of all data bits
     *   (makes total number of 1's even)
     * Odd parity: parity bit = NOT(XOR of all data bits)
     *   (makes total number of 1's odd)
     * Mark parity: parity bit = always 1
     * Space parity: parity bit = always 0
     *
     * Algorithm complexity: O(n) where n = bit_count
     * Uses bitwise XOR reduction which compiles to efficient code.
     */
    if (!parity_out) return -1;
    if (bit_count == 0 || bit_count > 16) return -1;

    /* Compute XOR of all data bits */
    uint16_t masked = data_bits & ((1 << bit_count) - 1);
    uint8_t xor_result = 0;
    for (uint8_t i = 0; i < bit_count; i++) {
        xor_result ^= ((masked >> i) & 0x01);
    }

    switch (type) {
        case PARITY_EVEN:
            *parity_out = (xor_result != 0);  /* Set parity to make 1's count even */
            break;
        case PARITY_ODD:
            *parity_out = (xor_result == 0);  /* Set parity to make 1's count odd */
            break;
        case PARITY_MARK:
            *parity_out = true;
            break;
        case PARITY_SPACE:
            *parity_out = false;
            break;
        case PARITY_NONE:
        default:
            *parity_out = false;
            break;
    }
    return 0;
}

int uart_check_parity(uint16_t data_bits, uint8_t bit_count,
                       bool received_parity, parity_type_t type,
                       bool *valid_out)
{
    /* L5: Parity verification algorithm.
     *
     * For even parity: total 1's in (data + parity) must be even.
     * For odd parity: total 1's in (data + parity) must be odd.
     *
     * This is the receiver-side check complementing the generator above.
     *
     * Algorithm: O(n) bit-count plus one comparison.
     */
    if (!valid_out) return -1;
    if (bit_count == 0 || bit_count > 16) return -1;

    if (type == PARITY_NONE) {
        *valid_out = true;
        return 0;
    }
    if (type == PARITY_MARK) {
        *valid_out = received_parity;
        return 0;
    }
    if (type == PARITY_SPACE) {
        *valid_out = !received_parity;
        return 0;
    }

    /* Count 1's in data */
    uint16_t masked = data_bits & ((1 << bit_count) - 1);
    uint8_t ones_count = 0;
    for (uint8_t i = 0; i < bit_count; i++) {
        ones_count += ((masked >> i) & 0x01);
    }
    /* Add parity bit */
    ones_count += received_parity ? 1 : 0;

    if (type == PARITY_EVEN) {
        *valid_out = (ones_count % 2 == 0);
    } else { /* PARITY_ODD */
        *valid_out = (ones_count % 2 == 1);
    }
    return 0;
}

/*===========================================================================
 * L3 -- Bit Timing Mathematics
 *===========================================================================*/

int uart_compute_bit_timing(uint32_t baud_rate, double clock_freq_hz,
                             uart_bit_timing_t *timing_out)
{
    /* L3: Compute UART bit timing parameters.
     *
     * Bit period: T_bit = 1/baud_rate
     * For 16x oversampling: sample_period = T_bit/16
     *
     * Clock error analysis (L4: Nyquist sampling for bit detection):
     * The receiver samples at nominally 16x the baud rate.
     * Clock mismatch between transmitter and receiver causes
     * the sampling point to drift over the frame.
     *
     * Max drift after N bits: N * (clock_error_percent/100) * T_bit
     * The sample must still fall within the correct bit period.
     * With 16x oversampling, we sample at the center of the bit
     * (sample 8 of 16), giving ~0.5 * T_bit margin on each side.
     *
     * Acceptable for: max_drift < 0.5 * T_bit
     * => N * error < 0.5 => error < 0.5/N
     * For 11-bit frame (worst case): error < 0.5/11 = 4.5%
     */
    if (baud_rate == 0 || !timing_out) return -1;
    memset(timing_out, 0, sizeof(*timing_out));

    timing_out->baud_rate = baud_rate;
    timing_out->bit_period_ns = 1e9 / (double)baud_rate;
    timing_out->sample_period_ns = timing_out->bit_period_ns / UART_OVERSAMPLING_RATE;

    if (clock_freq_hz > 0.0) {
        /* Expected division ratio for baud rate generation */
        double ideal_div = clock_freq_hz / (double)baud_rate;
        double actual_div = round(ideal_div);
        double actual_rate = clock_freq_hz / actual_div;
        timing_out->clock_error_percent =
            fabs(actual_rate - baud_rate) / baud_rate * 100.0;
    } else {
        timing_out->clock_error_percent = 0.0;
    }

    /* Max drift over a worst-case 12-bit frame */
    timing_out->max_drift_ns = UART_MAX_FRAME_BITS *
        (timing_out->clock_error_percent / 100.0) * timing_out->bit_period_ns;
    timing_out->within_tolerance =
        (timing_out->clock_error_percent < UART_BAUD_TOLERANCE_PERCENT);

    return 0;
}

/*===========================================================================
 * L5 -- Oversampling Buffer with Majority Voting
 *===========================================================================*/

void uart_sample_buffer_clear(uart_sample_buffer_t *buf)
{
    if (!buf) return;
    memset(buf, 0, sizeof(*buf));
}

int uart_sample_buffer_add(uart_sample_buffer_t *buf, uint8_t sample)
{
    /* L5: Add a sample to the oversampling buffer.
     *
     * For 16x oversampling, we collect 16 samples per bit.
     * The hardware typically samples at the middle 3 of the 16
     * and uses majority voting.
     */
    if (!buf) return -1;
    if (buf->sample_count >= 16) return -1;
    buf->samples[buf->sample_count] = (sample != 0) ? 1 : 0;
    buf->sample_count++;
    return 0;
}

bool uart_sample_buffer_vote(const uart_sample_buffer_t *buf)
{
    /* L5: Majority-vote algorithm for 16x oversampled bit detection.
     *
     * Uses the middle 3 of 16 samples (samples 7, 8, 9).
     * The vote is the majority of these 3 samples.
     * This provides noise immunity against isolated glitches:
     * a single corrupted sample cannot flip the majority.
     *
     * L4: Nyquist principle — sampling at 16x the bit rate provides
     * significant oversampling margin for reliable detection.
     * The effective detection SNR improves by ~6 dB compared to
     * single-sample detection at the bit center.
     */
    if (!buf || buf->sample_count < 3) return false;

    /* For 16 samples, middle 3 are indices 6, 7, 8 */
    uint8_t mid_start = (buf->sample_count >= 16) ? 6 :
                         buf->sample_count / 2 - 1;
    if (mid_start > buf->sample_count - 3) {
        mid_start = buf->sample_count - 3;
    }

    uint8_t ones = 0;
    for (uint8_t i = 0; i < 3; i++) {
        ones += buf->samples[mid_start + i];
    }
    /* Majority: at least 2 of 3 must be 1 */
    return (ones >= 2);
}

/*===========================================================================
 * L5 -- Auto-Baud Detection Algorithm
 *===========================================================================*/

uint32_t uart_detect_baud_rate(const double *pulse_widths_ns, uint8_t count,
                                uart_auto_baud_t *result_out)
{
    /* L5: Auto-baud rate detection algorithm.
     *
     * Principle: Measure the shortest pulse width in a known pattern
     * (typically 0x55 = 01010101 binary, which has the most transitions).
     *
     * The shortest pulse width corresponds to one bit period.
     * baud_rate = 1 / shortest_pulse_width
     *
     * Algorithm:
     * 1. Collect pulse width measurements
     * 2. Find the minimum pulse width (should be 1 bit)
     * 3. Map to closest standard baud rate
     * 4. Calculate confidence based on how well measurements cluster
     *    around integer multiples of the bit period
     *
     * Reference: "UART Auto-Baud Detection" - Microchip AN712
     */
    if (!pulse_widths_ns || count < 2 || !result_out) return 0;
    memset(result_out, 0, sizeof(*result_out));

    /* Find minimum pulse width (should be 1 bit time) */
    double min_width = pulse_widths_ns[0];
    for (uint8_t i = 1; i < count; i++) {
        if (pulse_widths_ns[i] < min_width) {
            min_width = pulse_widths_ns[i];
        }
    }

    if (min_width <= 0.0) return 0;

    /* Estimate baud rate from min pulse width */
    double estimated_rate = 1e9 / min_width;
    uint32_t closest_rate;
    uart_closest_standard_baud((uint32_t)estimated_rate, &closest_rate);

    result_out->measured_bit_period_ns = min_width;
    result_out->detected_baud_rate = closest_rate;

    /* Confidence: check how many pulse widths are integer multiples
     * of the detected bit period */
    double detected_period = 1e9 / (double)closest_rate;
    int matches = 0;
    for (uint8_t i = 0; i < count; i++) {
        double ratio = pulse_widths_ns[i] / detected_period;
        double nearest_int = round(ratio);
        double error = fabs(ratio - nearest_int);
        if (error < 0.15) {  /* Within 15% of integer multiple */
            matches++;
        }
    }
    result_out->confidence_percent = 100.0 * (double)matches / (double)count;
    result_out->detection_successful = (result_out->confidence_percent > 75.0);

    return closest_rate;
}

/*===========================================================================
 * L1 -- Format Information Utilities
 *===========================================================================*/

int uart_format_info(uart_format_t format, uint8_t *data_bits_out,
                      bool *parity_out, bool *parity_even_out,
                      uint8_t *stop_bits_out)
{
    if (!data_bits_out || !parity_out || !parity_even_out || !stop_bits_out)
        return -1;

    switch (format) {
        case UART_FORMAT_5N1: *data_bits_out=5; *parity_out=false; *stop_bits_out=1; break;
        case UART_FORMAT_6N1: *data_bits_out=6; *parity_out=false; *stop_bits_out=1; break;
        case UART_FORMAT_7N1: *data_bits_out=7; *parity_out=false; *stop_bits_out=1; break;
        case UART_FORMAT_7E1: *data_bits_out=7; *parity_out=true; *parity_even_out=true; *stop_bits_out=1; break;
        case UART_FORMAT_7O1: *data_bits_out=7; *parity_out=true; *parity_even_out=false; *stop_bits_out=1; break;
        case UART_FORMAT_8N1: *data_bits_out=8; *parity_out=false; *stop_bits_out=1; break;
        case UART_FORMAT_8N2: *data_bits_out=8; *parity_out=false; *stop_bits_out=2; break;
        case UART_FORMAT_8E1: *data_bits_out=8; *parity_out=true; *parity_even_out=true; *stop_bits_out=1; break;
        case UART_FORMAT_8O1: *data_bits_out=8; *parity_out=true; *parity_even_out=false; *stop_bits_out=1; break;
        case UART_FORMAT_9N1: *data_bits_out=9; *parity_out=false; *stop_bits_out=1; break;
        default: return -1;
    }
    return 0;
}

uint32_t uart_format_bits_per_byte(uart_format_t format)
{
    uint8_t data_bits;
    bool parity;
    bool parity_even;
    uint8_t stop_bits;
    if (uart_format_info(format, &data_bits, &parity, &parity_even, &stop_bits) != 0)
        return 0;
    uint32_t total = 1 + data_bits + stop_bits; /* start + data + stop */
    if (parity) total += 1;
    return total;
}

uint32_t uart_format_overhead_percent(uart_format_t format)
{
    uint32_t total = uart_format_bits_per_byte(format);
    if (total == 0) return 0;
    uint8_t data_bits;
    bool parity, parity_even;
    uint8_t stop_bits;
    uart_format_info(format, &data_bits, &parity, &parity_even, &stop_bits);
    uint32_t overhead_bits = total - data_bits;
    return (overhead_bits * 100) / total;
}

const char *uart_format_name(uart_format_t format)
{
    switch (format) {
        case UART_FORMAT_5N1: return "5N1";
        case UART_FORMAT_6N1: return "6N1";
        case UART_FORMAT_7N1: return "7N1";
        case UART_FORMAT_7E1: return "7E1";
        case UART_FORMAT_7O1: return "7O1";
        case UART_FORMAT_8N1: return "8N1";
        case UART_FORMAT_8N2: return "8N2";
        case UART_FORMAT_8E1: return "8E1";
        case UART_FORMAT_8O1: return "8O1";
        case UART_FORMAT_9N1: return "9N1";
        default: return "UNKNOWN";
    }
}

bool uart_is_break_condition(const uart_frame_desc_t *frame)
{
    /* L2: Break condition = data = 0x00 AND framing error (stop bit = 0).
     * This occurs when TX line is held in SPACE for > one frame time.
     */
    if (!frame) return false;
    return (frame->data == 0x00) && frame->framing_error;
}

void uart_stats_init(uart_stats_t *stats)
{
    if (!stats) return;
    memset(stats, 0, sizeof(*stats));
}

void uart_stats_record_tx(uart_stats_t *stats)
{
    if (stats) stats->frames_sent++;
}

void uart_stats_record_rx(uart_stats_t *stats, bool framing_error,
                           bool parity_error)
{
    if (!stats) return;
    stats->frames_received++;
    if (framing_error) stats->framing_errors++;
    if (parity_error) stats->parity_errors++;
    if (stats->frames_received > 0) {
        stats->frame_error_rate = (double)(stats->framing_errors +
            stats->parity_errors) / (double)stats->frames_received;
    }
}

double uart_baud_rate_error_percent(uint32_t nominal, uint32_t actual)
{
    /* L3: Baud rate error calculation.
     * error% = |actual - nominal| / nominal * 100
     */
    if (nominal == 0) return 100.0;
    return fabs((double)actual - (double)nominal) / (double)nominal * 100.0;
}

int uart_closest_standard_baud(uint32_t desired_rate,
                                uint32_t *standard_rate_out)
{
    if (!standard_rate_out) return -1;
    static const uint32_t standard_rates[] = {
        300, 600, 1200, 2400, 4800, 9600, 14400, 19200,
        28800, 38400, 57600, 76800, 115200, 230400, 460800, 921600
    };
    const int n = sizeof(standard_rates) / sizeof(standard_rates[0]);
    uint32_t best = standard_rates[0];
    double best_error = fabs((double)desired_rate - (double)best);
    for (int i = 1; i < n; i++) {
        double error = fabs((double)desired_rate - (double)standard_rates[i]);
        if (error < best_error) {
            best_error = error;
            best = standard_rates[i];
        }
    }
    *standard_rate_out = best;
    return 0;
}

int uart_generate_mid_bit_sample_points(uint32_t baud_rate,
                                         uint32_t oversampling,
                                         double *sample_times_ns_out,
                                         uint32_t *count_out)
{
    /* L5: Generate ideal sampling points for mid-bit detection.
     * For each bit in a 10-bit frame (8N1), the ideal sampling point
     * is at (n + 0.5) * T_bit from the start of the start bit.
     */
    if (baud_rate == 0 || oversampling == 0 || !sample_times_ns_out || !count_out)
        return -1;
    double t_bit = 1e9 / (double)baud_rate;
    uint32_t count = 0;
    /* Generate sample points for a 10-bit frame */
    for (uint32_t bit = 0; bit < 10 && count < 32; bit++) {
        sample_times_ns_out[count++] = (bit + 0.5) * t_bit;
    }
    *count_out = count;
    return 0;
}