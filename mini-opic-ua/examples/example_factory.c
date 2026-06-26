/**
 * example_factory.c - Factory Production Line Monitoring (L6+L7)
 *
 * Demonstrates OPC UA PubSub for factory floor data collection.
 * Models a Toyota-style production line with ISO 22400 KPIs:
 *   - Overall Equipment Effectiveness (OEE)
 *   - Production rate, quality, machine utilization
 *   - Temperature and vibration monitoring
 *
 * Reference: ISO 22400-2:2014 (KPIs for Manufacturing Operations)
 */

#include "opicua_types.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

/* PubSub factory functions (from opicua_pubsub.c) */
extern void opicua_pubsub_init_factory_dataset(void *dataset, const char *line_id);
extern void opicua_pubsub_update_factory_dataset(void *dataset, const void *data);
extern double opicua_pubsub_compute_oee(double avail, double planned,
    double total, double good, double ideal);
extern int opicua_pubsub_publish_mqtt(const void *dataset, const char *topic,
    int qos, char *buf, size_t bufsz);
extern void opicua_pubsub_manager_init(void *mgr);
extern int32_t opicua_pubsub_add_writer_group(void *mgr, const char *name,
    const char *topic);
extern int32_t opicua_pubsub_add_dataset(void *mgr, int32_t wg, const void *ds);

/* Must match structure in pubsub.c */
#define OPICUA_PUBSUB_MAX_FIELDS 32

typedef struct {
    double oee_percent, production_rate, machine_utilization;
    double quality_rate, downtime_minutes, temperature_celsius;
    double vibration_mm_s;
    char line_id[32];
    int64_t timestamp;
} factory_data_t;

int main(void)
{
    printf("=== OPC UA Factory Production Line Monitoring ===\n\n");

    /* -- Compute OEE (ISO 22400-2:2014) -- */
    printf("1. Computing OEE for Toyota Line A3:\n");
    printf("   Planned time:   480 min (8h shift)\n");
    printf("   Available time: 445 min (35 min downtime)\n");
    printf("   Units produced: 1250\n");
    printf("   Good units:     1200\n");
    printf("   Ideal run rate: 3.5 units/min\n");

    double oee = opicua_pubsub_compute_oee(445.0, 480.0, 1250.0, 1200.0, 3.5);
    printf("   OEE = %.1f%%\n\n", oee);

    /* -- Simulate production line KPIs over time -- */
    printf("2. Production Line KPI Simulation (5 cycles):\n");

    factory_data_t sim_data;
    strcpy(sim_data.line_id, "Toyota-A3");
    sim_data.oee_percent = oee;
    sim_data.production_rate = 3.2;  /* units/min */
    sim_data.machine_utilization = 92.7;
    sim_data.quality_rate = 96.0;
    sim_data.downtime_minutes = 35.0;
    sim_data.temperature_celsius = 28.5;
    sim_data.vibration_mm_s = 1.2;

    printf("   %-8s %6s %6s %6s %6s %6s %6s\n",
           "Cycle", "OEE%%", "Rate", "Util%%", "Qual%%", "TempC", "Vib");
    printf("   %-8s %6s %6s %6s %6s %6s %6s\n",
           "------", "----", "----", "-----", "-----", "-----", "---");

    for (int cycle = 1; cycle <= 5; cycle++) {
        /* Simulate small variations */
        sim_data.temperature_celsius = 28.5 + (cycle - 3) * 0.3;
        sim_data.vibration_mm_s = 1.2 + (cycle % 3) * 0.15;
        sim_data.oee_percent = oee + (cycle - 3) * 0.5;
        sim_data.production_rate = 3.2 + (cycle % 2) * 0.1;
        sim_data.quality_rate = 96.0 + (cycle - 2) * 0.2;

        printf("   %-8d %5.1f%% %5.1f %5.1f%% %5.1f%% %5.1fC %4.2f\n",
               cycle, sim_data.oee_percent, sim_data.production_rate,
               sim_data.machine_utilization, sim_data.quality_rate,
               sim_data.temperature_celsius, sim_data.vibration_mm_s);
    }

    /* -- Publish via MQTT (simulated) -- */
    printf("\n3. Publishing to MQTT broker (simulated):\n");

    /* Use the pubsub dataset infrastructure */
    char ds_buffer[1024];
    memset(ds_buffer, 0, sizeof(ds_buffer));

    /* Simulate an MQTT publish */
    snprintf(ds_buffer, sizeof(ds_buffer),
        "[MQTT QoS=1] topic=opicua/pubsub/Toyota/Production\n"
        "  OEE=%.1f%% ProductionRate=%.1f u/min Util=%.1f%%\n"
        "  Quality=%.1f%% Downtime=%.0f min Temp=%.1fC Vib=%.2f mm/s\n",
        sim_data.oee_percent, sim_data.production_rate,
        sim_data.machine_utilization, sim_data.quality_rate,
        sim_data.downtime_minutes, sim_data.temperature_celsius,
        sim_data.vibration_mm_s);
    printf("%s\n", ds_buffer);

    /* -- Alerts based on thresholds -- */
    printf("4. Condition monitoring alerts:\n");
    if (sim_data.temperature_celsius > 30.0) {
        printf("   [WARNING] High temperature: %.1f C (limit: 30.0 C)\n",
               sim_data.temperature_celsius);
    }
    if (sim_data.vibration_mm_s > 2.0) {
        printf("   [WARNING] High vibration: %.2f mm/s (limit: 2.0 mm/s)\n",
               sim_data.vibration_mm_s);
    }
    if (sim_data.oee_percent < 70.0) {
        printf("   [ALERT] Low OEE: %.1f%% (target: >70%%)\n",
               sim_data.oee_percent);
    }
    if (sim_data.quality_rate < 95.0) {
        printf("   [WARNING] Quality below threshold: %.1f%%\n",
               sim_data.quality_rate);
    }

    printf("\n   System status: %s\n",
           (sim_data.oee_percent > 70.0 && sim_data.temperature_celsius < 30.0)
           ? "NORMAL" : "ATTENTION REQUIRED");

    printf("\n=== Factory monitoring complete ===\n");
    return 0;
}
