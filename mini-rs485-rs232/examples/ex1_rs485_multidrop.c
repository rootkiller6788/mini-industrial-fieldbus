/**
 * @file ex1_rs485_multidrop.c
 * @brief Example: RS-485 multi-drop bus with 5 nodes
 *
 * L6 Canonical Problem: RS-485 multi-drop industrial sensor network
 *
 * This example demonstrates:
 * - Bus initialization with RS-485 physical parameters
 * - Adding multiple sensor nodes with different unit loads
 * - Bus loading budget calculation
 * - Signal integrity assessment via eye diagram
 * - Termination and fail-safe biasing verification
 *
 * Build: gcc -I../include ex1_rs485_multidrop.c ../src/rs485_core.c -lm -o ex1
 */

#include <stdio.h>
#include <math.h>
#include "../include/rs485_core.h"

int main(void) {
    printf("========================================\n");
    printf("  RS-485 Multi-Drop Bus Simulation\n");
    printf("  Industrial Sensor Network (L6/L7)\n");
    printf("========================================\n\n");

    /* Initialize a 200m RS-485 bus with capacity for 32 nodes */
    rs485_bus_t bus;
    if (rs485_bus_init(&bus, 200.0, 32) != 0) {
        printf("ERROR: Failed to initialize bus\n");
        return 1;
    }
    printf("Bus initialized: %.1fm, Z0=%.1f Ohm, t_pd=%.2f ns/m\n",
           bus.length_m, bus.characteristic_impedance_ohm,
           bus.propagation_delay_ns_per_m);

    /* Add 5 sensor nodes with different characteristics */
    const char *sensor_names[] = {
        "Temperature Sensor (MAX31865)",
        "Pressure Transducer (4-20mA)",
        "Flow Meter (Turbine)",
        "Vibration Sensor (IEPE)",
        "Humidity Sensor (SHT31)"
    };

    for (int i = 0; i < 5; i++) {
        rs485_node_t node;
        rs485_node_init_default(&node, (uint8_t)(i + 1));
        node.unit_load = (i == 0) ? 0.5 : 1.0;  /* First sensor is 1/2 UL */
        node.max_signaling_rate_bps = (i < 4) ? 115200 : 57600;

        int idx = rs485_bus_add_node(&bus, &node);
        if (idx < 0) {
            printf("ERROR: Failed to add node %d\n", i);
            continue;
        }
        printf("Node %d added: %s (UL=%.1f, addr=%d)\n",
               idx, sensor_names[i], node.unit_load, node.address);
    }

    /* Bus loading analysis */
    double total_ul = rs485_bus_total_unit_load(&bus);
    printf("\n--- Bus Loading ---\n");
    printf("Total unit load: %.1f / %d (%.1f%% used)\n",
           total_ul, RS485_MAX_UNIT_LOADS,
           100.0 * total_ul / RS485_MAX_UNIT_LOADS);
    printf("Can add more nodes: %s\n",
           rs485_can_add_node(&bus, 1.0) ? "YES" : "NO (budget exceeded)");

    /* Load budget (L3: transmission line analysis) */
    rs485_load_budget_t budget;
    rs485_compute_load_budget(&bus, &budget);
    printf("\n--- Load Budget ---\n");
    printf("Total capacitance: %.1f pF\n", budget.total_capacitance_pf);
    printf("Cable capacitance: %.1f pF\n", budget.cable_capacitance_pf);
    printf("Max achievable rate: %.0f bps\n", budget.max_achievable_rate_bps);
    printf("Within spec: %s\n", budget.within_spec ? "YES" : "NO");

    /* Speed vs distance analysis (L4 fundamental law) */
    printf("\n--- Speed-Distance Performance ---\n");
    uint32_t max_rate = rs485_max_bitrate_for_length(&bus);
    printf("Max baud rate at %.1fm: %u bps\n", bus.length_m, max_rate);

    double max_len_9600 = rs485_max_length_for_bitrate(&bus, 9600);
    double max_len_115200 = rs485_max_length_for_bitrate(&bus, 115200);
    printf("Max length at 9600 bps: %.1f m\n", max_len_9600);
    printf("Max length at 115200 bps: %.1f m\n", max_len_115200);

    /* Speed-distance canonical table */
    printf("\n--- Standard Speed-Distance Table (TIA/EIA-485-A) ---\n");
    printf("%10s | %12s | %6s | %s\n", "Baud Rate", "Max Distance", "AWG", "Term?");
    printf("-----------+--------------+--------+------\n");
    rs485_speed_distance_t table[12];
    int n = rs485_generate_speed_distance_table(table);
    for (int i = 0; i < n; i++) {
        printf("%10u | %10.1f m | %4.0f | %s\n",
               table[i].bit_rate_bps, table[i].max_distance_m,
               table[i].cable_type_awg,
               table[i].termination_required ? "YES" : "NO");
    }

    /* Eye diagram estimation (L6 canonical problem) */
    printf("\n--- Eye Diagram @ 115200 bps (50mV RMS noise) ---\n");
    rs485_eye_diagram_t eye;
    rs485_measure_eye_diagram(&bus, 115200, 50.0, &eye);
    printf("Eye height:    %.1f mV\n", eye.eye_height_mv);
    printf("Eye width:     %.1f ns\n", eye.eye_width_ns);
    printf("Jitter (p-p):  %.1f ns\n", eye.peak_to_peak_jitter_ns);
    printf("SNR:           %.1f dB\n", eye.signal_to_noise_ratio_db);
    printf("Noise margin:  %.1f mV\n", eye.noise_margin_mv);
    printf("BER estimate:  %.2e\n", eye.bit_error_rate_estimate);

    /* Reflection analysis */
    rs485_reflection_t ref;
    rs485_compute_reflection(&bus, &ref);
    printf("\n--- Reflection Analysis ---\n");
    printf("Gamma:      %.4f\n", ref.reflection_coefficient);
    printf("VSWR:       %.2f\n", ref.vswr);
    printf("Return loss: %.1f dB\n", ref.return_loss_db);
    printf("Impedance matched: %s\n", ref.impedance_matched ? "YES" : "NO");

    rs485_bus_destroy(&bus);
    printf("\nSimulation complete.\n");
    return 0;
}
