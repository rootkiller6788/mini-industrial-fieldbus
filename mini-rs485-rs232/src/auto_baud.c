/**
 * @file auto_baud.c
 * @brief Automatic baud rate detection for RS-232/RS-485
 *
 * Implements: L5 automatic baud rate detection algorithm,
 *   L6 edge-timing measurement, L7 industrial plug-and-play communication
 *
 * Reference: "UART Auto-Baud Detection" - Microchip AN712;
 *            "Automatic Baud Rate Detection" - NXP AN10661
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

/*===========================================================================
 * L1 -- Standard Baud Rates
 *===========================================================================*/

/** Global list of standard baud rates for auto-detection */
static const uint32_t standard_baud_rates[] = {
    300, 600, 1200, 2400, 4800, 9600, 14400, 19200,
    28800, 38400, 57600, 76800, 115200, 230400, 460800, 921600
};

#define STANDARD_BAUD_COUNT \
    (sizeof(standard_baud_rates) / sizeof(standard_baud_rates[0]))

/*===========================================================================
 * L5 -- Edge Timing Measurement
 *===========================================================================*/

typedef struct {
    double   edge_times_ns[32];
    uint8_t  edge_count;
    double   first_edge_ns;
    bool     measuring;
} edge_capture_t;

void edge_capture_init(edge_capture_t *ec)
{
    /* Initialize edge capture state machine for auto-baud detection.
     *
     * The receiver monitors the RX line for transitions and records
     * the time of each edge. From the edge timing, the shortest
     * interval between edges represents one bit period.
     */
    if (!ec) return;
    memset(ec, 0, sizeof(*ec));
}

int edge_capture_record(edge_capture_t *ec, double time_ns, bool rising)
{
    (void)rising;  /* Reserved: distinguish rising vs falling edge timing */
    /* L5: Record a signal edge for timing analysis.
     *
     * When the line transitions (rising or falling), we record
     * the timestamp. Consecutive edge times give pulse widths.
     *
     * For 0x55 (01010101), each bit has a transition, giving
     * the most timing information for auto-baud detection.
     */
    if (!ec) return -1;
    if (ec->edge_count >= 32) return -1;

    ec->edge_times_ns[ec->edge_count] = time_ns;
    if (ec->edge_count == 0) {
        ec->first_edge_ns = time_ns;
        ec->measuring = true;
    }
    ec->edge_count++;
    return (int)ec->edge_count;
}

/*===========================================================================
 * L5 -- Pulse Width Extraction
 *===========================================================================*/

int extract_pulse_widths(const edge_capture_t *ec,
                          double *pulse_widths_ns_out,
                          uint8_t max_widths)
{
    /* L5: Extract inter-edge intervals (pulse widths) from captured edges.
     *
     * Pulse width[i] = edge_time[i+1] - edge_time[i]
     *
     * For 0x55 pattern: pulse widths should all be ~1 bit period.
     * For other patterns: pulse widths will be integer multiples
     * of the bit period.
     */
    if (!ec || !pulse_widths_ns_out || ec->edge_count < 2) return -1;
    uint8_t count = ec->edge_count - 1;
    if (count > max_widths) count = max_widths;
    for (uint8_t i = 0; i < count; i++) {
        pulse_widths_ns_out[i] = ec->edge_times_ns[i + 1] - ec->edge_times_ns[i];
    }
    return (int)count;
}

/*===========================================================================
 * L5 -- Baud Rate Detection Algorithms
 *===========================================================================*/

uint32_t detect_baud_from_min_pulse(const double *pulse_widths_ns,
                                     uint8_t count)
{
    /* L5: Baud rate detection by minimum pulse width.
     *
     * The narrowest pulse in the captured sequence equals
     * one bit period. This works best for 0x55 pattern
     * where every pulse is one bit wide.
     *
     * Algorithm:
     * 1. Find minimum pulse width
     * 2. Compute baud = 1e9 / min_width
     * 3. Round to nearest standard baud rate
     */
    if (!pulse_widths_ns || count == 0) return 0;

    double min_width = pulse_widths_ns[0];
    for (uint8_t i = 1; i < count; i++) {
        if (pulse_widths_ns[i] < min_width && pulse_widths_ns[i] > 0.0) {
            min_width = pulse_widths_ns[i];
        }
    }

    if (min_width <= 0.0) return 0;
    double baud = 1e9 / min_width;

    /* Find closest standard rate */
    uint32_t closest = standard_baud_rates[0];
    double min_error = fabs(baud - (double)closest);
    for (uint32_t i = 1; i < STANDARD_BAUD_COUNT; i++) {
        double err = fabs(baud - (double)standard_baud_rates[i]);
        if (err < min_error) {
            min_error = err;
            closest = standard_baud_rates[i];
        }
    }

    /* Reject if error is too large (>5%) */
    if (min_error / baud > 0.05) return 0;
    return closest;
}

uint32_t detect_baud_from_histogram(const double *pulse_widths_ns,
                                     uint8_t count)
{
    /* L5: Histogram-based baud rate detection.
     *
     * For arbitrary data patterns (not just 0x55), build a
     * histogram of pulse widths and find the fundamental period.
     *
     * Pulse widths will cluster around multiples of the bit period:
     * cluster_1x, cluster_2x, cluster_3x, ...
     * The smallest cluster center is the bit period.
     *
     * This method is more robust than min-pulse detection but
     * requires more edges (minimum ~20 edges for reliable detection).
     */
    if (!pulse_widths_ns || count < 5) return 0;

    /* Simple approach: compute mean of smallest cluster */
    double sum = 0.0;
    uint8_t n = 0;
    double min_width = pulse_widths_ns[0];
    for (uint8_t i = 0; i < count; i++) {
        if (pulse_widths_ns[i] < min_width * 1.5) {
            sum += pulse_widths_ns[i];
            n++;
        }
    }

    if (n == 0) return 0;
    double avg_width = sum / (double)n;
    double baud = 1e9 / avg_width;

    /* Find closest standard rate */
    uint32_t closest = standard_baud_rates[0];
    double min_error = fabs(baud - (double)closest);
    for (uint32_t i = 1; i < STANDARD_BAUD_COUNT; i++) {
        double err = fabs(baud - (double)standard_baud_rates[i]);
        if (err < min_error) {
            min_error = err;
            closest = standard_baud_rates[i];
        }
    }

    if (min_error / baud > 0.05) return 0;
    return closest;
}

/*===========================================================================
 * L5 -- Start Bit Timing Detection
 *===========================================================================*/

uint32_t detect_baud_from_start_bit(double start_bit_width_ns)
{
    /* L5: Detect baud rate from start bit duration only.
     *
     * The start bit is always exactly 1 bit period wide.
     * By measuring its duration precisely, we can determine
     * the baud rate without needing a full data pattern.
     *
     * This is the simplest auto-baud method but requires
     * accurate timing of a single bit.
     *
     * Timing accuracy: to distinguish 115200 (8.68 us) from
     * 57600 (17.36 us), need ~1 us timing resolution.
     */
    if (start_bit_width_ns <= 0.0) return 0;
    double baud = 1e9 / start_bit_width_ns;

    uint32_t closest = standard_baud_rates[0];
    double min_error = fabs(baud - (double)closest);
    for (uint32_t i = 1; i < STANDARD_BAUD_COUNT; i++) {
        double err = fabs(baud - (double)standard_baud_rates[i]);
        if (err < min_error) {
            min_error = err;
            closest = standard_baud_rates[i];
        }
    }

    if (min_error / baud > 0.05) return 0;
    return closest;
}

/*===========================================================================
 * L6 -- Complete Auto-Baud Sequence
 *===========================================================================*/

typedef struct {
    uint32_t detected_baud;
    double   confidence;
    uint8_t  method;  /* 0=min_pulse, 1=histogram, 2=start_bit */
    bool     success;
} auto_baud_result_t;

int auto_baud_detect(const double *pulse_widths_ns, uint8_t count,
                      double start_bit_ns,
                      auto_baud_result_t *result)
{
    /* L6: Complete auto-baud detection combining multiple methods.
     *
     * This is the canonical auto-baud sequence used in industrial
     * RS-485 devices that support plug-and-play fieldbus.
     *
     * Method priority:
     * 1. If 0x55 pattern detected (all pulses ~equal), use min-pulse
     * 2. If many edges captured, use histogram method
     * 3. Fall back to start bit timing
     *
     * L7: Auto-baud is critical for industrial IoT applications
     * where field devices may be configured at different baud rates
     * and manual configuration is impractical.
     */
    if (!result) return -1;
    memset(result, 0, sizeof(*result));

    uint32_t baud = 0;

    /* Try method 1: min pulse from 0x55 pattern */
    if (pulse_widths_ns && count >= 8) {
        baud = detect_baud_from_min_pulse(pulse_widths_ns, count);
        if (baud > 0) {
            result->method = 1;
            result->confidence = 0.95;
        }
    }

    /* Try method 2: histogram */
    if (baud == 0 && pulse_widths_ns && count >= 16) {
        baud = detect_baud_from_histogram(pulse_widths_ns, count);
        if (baud > 0) {
            result->method = 2;
            result->confidence = 0.80;
        }
    }

    /* Try method 3: start bit only */
    if (baud == 0 && start_bit_ns > 0.0) {
        baud = detect_baud_from_start_bit(start_bit_ns);
        if (baud > 0) {
            result->method = 3;
            result->confidence = 0.65;
        }
    }

    result->detected_baud = baud;
    result->success = (baud > 0);
    return result->success ? 0 : -1;
}

/*===========================================================================
 * L7 -- Industrial Auto-Configuration
 *===========================================================================*/

void auto_baud_generate_sync_pattern(uint8_t *buffer, uint8_t buffer_size)
{
    /* L7: Generate the auto-baud synchronization pattern (0x55).
     *
     * 0x55 = 0b01010101 has the maximum number of transitions
     * (one per bit), providing the richest timing information
     * for baud rate detection.
     *
     * Industrial devices transmit this pattern at the start of
     * a "auto-config" sequence so the master can determine the
     * slave's baud rate.
     */
    if (!buffer || buffer_size == 0) return;
    for (uint8_t i = 0; i < buffer_size; i++) {
        buffer[i] = 0x55;
    }
}

int auto_baud_validate_rate(uint32_t detected_baud, uint32_t expected_baud,
                             double *error_percent_out)
{
    /* L7: Validate auto-baud detection result against expected rate.
     *
     * In industrial settings, after auto-detection, the master
     * typically sends a known command to verify the detected rate
     * is correct.
     */
    if (detected_baud == 0 || expected_baud == 0) return -1;
    double error = fabs((double)detected_baud - (double)expected_baud)
                   / (double)expected_baud * 100.0;
    if (error_percent_out) *error_percent_out = error;
    return (error < 3.0) ? 0 : -1;
}