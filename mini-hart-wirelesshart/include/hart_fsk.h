#ifndef HART_FSK_H
#define HART_FSK_H

/**
 * @file hart_fsk.h
 * @brief HART FSK Modulation and Demodulation (Bell 202) - L3, L4, L5
 *
 * Bell 202 FSK used by HART:
 *   - Mark  (logical 1): 1200 Hz
 *   - Space (logical 0): 2200 Hz
 *   - Bit rate: 1200 bps
 *   - Amplitude: 0.5 mA peak-to-peak on 4-20 mA loop
 *
 * L3 - Mathematical Structures: CPFSK signal model, Goertzel DFT,
 *      Costas PLL, matched filter detection.
 * L4 - Fundamental Laws: Nyquist sampling (fs >= 4400 Hz minimum),
 *      Shannon-Hartley FSK capacity bound.
 * L5 - Algorithms: Goertzel tone detection, non-coherent demod,
 *      PLL-based coherent demod, zero-crossing detection,
 *      carrier detect via preamble correlation.
 *
 * @see Proakis & Salehi, Digital Communications (2008) Sec 5.3
 * @see Oppenheim & Schafer, DSP (2010) Ch 10
 */

#include "hart_core.h"
#include <math.h>
#include <string.h>

/* CPFSK signal: s(t) = A*cos(2*pi*f_c*t + 2*pi*df * integral(m(tau) dtau))
 * f_c = 1700 Hz, df = 500 Hz, modulation index h = 2*df/Rb = 0.833 */

typedef struct { double i; double q; } fsk_complex_sample_t;

typedef enum {
    FSK_MOD_IDLE,
    FSK_MOD_PREAMBLE,
    FSK_MOD_TRANSMITTING,
    FSK_MOD_COMPLETE
} fsk_mod_state_t;

typedef enum {
    FSK_DEMOD_CARRIER_SEARCH,
    FSK_DEMOD_PREAMBLE_DETECT,
    FSK_DEMOD_DATA_DECODE,
    FSK_DEMOD_FRAME_READY,
    FSK_DEMOD_ERROR
} fsk_demod_state_t;

/** FSK modulator with continuous-phase DDS */
typedef struct {
    hart_fsk_params_t params;
    fsk_mod_state_t   state;
    double            phase_accum;
    double            phase_per_sample_mark;
    double            phase_per_sample_space;
    uint32_t          sample_count;
    uint32_t          bit_count;
    uint8_t           current_bit;
    uint32_t          total_bits;
    /* Byte-level framing state */
    uint8_t           byte_shift_reg;
    uint8_t           byte_bits_sent;
    uint8_t           parity_accum;
} hart_fsk_modulator_t;

/** FSK demodulator with dual Goertzel filters */
typedef struct {
    hart_fsk_params_t params;
    fsk_demod_state_t state;
    /* Goertzel filter state for mark (1200 Hz) */
    double goertzel_coeff_mark;
    double goertzel_s0_mark, goertzel_s1_mark, goertzel_s2_mark;
    /* Goertzel filter state for space (2200 Hz) */
    double goertzel_coeff_space;
    double goertzel_s0_space, goertzel_s1_space, goertzel_s2_space;
    /* Bit timing and carrier detect */
    uint32_t carrier_detect_count;
    uint32_t carrier_detect_threshold;
    uint32_t sample_count;
    uint32_t samples_per_bit;
    uint8_t  shift_reg;
    uint8_t  bit_count;
    uint8_t  byte_buffer[256];
    uint32_t byte_index;
    bool     preamble_found;
    uint8_t  preamble_bytes_found;
    /* Zero-crossing detector */
    double   last_sample;
    uint32_t zero_cross_period;
    uint32_t zero_cross_count;
    /* Bit timing recovery */
    double   bit_timing_error;
    uint32_t sample_in_bit;
    /* Decoded frame ready flag */
    bool     frame_ready;
    uint32_t frame_byte_count;
} hart_fsk_demodulator_t;

/** Decoded byte with confidence metric */
typedef struct {
    uint8_t  byte_value;
    double   confidence;
    double   timing_error;
    bool     valid;
} fsk_demod_byte_t;

/* Modulator API */
void hart_fsk_modulator_init(hart_fsk_modulator_t *mod, double sample_rate);
double hart_fsk_modulate_sample(hart_fsk_modulator_t *mod, int bit);
uint32_t hart_fsk_modulate_byte(hart_fsk_modulator_t *mod, uint8_t byte,
                                 double *buf, uint32_t max_samples);
uint32_t hart_fsk_modulate_frame(hart_fsk_modulator_t *mod,
                                  const hart_frame_t *frame,
                                  double *buf, uint32_t max_samples);

/* Demodulator API */
void hart_fsk_demodulator_init(hart_fsk_demodulator_t *demod, double sample_rate);
void hart_fsk_demodulate_sample(hart_fsk_demodulator_t *demod, double sample);
fsk_demod_byte_t hart_fsk_get_decoded_byte(hart_fsk_demodulator_t *demod);
bool hart_fsk_carrier_detect(hart_fsk_demodulator_t *demod);
bool hart_fsk_frame_ready(const hart_fsk_demodulator_t *demod);

/* Algorithm functions */
double hart_goertzel_magnitude(const double *samples, uint32_t num_samples,
                                double target_freq, double sample_rate);
int hart_fsk_symbol_decision(double mark_energy, double space_energy,
                              double *confidence);
double hart_pll_demod_sample(double sample, double *phase_acc, double *freq_est,
                              double loop_bw, double sample_rate);

/* BER estimation (L4 - theoretical verification) */
double hart_fsk_ber_noncoherent(double eb_n0_db);
double hart_fsk_ber_coherent(double eb_n0_db);
double hart_fsk_estimate_ebn0(double signal_energy, double noise_energy);

#endif /* HART_FSK_H */
