/**
 * @file uart_frame.h
 * @brief UART asynchronous serial frame handling
 *
 * Knowledge coverage: L1 UART frame structure, L2 asynchronous signaling,
 *   L3 bit timing math, L4 Nyquist sampling for bit detection,
 *   L5 parity generation/checking, L5 auto-baud detection
 * Reference: "Serial Communications" - Axelson; "Embedded Systems" - Valvano
 */

#ifndef UART_FRAME_H
#define UART_FRAME_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* L1 DEFINITIONS -- UART Frame Structure */

/** Start bit is always SPACE (0), Stop bit is always MARK (1) */
#define UART_START_BIT       0x00
#define UART_STOP_BIT        0x01
#define UART_MIN_DATA_BITS   5
#define UART_MAX_DATA_BITS   9
#define UART_MAX_FRAME_BITS  12

/** Baud rate tolerance: 2% typical for 16x oversampling */
#define UART_BAUD_TOLERANCE_PERCENT  2.0

/** Oversampling ratio (16x = sample each bit 16 times) */
#define UART_OVERSAMPLING_RATE       16

/** Majority vote samples (odd for tie-breaking) */
#define UART_MAJORITY_VOTE_SAMPLES   3

/** Max frame drift fraction (0.4 bit periods with 16x oversampling) */
#define UART_MAX_FRAME_DRIFT_FRACTION 0.4

/** XON/XOFF flow control characters (software flow control) */
#define UART_XON  0x11
#define UART_XOFF 0x13

/** Maximum consecutive bit transitions in one byte (for auto-baud) */
#define UART_MAX_TRANSITIONS_PER_BYTE 8

/** Standard baud rates array */
#define UART_STANDARD_BAUD_COUNT     10

/* L1 Parity Types */

typedef enum {
    PARITY_NONE,
    PARITY_EVEN,
    PARITY_ODD,
    PARITY_MARK,
    PARITY_SPACE
} parity_type_t;

/* L1 Frame Format Enumeration */

typedef enum {
    UART_FORMAT_5N1,
    UART_FORMAT_6N1,
    UART_FORMAT_7N1,
    UART_FORMAT_7E1,
    UART_FORMAT_7O1,
    UART_FORMAT_8N1,
    UART_FORMAT_8N2,
    UART_FORMAT_8E1,
    UART_FORMAT_8O1,
    UART_FORMAT_9N1
} uart_format_t;

/* L1 Core Data Structures */

/** Single UART frame description */
typedef struct {
    uint16_t frame_bits;
    uint8_t  num_bits;
    uint8_t  data_bits_count;
    uint8_t  data;
    bool     start_bit_valid;
    bool     stop_bit_valid;
    bool     parity_valid;
    parity_type_t parity_type;
    bool     framing_error;
    bool     parity_error;
} uart_frame_desc_t;

/** Bit timing parameters
 *  L3: T_bit = 1/baud_rate, sample period = T_bit/16 */
typedef struct {
    double   bit_period_ns;
    double   sample_period_ns;
    uint32_t baud_rate;
    double   clock_error_percent;
    double   max_drift_ns;
    bool     within_tolerance;
} uart_bit_timing_t;

/** Oversampled bit buffer (16x oversampling with majority vote) */
typedef struct {
    uint8_t  samples[16];
    uint8_t  sample_count;
    uint8_t  majority_start;
    uint8_t  majority_count;
    bool     bit_value;
} uart_sample_buffer_t;

/** UART communication statistics */
typedef struct {
    uint64_t frames_sent;
    uint64_t frames_received;
    uint64_t framing_errors;
    uint64_t parity_errors;
    uint64_t overrun_errors;
    uint64_t break_detected;
    double   effective_baud_rate;
    double   frame_error_rate;
} uart_stats_t;

/** Auto-baud detection state
 *  L5: Auto-baud measures start bit or 0x55 pattern duration */
typedef struct {
    double   measured_bit_period_ns;
    uint32_t detected_baud_rate;
    double   confidence_percent;
    bool     detection_successful;
    uint32_t candidate_rates[10];
    uint32_t candidate_count;
} uart_auto_baud_t;

/* L5 ALGORITHMS -- API Declarations */

int  uart_build_frame(uint8_t data, uart_format_t format, uart_frame_desc_t *frame_out);
int  uart_parse_frame(uint16_t raw_bits, uint8_t num_bits, parity_type_t parity,
                       uart_frame_desc_t *frame_out);
int  uart_calculate_parity(uint16_t data_bits, uint8_t bit_count, parity_type_t type,
                            bool *parity_out);
int  uart_check_parity(uint16_t data_bits, uint8_t bit_count,
                        bool received_parity, parity_type_t type,
                        bool *valid_out);
int  uart_compute_bit_timing(uint32_t baud_rate, double clock_freq_hz,
                              uart_bit_timing_t *timing_out);
void uart_sample_buffer_clear(uart_sample_buffer_t *buf);
int  uart_sample_buffer_add(uart_sample_buffer_t *buf, uint8_t sample);
bool uart_sample_buffer_vote(const uart_sample_buffer_t *buf);
void uart_stats_init(uart_stats_t *stats);
void uart_stats_record_tx(uart_stats_t *stats);
void uart_stats_record_rx(uart_stats_t *stats, bool framing_error,
                           bool parity_error);
uint32_t uart_detect_baud_rate(const double *pulse_widths_ns, uint8_t count,
                                uart_auto_baud_t *result_out);
int  uart_format_info(uart_format_t format, uint8_t *data_bits_out,
                       bool *parity_out, bool *parity_even_out,
                       uint8_t *stop_bits_out);
uint32_t uart_format_bits_per_byte(uart_format_t format);
uint32_t uart_format_overhead_percent(uart_format_t format);
bool uart_is_break_condition(const uart_frame_desc_t *frame);
const char *uart_format_name(uart_format_t format);
int  uart_generate_mid_bit_sample_points(uint32_t baud_rate,
                                          uint32_t oversampling,
                                          double *sample_times_ns_out,
                                          uint32_t *count_out);
double uart_baud_rate_error_percent(uint32_t nominal, uint32_t actual);
int  uart_closest_standard_baud(uint32_t desired_rate,
                                 uint32_t *standard_rate_out);

#endif /* UART_FRAME_H */