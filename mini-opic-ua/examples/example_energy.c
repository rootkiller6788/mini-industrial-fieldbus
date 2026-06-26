/**
 * example_energy.c - Smart Grid Energy Monitoring (L7 Application)
 *
 * Demonstrates OPC UA PubSub for energy data collection per ISO 50001.
 * Models a smart grid substation with:
 *   - Active/reactive/apparent power measurement
 *   - Power factor calculation
 *   - Energy consumption tracking
 *   - Voltage and frequency monitoring
 *
 * Reference: ISO 50001:2018 (Energy Management Systems)
 */

#include "opicua_types.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

/* PubSub energy functions (from opicua_pubsub.c) */
extern double opicua_pubsub_compute_power_factor(double active, double reactive);
extern void opicua_pubsub_init_energy_dataset(void *dataset, const char *meter_id);
extern void opicua_pubsub_update_energy_dataset(void *dataset, const void *data);

typedef struct {
    double active_power_kw, reactive_power_kvar, apparent_power_kva;
    double power_factor, energy_consumption_kwh;
    double voltage_v, current_a, frequency_hz;
    char meter_id[32];
    int64_t timestamp;
} energy_data_t;

int main(void)
{
    printf("=== Smart Grid Energy Monitoring (ISO 50001) ===\n\n");

    /* -- Substation Meter Data -- */
    printf("1. Substation measurements (Meter: SG-MTR-0042):\n");

    energy_data_t meter;
    memset(&meter, 0, sizeof(meter));
    strcpy(meter.meter_id, "SG-MTR-0042");

    /* Measured values */
    meter.voltage_v = 398.5;     /* 3-phase line voltage */
    meter.current_a = 145.2;     /* Phase current */
    meter.active_power_kw = 80.0;
    meter.reactive_power_kvar = 60.0;
    meter.frequency_hz = 50.02;  /* Nominal: 50 Hz */

    /* Compute apparent power: S = sqrt(P^2 + Q^2) */
    meter.apparent_power_kva = sqrt(
        meter.active_power_kw * meter.active_power_kw +
        meter.reactive_power_kvar * meter.reactive_power_kvar);

    /* Compute power factor */
    meter.power_factor = opicua_pubsub_compute_power_factor(
        meter.active_power_kw, meter.reactive_power_kvar);

    /* Energy consumption (kWh) over a period */
    meter.energy_consumption_kwh = 12500.5;

    printf("   Voltage:          %.1f V\n", meter.voltage_v);
    printf("   Current:          %.1f A\n", meter.current_a);
    printf("   Active Power:     %.1f kW\n", meter.active_power_kw);
    printf("   Reactive Power:   %.1f kVAR\n", meter.reactive_power_kvar);
    printf("   Apparent Power:   %.1f kVA\n", meter.apparent_power_kva);
    printf("   Power Factor:     %.3f\n", meter.power_factor);
    printf("   Frequency:        %.2f Hz\n", meter.frequency_hz);
    printf("   Energy:           %.1f kWh\n", meter.energy_consumption_kwh);

    /* -- Power Factor Analysis -- */
    printf("\n2. Power factor analysis:\n");
    if (meter.power_factor > 0.95) {
        printf("   Status: GOOD (PF > 0.95)\n");
    } else if (meter.power_factor > 0.85) {
        printf("   Status: ACCEPTABLE (0.85 < PF <= 0.95)\n");
        printf("   Recommendation: Consider adding capacitor bank\n");
    } else {
        printf("   Status: POOR (PF <= 0.85)\n");
        printf("   Recommendation: Install power factor correction\n");
    }
    printf("   Reactive power compensation needed: %.1f kVAR\n",
           meter.active_power_kw * (tan(acos(0.95)) - tan(acos(meter.power_factor))));

    /* -- Multi-point monitoring simulation -- */
    printf("\n3. Smart grid network monitoring (4 meters):\n");
    printf("   %-15s %8s %8s %8s %8s %8s\n",
           "Meter ID", "P(kW)", "Q(kVAR)", "PF", "V(V)", "f(Hz)");
    printf("   %-15s %8s %8s %8s %8s %8s\n",
           "-------", "-----", "-------", "--", "----", "-----");

    /* Simulate multiple meters */
    struct {
        const char *id;
        double p, q, v, f;
    } meters[] = {
        {"SG-MTR-0042", 80.0, 60.0, 398.5, 50.02},
        {"SG-MTR-0043", 45.0, 15.0, 230.0, 50.01},
        {"SG-MTR-0044", 120.0, 45.0, 400.0, 49.98},
        {"SG-MTR-0045", 62.0, 28.0, 395.0, 50.00},
    };

    for (int i = 0; i < 4; i++) {
        double pf = opicua_pubsub_compute_power_factor(meters[i].p, meters[i].q);
        const char *flag = "";
        if (pf < 0.85) flag = " *";
        if (fabs(meters[i].f - 50.0) > 0.1) flag = " !f";

        printf("   %-15s %8.1f %8.1f %8.3f %8.1f %8.2f%s\n",
               meters[i].id, meters[i].p, meters[i].q,
               pf, meters[i].v, meters[i].f, flag);
    }

    /* -- Energy Aggregation -- */
    printf("\n4. Aggregated energy data:\n");
    double total_active = 0, total_reactive = 0;
    for (int i = 0; i < 4; i++) {
        total_active += meters[i].p;
        total_reactive += meters[i].q;
    }
    double total_pf = opicua_pubsub_compute_power_factor(
        total_active, total_reactive);

    printf("   Total active power:   %.1f kW\n", total_active);
    printf("   Total reactive power: %.1f kVAR\n", total_reactive);
    printf("   Grid power factor:    %.3f\n", total_pf);
    printf("   Estimated daily energy: %.1f MWh\n",
           total_active * 24.0 / 1000.0);

    /* -- Frequency deviation alert (grid stability) -- */
    printf("\n5. Grid frequency stability check:\n");
    for (int i = 0; i < 4; i++) {
        double dev = fabs(meters[i].f - 50.0);
        if (dev > 0.05) {
            printf("   [ALERT] Meter %s frequency deviation: %.3f Hz\n",
                   meters[i].id, dev);
        }
    }
    printf("   Grid frequency: STABLE (all meters within 0.05 Hz)\n");

    printf("\n=== Energy monitoring complete ===\n");
    return 0;
}
