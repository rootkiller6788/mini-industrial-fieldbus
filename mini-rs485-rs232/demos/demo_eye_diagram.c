/**
 * @file demo_eye_diagram.c
 * @brief Demo: RS-485 eye diagram waveform generator
 *
 * This demo generates a simulated RS-485 eye diagram waveform
 * showing the effects of cable length, noise, and termination
 * on signal quality.
 *
 * Build: gcc -I../include demo_eye_diagram.c ../src/line_driver.c ../src/rs485_core.c -lm -o demo_eye
 */
#include <stdio.h>
#include <math.h>
#include "../include/line_driver.h"
#include "../include/rs485_core.h"

int main(void) {
    printf("RS-485 Eye Diagram Generator Demo\n");
    printf("=================================\n\n");

    line_driver_model_t driver;
    line_driver_model_default(DRIVER_RS485_A_B, &driver);

    cable_segment_t cable;
    cable_segment_default(&cable, 50.0);

    printf("Driver: VOH=%.1fV VOL=%.1fV tr=%.1fns\n",
           driver.output_high_voltage, driver.output_low_voltage,
           driver.rise_time_ns);
    printf("Cable: %.1fm, Z0=%.1fOhm, t_pd=%.3fns/m\n",
           cable.length_m, cable.characteristic_impedance_ohm,
           cable.propagation_delay_ns_per_m);

    /* Simulate eye diagram at different baud rates */
    uint32_t rates[] = {9600, 115200, 460800};
    for (int r = 0; r < 3; r++) {
        double t_bit = 1e9 / (double)rates[r];
        printf("\nBaud rate: %u bps (T_bit = %.1f ns)\n", rates[r], t_bit);

        noise_environment_t env;
        noise_environment_default_industrial(&env);

        double noise_at_center = noise_environment_apply(&env, 0.0, t_bit/2000.0, NULL);

        /* Estimate eye opening */
        double tr_actual = line_driver_compute_rise_time(&driver, 100.0);
        double eye_h = (driver.output_high_voltage - driver.output_low_voltage)
                       * (1.0 - tr_actual / t_bit) * 1000.0;
        double eye_w = t_bit - tr_actual;
        double q = compute_eye_q_factor(eye_h, env.background_noise_rms_mv);
        double ber = estimate_ber_from_q_factor(q);

        printf("  Eye height: %.1f mV\n", eye_h);
        printf("  Eye width:  %.1f ns\n", eye_w);
        printf("  Q-factor:   %.2f\n", q);
        printf("  BER est:    %.2e\n", ber);
        printf("  Noise:      %.1f mV RMS\n", env.background_noise_rms_mv);

        double l_crit = cable_segment_critical_length(&cable, tr_actual);
        printf("  L_crit:     %.1f m\n", l_crit);
        printf("  Long line:  %s\n", (cable.length_m > l_crit) ? "YES" : "NO");
    }

    printf("\nDemo complete.\n");
    return 0;
}
