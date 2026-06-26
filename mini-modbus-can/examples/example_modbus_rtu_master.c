/**
 * @file example_modbus_rtu_master.c
 * @brief End-to-end Modbus RTU Master Example
 *
 * L6 Canonical Problem: Demonstrates a complete Modbus RTU master-slave
 * transaction cycle — read holding registers from a simulated temperature sensor.
 *
 * This example simulates an industrial SCADA system polling a Modbus RTU
 * temperature transmitter (e.g., Rosemount 248) on an RS-485 bus.
 */

#include "../include/modbus_rtu.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

int main(void)
{
    printf("========================================\n");
    printf("  Modbus RTU Master — Temperature Poll\n");
    printf("========================================\n\n");

    /* Step 1: Create a Modbus slave (temperature sensor, ID=1) */
    modbus_slave_t sensor;
    if (modbus_slave_init(&sensor, 1, 0, 0, 16, 8) != 0) {
        printf("ERROR: Failed to initialize slave\n");
        return 1;
    }

    /* Configure sensor profile with temperature data */
    modbus_sensor_profile_temperature(&sensor, 23.7, false, false);
    printf("Sensor configured: ID=1, Type=Temperature Transmitter\n");

    /* Step 2: Initialize Modbus RTU master at 19200 baud, 8E1 */
    modbus_rtu_master_t master;
    modbus_rtu_master_init(&master, MODBUS_RTU_BAUD_19200, MODBUS_RTU_PARITY_EVEN);
    printf("Master initialized: %u baud, parity=%s\n",
           (unsigned int)master.baud_rate,
           master.parity == MODBUS_RTU_PARITY_EVEN ? "Even" : "None");
    printf("  t1.5 = %u us, t3.5 = %u us\n",
           (unsigned int)master.t15_us, (unsigned int)master.t35_us);

    /* Step 3: Read temperature from sensor (register 0x0000) */
    printf("\n--- Transaction: Read Holding Registers (FC 0x03) ---\n");
    printf("Request: slave=%d, start_addr=0x0000, num_regs=3\n", sensor.slave_id);

    uint16_t reg_values[3];
    int result = modbus_rtu_master_read_holding_regs(
        &master, 1, 0x0000, 3, &sensor, reg_values);

    if (result == 0) {
        /* Interpret registers */
        int16_t temp_deci = (int16_t)reg_values[0];
        double temperature = (double)temp_deci / 10.0;
        uint16_t status = reg_values[1];
        uint16_t fw_ver = reg_values[2];

        printf("\n--- Response Decoded ---\n");
        printf("  Temperature:  %.1f °C (raw: %d tenths °C)\n",
               temperature, temp_deci);
        printf("  Status:       0x%04X\n", status);
        printf("    Fault:      %s\n", (status & 0x01) ? "YES ⚠" : "OK");
        printf("    Alarm:      %s\n", (status & 0x02) ? "ACTIVE ⚠" : "Inactive");
        printf("  FW Version:   v%u.%02u\n",
               (unsigned int)(fw_ver >> 8), (unsigned int)(fw_ver & 0xFF));
    } else {
        printf("ERROR: Exception code %d (%s)\n",
               result, modbus_exc_name((uint8_t)result));
    }

    /* Step 4: Update temperature and read again */
    printf("\n--- Update: Set temperature to -5.2°C with alarm ---\n");
    modbus_sensor_profile_temperature(&sensor, -5.2, false, true);

    result = modbus_rtu_master_read_holding_regs(
        &master, 1, 0x0000, 3, &sensor, reg_values);

    if (result == 0) {
        int16_t temp_deci = (int16_t)reg_values[0];
        double temperature = (double)temp_deci / 10.0;

        printf("  Temperature:  %.1f °C\n", temperature);
        printf("  Status:       0x%04X\n", reg_values[1]);
        printf("    Alarm:      %s\n", (reg_values[1] & 0x02) ? "ACTIVE ⚠" : "Inactive");
    }

    /* Step 5: Communications diagnostics */
    printf("\n--- Communication Statistics ---\n");
    printf("  Messages sent:    %u\n", (unsigned int)master.tx_count);
    printf("  Responses recv'd: %u\n", (unsigned int)master.rx_count);
    printf("  CRC errors:       %u\n", (unsigned int)master.crc_errors);
    printf("  Timeouts:         %u\n", (unsigned int)master.timeout_count);

    /* Step 6: Throughput analysis */
    double throughput = modbus_throughput_estimate(
        MODBUS_RTU_BAUD_19200, 3, true);
    printf("\n--- Throughput Analysis ---\n");
    printf("  Baud rate:        %u bps\n", MODBUS_RTU_BAUD_19200);
    printf("  Avg data/frame:   3 bytes\n");
    printf("  Effective throughput: %.1f bps (%.2f%% of line rate)\n",
           throughput, 100.0 * throughput / (double)MODBUS_RTU_BAUD_19200);

    /* Step 7: Cable length estimate */
    double max_len = modbus_rtu_max_cable_length(MODBUS_RTU_BAUD_19200);
    printf("\n--- Physical Layer ---\n");
    printf("  Max RS-485 cable @ %u bps: %.0f m\n",
           MODBUS_RTU_BAUD_19200, max_len);
    printf("  Max devices (1/4 UL): %u\n",
           (unsigned int)modbus_rtu_max_devices(0.25));

    modbus_slave_deinit(&sensor);
    printf("\n=== Example Complete ===\n");
    return 0;
}
