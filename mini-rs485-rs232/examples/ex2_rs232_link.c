/**
 * @file ex2_rs232_link.c
 * @brief Example: RS-232 point-to-point link quality analysis
 *
 * L6 Canonical Problem: RS-232 cable length and voltage margin assessment
 * L7 Application: Industrial console/configuration port analysis
 *
 * This example demonstrates:
 * - RS-232 voltage level analysis for different variants
 * - Cable capacitance bandwidth limitation
 * - Maximum cable length vs baud rate tradeoff
 * - Link quality assessment with voltage margins
 *
 * Build: gcc -I../include ex2_rs232_link.c ../src/rs232_core.c -lm -o ex2
 */

#include <stdio.h>
#include <math.h>
#include "../include/rs232_core.h"

int main(void) {
    printf("========================================\n");
    printf("  RS-232 Link Quality Analysis\n");
    printf("  Industrial Console Port (L6/L7)\n");
    printf("========================================\n\n");

    /* Test different RS-232 voltage variants */
    rs232_variant_t variants[] = {
        RS232_VARIANT_STANDARD,
        RS232_VARIANT_LOW_VOLT,
        RS232_VARIANT_TTL
    };
    const char *variant_names[] = {"+/-12V Standard", "+/-5V Low-Voltage", "0/3.3V TTL"};

    printf("--- RS-232 Voltage Level Comparison ---\n");
    printf("%-20s | %8s | %8s\n", "Variant", "MARK(V)", "SPACE(V)");
    printf("---------------------+----------+----------\n");
    for (int i = 0; i < 3; i++) {
        double v_mark = rs232_logic_to_voltage_mark(true, variants[i]);
        double v_space = rs232_logic_to_voltage_space(false, variants[i]);
        printf("%-20s | %+8.1f | %+8.1f\n", variant_names[i], v_mark, v_space);
    }

    /* Cable analysis: how cable length limits baud rate */
    printf("\n--- Cable Length vs Baud Rate ---\n");
    rs232_cable_model_t cable;
    printf("%10s | %12s | %10s | %s\n", "Length(m)", "Cap(pF)", "Max Rate", "Quality");
    printf("-----------+--------------+------------+---------\n");

    double lengths[] = {1.0, 5.0, 10.0, 15.0};
    for (int i = 0; i < 4; i++) {
        rs232_cable_model_default(&cable, lengths[i]);
        double max_rate;
        rs232_calculate_max_rate(&cable, RS232_VARIANT_STANDARD, &max_rate);
        printf("%10.1f | %10.1f pF | %8.0f bps | %s\n",
               lengths[i], cable.total_capacitance_pf, max_rate,
               max_rate >= 9600 ? "GOOD" : "MARGINAL");
    }

    /* Signal level assessment */
    printf("\n--- RS-232 Signal Quality Assessment ---\n");
    rs232_signal_levels_t levels;
    rs232_init_signal_levels(&levels);
    levels.txd_voltage = -11.0;  /* Slightly degraded MARK */
    levels.rxd_voltage = 10.0;   /* Good SPACE */

    rs232_link_quality_t quality;
    rs232_assess_link_quality(&levels, RS232_VARIANT_STANDARD, &quality);
    printf("TXD noise margin (MARK):  %.1f mV\n", quality.noise_margin_mark_mv);
    printf("TXD noise margin (SPACE): %.1f mV\n", quality.noise_margin_space_mv);
    printf("Signal quality pass: %s\n", quality.signal_quality_pass ? "YES" : "NO");

    /* Framing analysis */
    printf("\n--- UART Framing Efficiency ---\n");
    rs232_framing_t formats[] = {
        {8, 1, false, false, false, false, 9600},
        {8, 1, true,  true,  false, false, 9600},
        {7, 1, true,  true,  false, false, 9600},
        {8, 2, false, false, true,  false, 9600}
    };
    const char *fmt_names[] = {"8N1", "8E1", "7E1", "8N2"};
    printf("%6s | %10s | %10s | %s\n", "Format", "Bits/Byte", "Time(ms)", "Efficiency");
    printf("-------+------------+------------+-----------\n");
    for (int i = 0; i < 4; i++) {
        uint32_t bits = rs232_framing_bits_per_byte(&formats[i]);
        double time_ms = rs232_framing_byte_time_ms(&formats[i]);
        double eff = rs232_framing_efficiency(&formats[i]) * 100.0;
        printf("%6s | %10u | %10.3f | %6.1f%%\n",
               fmt_names[i], bits, time_ms, eff);
    }

    printf("\nRS-232 link analysis complete.\n");
    return 0;
}
