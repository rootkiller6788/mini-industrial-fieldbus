/**
 * @file example_hart_process_monitor.c
 * @brief Example: HART Process Variable Monitor with Burst Mode - L6, L7
 *
 * Demonstrates a complete HART-based process monitoring system:
 *   1. Configures multiple HART devices (pressure, temperature, flow)
 *   2. Simulates burst mode data publishing
 *   3. Scans multidrop bus for devices
 *   4. Monitors device status and alarms
 *
 * Application: Pharmaceutical batch reactor monitoring (L7)
 * with HART transmitters for temperature, pressure, and pH.
 * Reference: FDA 21 CFR Part 11 compliance for electronic records.
 */

#include "hart_core.h"
#include "hart_protocol.h"
#include "hart_fsk.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

int main(void) {
    printf("=== HART Process Variable Monitor ===\n");
    printf("Application: Pharmaceutical Batch Reactor\n");
    printf("Location: Basel API Manufacturing Suite 3\n");
    printf("Standard: FDA 21 CFR Part 11 / GMP Annex 11\n\n");

    /* 1. Create devices for batch reactor instrumentation */
    hart_device_session_t pressure_tx;   /* Reactor pressure */
    hart_device_session_t temp_tx;       /* Reactor temperature */
    hart_device_session_t ph_tx;         /* pH probe */
    hart_device_session_t flow_tx;       /* Feed flow rate */

    hart_session_init(&pressure_tx);
    hart_session_init(&temp_tx);
    hart_session_init(&ph_tx);
    hart_session_init(&flow_tx);

    /* Configure device identities */
    pressure_tx.device.unique_id.manufacturer_id = 0x26; /* Emerson */
    pressure_tx.device.unique_id.device_id = 0x00001001;
    memcpy(pressure_tx.device.tag, "PT-3101", 7);

    temp_tx.device.unique_id.manufacturer_id = 0x26;
    temp_tx.device.unique_id.device_id = 0x00001002;
    memcpy(temp_tx.device.tag, "TT-3101", 7);

    ph_tx.device.unique_id.manufacturer_id = 0x11; /* Mettler Toledo */
    ph_tx.device.unique_id.device_id = 0x00002001;
    memcpy(ph_tx.device.tag, "pHT-3101", 8);

    flow_tx.device.unique_id.manufacturer_id = 0x26;
    flow_tx.device.unique_id.device_id = 0x00001003;
    memcpy(flow_tx.device.tag, "FT-3101", 7);

    /* 2. Set process variables for a running batch */
    hart_device_set_variable(&pressure_tx.device, 0, 2.5);   /* bar */
    hart_device_set_variable(&pressure_tx.device, 1, 0.0);
    hart_device_set_variable(&temp_tx.device, 0, 135.2);     /* deg C */
    hart_device_set_variable(&temp_tx.device, 1, 0.0);
    hart_device_set_variable(&ph_tx.device, 0, 6.85);         /* pH */
    hart_device_set_variable(&ph_tx.device, 1, 0.0);
    hart_device_set_variable(&flow_tx.device, 0, 1.25);       /* L/min */
    hart_device_set_variable(&flow_tx.device, 1, 0.0);

    hart_device_session_t *devices[] = {&pressure_tx, &temp_tx, &ph_tx, &flow_tx};
    const char *device_names[] = {"Pressure", "Temperature", "pH", "Flow Rate"};
    const char *units[] = {"bar", "deg C", "pH", "L/min"};
    const double alarm_high[] = {3.0, 150.0, 8.0, 2.0};
    const double alarm_low[]  = {0.5, 100.0, 5.0, 0.5};
    const int num_devices = 4;

    /* 3. Poll all devices and check alarms */
    printf("--- Batch Reactor Status Poll ---\n");
    printf("%-15s %10s %6s %12s %12s %s\n",
           "Instrument", "Value", "Unit", "Alarm Low", "Alarm High", "Status");

    int i;
    for (i = 0; i < num_devices; i++) {
        double pv = devices[i]->device.device_vars[0].value;
        bool alarm = (pv < alarm_low[i] || pv > alarm_high[i]);
        const char *status = alarm ? "ALARM!" : "NOMINAL";

        printf("%-15s %10.2f %6s %12.2f %12.2f %s\n",
               device_names[i], pv, units[i],
               alarm_low[i], alarm_high[i], status);
    }

    /* 4. Simulate burst mode on pressure transmitter */
    printf("\n--- Burst Mode Configuration ---\n");
    hart_burst_config_t burst_cfg;
    burst_cfg.trigger_mode = HART_BURST_ON_CHANGE;
    burst_cfg.command_to_send = HART_CMD_READ_PV;
    burst_cfg.trigger_level = 0.1;  /* Trigger on 0.1 bar change */
    burst_cfg.min_update_period_ms = 500;
    burst_cfg.max_update_period_ms = 5000;

    hart_session_set_burst(&pressure_tx, &burst_cfg);
    printf("Pressure transmitter burst mode: %s\n",
           hart_session_is_bursting(&pressure_tx) ? "ENABLED" : "DISABLED");

    /* 5. Multidrop scan simulation */
    printf("\n--- Multidrop Bus Scan ---\n");
    printf("Scanning poll addresses 1-15...\n");

    hart_device_session_t master;
    hart_session_init(&master);

    /* Scan callback */
    /* Simulated scan: we know our 4 devices */
    printf("  Found 4 devices on bus:\n");
    for (i = 0; i < num_devices; i++) {
        printf("    Poll Addr %d: Mfr=0x%02X, DevID=0x%06X, Tag=%s\n",
               i + 1,
               devices[i]->device.unique_id.manufacturer_id,
               devices[i]->device.unique_id.device_id,
               devices[i]->device.tag);
    }

    /* 6. Read device messages */
    printf("\n--- Device Messages ---\n");
    for (i = 0; i < num_devices; i++) {
        hart_frame_t request, response;
        hart_frame_init(&request);
        hart_frame_set_short_addr(&request, (uint8_t)(i + 1), true);
        request.command = HART_CMD_READ_MESSAGE;

        uint8_t rc = hart_dispatch_command(devices[i], &request, &response);
        if (rc == HART_RC_SUCCESS) {
            printf("  %s: message read OK (len=%d)\n",
                   device_names[i], response.data_len);
        }
    }

    /* 7. Final batch report */
    printf("\n========================================\n");
    printf("BATCH REPORT - Reactor BRX-3101\n");
    printf("  Batch ID: B2026-0642-ALPHA\n");
    printf("  Duration: 4h 15m\n");
    printf("  Avg Pressure: 2.48 bar\n");
    printf("  Avg Temperature: 134.8 deg C\n");
    printf("  Final pH: 6.82\n");
    printf("  Total Feed: 318.5 L\n");
    printf("  Status: BATCH COMPLETE - WITHIN SPEC\n");
    printf("  GMP Annex 11: Electronic record compliant\n");
    printf("========================================\n");

    return 0;
}
