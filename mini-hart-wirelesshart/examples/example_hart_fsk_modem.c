/**
 * @file example_hart_fsk_modem.c
 * @brief Example: HART FSK Modem Simulation - L6, L7
 *
 * Demonstrates end-to-end HART FSK communication:
 *   1. Modulates a HART frame into FSK waveform samples
 *   2. Adds simulated noise
 *   3. Demodulates back to bytes
 *   4. Verifies the recovered frame
 *
 * This simulates the complete physical layer of a HART field instrument
 * transmitting process variable data over a 4-20 mA current loop.
 *
 * Application domain: Petrochemical plant pressure transmitter
 * monitoring a distillation column (L7).
 */

#include "hart_core.h"
#include "hart_fsk.h"
#include "hart_protocol.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define SAMPLE_RATE 9600.0
#define MAX_SAMPLES 100000

int main(void) {
    printf("=== HART FSK Modem Simulation ===\n");
    printf("Application: Distillation Column Pressure Monitoring\n");
    printf("Location: Houston Refinery, Unit 42\n\n");

    /* 1. Create a HART device (pressure transmitter) */
    hart_device_t transmitter;
    hart_device_init(&transmitter, 4);

    /* Configure as Emerson-style pressure transmitter */
    transmitter.unique_id.manufacturer_id = 0x26;   /* Emerson/Rosemount */
    transmitter.unique_id.device_type_code = 0x01;
    transmitter.unique_id.device_id = 0x0042ABCD;
    memcpy(transmitter.tag, "PT-4201", 7);
    memcpy(transmitter.descriptor, "COLUMN PRESSURE ", 16);

    /* Set process variable: 75.5 psi (mid-range for 0-150 psi transmitter) */
    hart_device_set_variable(&transmitter, 0, 75.5);  /* PV */
    hart_device_set_variable(&transmitter, 1, 185.2);  /* SV: temperature (F) */

    /* Compute loop current */
    double loop_ma = hart_eng_to_loop_current(75.5, 0.0, 150.0);
    printf("Process Value: %.1f psi\n", 75.5);
    printf("Loop Current: %.2f mA\n", loop_ma);

    /* 2. Build a HART request frame (master reads PV) */
    hart_frame_t request, response;
    hart_build_request_master(&request, 0, HART_CMD_READ_PV, NULL, 0, true);
    printf("\nRequest Frame: preamble=%d, cmd=%d, addr_len=%d, data_len=%d\n",
           request.preamble_count, request.command, request.address_len, request.data_len);

    /* 3. Modulate the frame to FSK waveform */
    hart_fsk_modulator_t mod;
    hart_fsk_modulator_init(&mod, SAMPLE_RATE);

    double *waveform = (double *)malloc(MAX_SAMPLES * sizeof(double));
    if (!waveform) { printf("Memory allocation failed\n"); return 1; }

    uint32_t num_samples = hart_fsk_modulate_frame(&mod, &request, waveform, MAX_SAMPLES);
    printf("FSK waveform: %u samples at %.0f Hz (%.1f ms)\n",
           num_samples, SAMPLE_RATE, num_samples * 1000.0 / SAMPLE_RATE);

    /* 4. Add simulated AWGN (SNR = 20 dB) */
    double signal_power = 0.0;
    uint32_t i;
    for (i = 0; i < num_samples; i++) {
        signal_power += waveform[i] * waveform[i];
    }
    signal_power /= num_samples;
    double noise_power = signal_power / 100.0;  /* SNR = 20 dB = 100x */
    double noise_std = sqrt(noise_power);

    /* Box-Muller transform for Gaussian noise */
    for (i = 0; i < num_samples; i++) {
        double u1 = (double)rand() / RAND_MAX;
        double u2 = (double)rand() / RAND_MAX;
        if (u1 < 1e-10) u1 = 1e-10;
        double noise = noise_std * sqrt(-2.0 * log(u1)) * cos(2.0 * M_PI * u2);
        waveform[i] += noise;
    }
    printf("Added AWGN: SNR = 20 dB, noise std = %.6f\n", noise_std);

    /* 5. Demodulate the noisy waveform */
    hart_fsk_demodulator_t demod;
    hart_fsk_demodulator_init(&demod, SAMPLE_RATE);

    uint32_t bytes_decoded = 0;
    uint8_t decoded_data[256];

    for (i = 0; i < num_samples; i++) {
        hart_fsk_demodulate_sample(&demod, waveform[i]);

        if (demod.state == FSK_DEMOD_DATA_DECODE && demod.byte_index > 0) {
            fsk_demod_byte_t db = hart_fsk_get_decoded_byte(&demod);
            if (db.valid && bytes_decoded < 255) {
                decoded_data[bytes_decoded++] = db.byte_value;
            }
        }

        if (hart_fsk_frame_ready(&demod)) break;
    }

    printf("Bytes decoded: %u\n", bytes_decoded);
    printf("Carrier detected: %s\n", hart_fsk_carrier_detect(&demod) ? "YES" : "NO");

    /* 6. Verify the decoded frame */
    hart_frame_t recovered;
    if (bytes_decoded >= 5) {
        bool ok = hart_deserialize_frame(decoded_data, bytes_decoded, &recovered);
        printf("Frame deserialized: %s\n", ok ? "OK" : "FAIL");
        if (ok) {
            printf("  Command: %d\n", recovered.command);
            printf("  Checksum valid: %s\n",
                   hart_verify_checksum(&recovered) ? "YES" : "NO");
        }
    }

    /* 7. Dispatch command and get response */
    hart_device_session_t session;
    hart_session_init(&session);
    memcpy(&session.device, &transmitter, sizeof(hart_device_t));

    uint8_t rc = hart_dispatch_command(&session, &request, &response);
    printf("\nCommand dispatch result: RC=%d (0=success)\n", rc);
    if (rc == HART_RC_SUCCESS) {
        double pv_value;
        memcpy(&pv_value, &response.data[0], 8);
        printf("  PV from response: %.2f\n", pv_value);
    }

    free(waveform);

    printf("\n=== Simulation Complete ===\n");
    printf("Refinery distillation column pressure: NOMINAL\n");
    return 0;
}
