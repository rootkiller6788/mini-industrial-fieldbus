/**
 * @file example_can_eth_gateway.c
 * @brief L7 Application: CAN Bus to Ethernet Gateway for Automotive/Industrial
 *
 * Demonstrates CAN-to-Ethernet gateway:
 *   Port 0: CAN 2.0A bus (500 kbps, automotive/industrial sensors)
 *   Port 1: EtherCAT (100 Mbps, real-time control network)
 *
 * This represents a real industrial application: bridging legacy CAN-based
 * devices to modern EtherCAT networks for high-speed deterministic control.
 *
 * Application: Toyota production line CAN sensors → EtherCAT motion control
 *              Boeing assembly CAN tooling → EtherCAT factory backbone
 */

#include "fbg_core.h"
#include "fbg_gateway.h"
#include "fbg_frame.h"
#include "fbg_queue.h"
#include <stdio.h>

int main(void) {
    printf("=== CAN ↔ EtherCAT Gateway (L7: Automotive/Industrial) ===\n\n");

    /* Initialize gateway */
    fbg_config_t config;
    fbg_config_init(&config);
    strncpy(config.gateway_name, "CAN-EtherCAT-Bridge", FBG_MAX_NAME_LEN - 1);
    fbg_gateway_t gw;
    fbg_gateway_init(&gw, &config);

    /* CAN port: 500 kbps, listening to sensor broadcasts */
    fbg_port_desc_t can_port;
    fbg_port_init(&can_port, FBG_BUS_CAN_20A, 500000, FBG_ROLE_CONSUMER);
    can_port.port_id = 0;
    fbg_gateway_add_port(&gw, &can_port);
    printf("[1] CAN port: 500 kbps, consumer mode (listening to sensors)\n");

    /* EtherCAT port: 100 Mbps, slave device */
    fbg_port_desc_t ecat_port;
    fbg_port_init(&ecat_port, FBG_BUS_ETHERCAT, 100000000, FBG_ROLE_SLAVE);
    ecat_port.port_id = 1;
    fbg_gateway_add_port(&gw, &ecat_port);
    printf("[2] EtherCAT port: 100 Mbps, slave mode (process data)\n");

    /* Route: CAN ID range 0x100-0x1FF → EtherCAT logical address 0x1000 */
    fbg_route_entry_t route = {
        .src_bus = FBG_BUS_CAN_20A,
        .dst_bus = FBG_BUS_ETHERCAT,
        .src_port = 0,
        .dst_port = 1,
        .src_addr_start = 0,
        .src_addr_end = 255,
        .dst_addr_base = 0,
        .enabled = true,
        .endian_conv = FBG_ENDIAN_LITTLE,
        .priority = 1.0
    };
    fbg_route_add(&gw.routes, &route);
    printf("[3] Route: CAN IDs → EtherCAT logical addresses (LE)\n");

    /* Simulate a CAN sensor frame (11-bit ID = 0x180, 8 bytes of sensor data)
     * Decoded CAN frame content: ID=0x180, DLC=8, Data=[temp_hi, temp_lo, ...] */
    can_frame_t can_sensor;
    can_sensor.identifier = 0x180;
    can_sensor.is_extended = false;
    can_sensor.type = CAN_FRAME_DATA;
    can_sensor.data_len = 8;
    /* Simulated sensor data: temperature 25.5°C, pressure 1013 hPa, humidity 60% */
    can_sensor.data[0] = 0x00; can_sensor.data[1] = 0xFF;  /* Temp = 255 → 25.5°C */
    can_sensor.data[2] = 0x03; can_sensor.data[3] = 0xF5;  /* Pressure = 1013 */
    can_sensor.data[4] = 0x00; can_sensor.data[5] = 0x3C;  /* Humidity = 60% */
    can_sensor.data[6] = 0x00; can_sensor.data[7] = 0x00;

    printf("[4] CAN sensor data:\n");
    printf("    COB-ID: 0x%03lX (PDO1 from node 0)\n",
           (unsigned long)can_sensor.identifier);
    printf("    Temperature: %.1f C\n", (double)can_sensor.data[1] * 0.1 + can_sensor.data[0]);
    printf("    Pressure:    %u hPa\n",
           ((unsigned)can_sensor.data[2] << 8) | can_sensor.data[3]);
    printf("    Humidity:    %u %%\n", can_sensor.data[4]);
    printf("    Vibration:   %u mg\n",
           ((unsigned)can_sensor.data[6] << 8) | can_sensor.data[7]);

    /* Build universal frame */
    fbg_universal_frame_t uframe;
    memset(&uframe, 0, sizeof(uframe));
    uframe.src_bus = FBG_BUS_CAN_20A;
    uframe.dst_bus = FBG_BUS_ETHERCAT;
    uframe.src_addr = (uint8_t)(can_sensor.identifier & 0xFF);
    uframe.function_code = (uint8_t)((can_sensor.identifier >> 8) & 0x0F);
    memcpy(uframe.payload, can_sensor.data, can_sensor.data_len);
    uframe.payload_len = can_sensor.data_len;
    uframe.is_request = false;

    /* Build EtherCAT datagram from universal frame */
    can_frame_t can_out;
    fbg_build_can_from_universal(&uframe, &can_out);
    printf("[5] Converted to CAN frame for EtherCAT processing\n");

    /* Queueing analysis for the CAN-to-EtherCAT bridge */
    printf("\n[6] Traffic analysis (M/D/1 model — deterministic service):\n");
    double avg_len, avg_soj, util;
    fbg_queue_md1_metrics(200.0, 400.0, &avg_len, &avg_soj, &util);
    printf("    Arrival: 200 CAN frames/sec, Service: 400 fps\n");
    printf("    Utilization: %.2f\n", util);
    printf("    Avg queue: %.2f frames\n", avg_len);
    printf("    Avg sojourn: %.3f ms\n", avg_soj * 1000.0);

    /* Shannon capacity check */
    double max_tput;
    fbg_shannon_throughput_bound(100000000, 35.0, &max_tput);
    printf("\n[7] EtherCAT channel capacity (SNR=35dB):\n");
    printf("    Max throughput: %.1f Mbps\n", max_tput / 1e6);

    printf("\n=== CAN ↔ EtherCAT gateway complete ===\n");
    return 0;
}
