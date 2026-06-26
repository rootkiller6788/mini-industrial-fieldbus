/**
 * @file example_modbus_rtu_tcp_gateway.c
 * @brief L6 Example: Modbus RTU to Modbus TCP Gateway Bridge
 *
 * Demonstrates a complete Modbus RTU↔TCP gateway:
 *   Port 0: Modbus RTU master (RS-485, 9600 bps)
 *   Port 1: Modbus TCP client (Ethernet, 100 Mbps)
 *
 * This is the canonical industrial fieldbus gateway problem (L6).
 * A PLC on RS-485 reads holding registers from remote sensors,
 * and the gateway bridges those reads to a SCADA system over TCP/IP.
 */

#include "fbg_core.h"
#include "fbg_gateway.h"
#include "fbg_frame.h"
#include "fbg_queue.h"
#include "fbg_crc.h"
#include <stdio.h>

int main(void) {
    printf("=== Modbus RTU ↔ TCP Gateway Example ===\n\n");

    /* Step 1: Initialize gateway configuration */
    fbg_config_t config;
    fbg_config_init(&config);
    strncpy(config.gateway_name, "Modbus-Gateway-01", FBG_MAX_NAME_LEN - 1);
    config.mode = FBG_MODE_PROTOCOL_CONV;
    config.rt_class = FBG_RT_SOFT;
    printf("[1] Gateway configured: %s (mode=%d)\n",
           config.gateway_name, config.mode);

    /* Step 2: Create gateway instance */
    fbg_gateway_t gw;
    fbg_gateway_init(&gw, &config);
    printf("[2] Gateway initialized\n");

    /* Step 3: Add Modbus RTU port (Port 0) */
    fbg_port_desc_t port_rtu;
    fbg_port_init(&port_rtu, FBG_BUS_MODBUS_RTU, 9600, FBG_ROLE_MASTER);
    port_rtu.port_id = 0;
    port_rtu.station_address = 1;
    fbg_gateway_add_port(&gw, &port_rtu);
    printf("[3] Port 0: %s, %u bps, %s\n",
           fbg_bus_type_str(port_rtu.bus_type),
           (unsigned)port_rtu.baud_rate,
           port_rtu.role == FBG_ROLE_MASTER ? "MASTER" : "SLAVE");

    /* Step 4: Add Modbus TCP port (Port 1) */
    fbg_port_desc_t port_tcp;
    fbg_port_init(&port_tcp, FBG_BUS_MODBUS_TCP, 100000000, FBG_ROLE_CLIENT);
    port_tcp.port_id = 1;
    fbg_gateway_add_port(&gw, &port_tcp);
    printf("[4] Port 1: %s, %u bps, %s\n",
           fbg_bus_type_str(port_tcp.bus_type),
           (unsigned)port_tcp.baud_rate,
           port_tcp.role == FBG_ROLE_CLIENT ? "CLIENT" : "SERVER");

    /* Step 5: Configure routing — Modbus RTU slaves 1-10 → Modbus TCP unit IDs 101-110 */
    fbg_route_entry_t route = {
        .src_bus = FBG_BUS_MODBUS_RTU,
        .dst_bus = FBG_BUS_MODBUS_TCP,
        .src_port = 0,
        .dst_port = 1,
        .src_addr_start = 1,
        .src_addr_end = 10,
        .dst_addr_base = 101,
        .enabled = true,
        .bidirectional = true,
        .endian_conv = FBG_ENDIAN_BIG,
        .priority = 1.0
    };
    fbg_route_add(&gw.routes, &route);
    printf("[5] Route: Modbus RTU slaves 1-10 → Modbus TCP units 101-110\n");

    /* Step 6: Simulate a Modbus RTU request frame
     * Read Holding Registers (FC 0x03) from slave 3, start addr 0, count 2
     * RTU frame: [03] [03] [00] [00] [00] [02] [CRC_LO] [CRC_HI] */
    uint8_t rtu_request[] = {0x03, 0x03, 0x00, 0x00, 0x00, 0x02};
    uint16_t crc = fbg_crc16_modbus(rtu_request, sizeof(rtu_request));
    rtu_request[6] = (uint8_t)(crc & 0xFF);
    rtu_request[7] = (uint8_t)(crc >> 8);  /* Wait — need to append to array */

    /* Build the full frame manually */
    uint8_t rtu_frame[8];
    rtu_frame[0] = 0x03;  /* Slave address */
    rtu_frame[1] = 0x03;  /* FC: Read Holding Registers */
    rtu_frame[2] = 0x00;  /* Start addr HI */
    rtu_frame[3] = 0x00;  /* Start addr LO */
    rtu_frame[4] = 0x00;  /* Quantity HI */
    rtu_frame[5] = 0x02;  /* Quantity LO (2 registers) */
    crc = fbg_crc16_modbus(rtu_frame, 6);
    rtu_frame[6] = (uint8_t)(crc & 0xFF);
    rtu_frame[7] = (uint8_t)(crc >> 8);

    printf("[6] Simulating Modbus RTU request from slave 3:\n");
    printf("    Raw: ");
    for (int i = 0; i < 8; i++) printf("%02X ", rtu_frame[i]);
    printf("\n");

    /* Step 7: Process the frame through the gateway */
    fbg_qos_metrics_t stats;
    fbg_qos_reset(&stats);
    fbg_error_t err = fbg_gateway_process_frame(&gw, 0, rtu_frame, 8, &stats);

    if (err == FBG_OK) {
        printf("[7] Frame processed successfully!\n");
        printf("    Source: Modbus RTU slave 3\n");
        printf("    Destination: Modbus TCP unit 103\n");
    } else {
        printf("[7] Frame processing error: %s\n", fbg_error_str(err));
    }

    /* Step 8: Convert the frame from RTU to TCP format */
    uint8_t tcp_frame[260];
    uint16_t tcp_len;
    err = fbg_convert_modbus_rtu_to_tcp(rtu_frame, 8, tcp_frame,
                                          sizeof(tcp_frame), &tcp_len);
    if (err == FBG_OK) {
        printf("[8] RTU → TCP conversion successful (TCP frame: %u bytes)\n",
               tcp_len);
        printf("    MBAP: TransID=%02X%02X ProtoID=%02X%02X Length=%02X%02X UnitID=%02X\n",
               tcp_frame[0], tcp_frame[1], tcp_frame[2], tcp_frame[3],
               tcp_frame[4], tcp_frame[5], tcp_frame[6]);
        printf("    PDU:  FC=%02X Data=", tcp_frame[7]);
        for (int i = 8; i < tcp_len; i++) printf("%02X ", tcp_frame[i]);
        printf("\n");
    }

    /* Step 9: Gateway statistics */
    printf("[9] Gateway statistics:\n");
    fbg_gateway_get_qos(&gw, &stats);
    printf("    Frames forwarded: %llu\n",
           (unsigned long long)stats.frames_forwarded);
    printf("    Bytes forwarded:  %llu\n",
           (unsigned long long)stats.bytes_forwarded);

    /* Step 10: Queueing theory analysis */
    printf("\n[10] Queueing analysis (Little's Law):\n");
    uint32_t q_depth;
    double avg_wait_ms;
    /* Assume λ=50 fps, μ=80 fps */
    fbg_queue_dimension_littles_law(50.0, 80.0, &q_depth, &avg_wait_ms);
    printf("     Arrival rate: 50 fps, Service rate: 80 fps\n");
    printf("     Required queue depth: %u frames\n", q_depth);
    printf("     Average wait time: %.2f ms\n", avg_wait_ms);

    printf("\n=== Gateway bridge example complete ===\n");
    return 0;
}
