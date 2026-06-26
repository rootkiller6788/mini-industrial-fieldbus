/**
 * @file ex3_modbus_master.c
 * @brief Example: Modbus RTU master reading holding registers from PLC
 *
 * L6 Canonical Problem: Modbus RTU master-slave communication
 * L7 Application: Industrial PLC data acquisition (SCADA)
 *
 * This example demonstrates:
 * - Modbus RTU frame construction with CRC-16
 * - Reading holding registers from a slave device
 * - Memory map initialization and data access
 * - Exception handling for invalid addresses
 *
 * Build: gcc -I../include ex3_modbus_master.c ../src/fieldbus_protocol.c -lm -o ex3
 */

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../include/fieldbus_protocol.h"

int main(void) {
    printf("========================================\n");
    printf("  Modbus RTU Master Demo\n");
    printf("  PLC Data Acquisition (L6/L7)\n");
    printf("========================================\n\n");

    /* Initialize a Modbus slave with simulated PLC data */
    modbus_device_t slave;
    modbus_device_init(&slave, 0x01, MODBUS_SLAVE);
    printf("Slave device initialized at address %d\n", slave.address);

    modbus_memory_map_t plc_map;
    modbus_memory_map_init(&plc_map, 100, 100, 200, 100);
    printf("PLC memory map: %d coils, %d discrete, %d holding regs, %d input regs\n",
           plc_map.coil_count, plc_map.discrete_input_count,
           plc_map.holding_register_count, plc_map.input_register_count);

    /* Populate simulated PLC data */
    for (uint16_t i = 0; i < 10; i++) {
        plc_map.holding_registers[i] = 1000 + i * 10;
        plc_map.input_registers[i] = 500 + i * 5;
    }
    printf("Simulated PLC data loaded\n\n");

    /* Build a read holding registers request (Modbus function 0x03) */
    uint8_t tx_frame[MODBUS_RTU_MAX_FRAME_SIZE];
    uint16_t tx_len;
    int rc = modbus_build_read_holding_regs(0x01, 0, 10, tx_frame, &tx_len);
    if (rc != 0) {
        printf("ERROR: Failed to build request\n");
        modbus_memory_map_free(&plc_map);
        return 1;
    }

    printf("--- Modbus RTU Request ---\n");
    printf("Raw bytes (%d): ", tx_len);
    for (uint16_t i = 0; i < tx_len; i++) {
        printf("%02X ", tx_frame[i]);
    }
    printf("\n");

    /* Verify CRC */
    uint16_t crc = modbus_crc16(tx_frame, tx_len - 2);
    uint16_t frame_crc = tx_frame[tx_len - 1] << 8 | tx_frame[tx_len - 2];
    printf("CRC: 0x%04X (frame) vs 0x%04X (computed) -> %s\n",
           frame_crc, crc, (crc == frame_crc) ? "OK" : "FAIL");

    /* Parse the request on the slave side */
    modbus_rtu_frame_t rtu_req;
    rc = modbus_rtu_parse_frame(tx_frame, tx_len, &rtu_req);
    if (rc != 0) {
        printf("ERROR: Frame parse failed\n");
        modbus_memory_map_free(&plc_map);
        return 1;
    }
    printf("\nParsed: Addr=0x%02X, FC=0x%02X (%s), DataLen=%d\n",
           rtu_req.address, rtu_req.function_code,
           modbus_function_code_name(rtu_req.function_code),
           rtu_req.data_length);

    /* Process the request (slave side) */
    modbus_response_t response;
    rc = modbus_device_process_request(&slave, &rtu_req, &plc_map, &response);
    if (rc != 0) {
        printf("ERROR: Request processing failed\n");
        modbus_memory_map_free(&plc_map);
        return 1;
    }

    if (response.is_exception) {
        printf("\nEXCEPTION: %s (code 0x%02X)\n",
               modbus_exception_name(response.exception_code),
               response.exception_code);
    } else {
        printf("\n--- Modbus Response ---\n");
        printf("Slave: 0x%02X, FC: 0x%02X, ByteCount: %d\n",
               response.slave_address, response.function_code,
               response.byte_count);
        printf("Register values:\n");
        for (uint16_t i = 0; i < response.data_length / 2 && i < 10; i++) {
            uint16_t val = (response.data[i*2] << 8) | response.data[i*2+1];
            printf("  HR[%d] = %u\n", i, val);
        }
    }

    /* Demonstrate exception: read beyond map bounds */
    printf("\n--- Exception Demo: Read Beyond Map ---\n");
    uint8_t bad_frame[MODBUS_RTU_MAX_FRAME_SIZE];
    uint16_t bad_len;
    /* Request registers 199-209 (only 200 regs exist, so 199-208 is 10 regs) */
    modbus_build_read_holding_regs(0x01, 195, 10, bad_frame, &bad_len);
    modbus_rtu_frame_t bad_req;
    modbus_rtu_parse_frame(bad_frame, bad_len, &bad_req);
    modbus_response_t bad_resp;
    modbus_device_process_request(&slave, &bad_req, &plc_map, &bad_resp);
    if (bad_resp.is_exception) {
        printf("Exception raised: %s (code 0x%02X)\n",
               modbus_exception_name(bad_resp.exception_code),
               bad_resp.exception_code);
    }

    /* Timing analysis */
    printf("\n--- Modbus Timing @ 9600 baud ---\n");
    uint32_t interframe_us, interchar_us;
    modbus_rtu_interframe_delay_us(9600, &interframe_us);
    modbus_rtu_interchar_delay_us(9600, &interchar_us);
    printf("Inter-frame delay (3.5 chars): %u us\n", interframe_us);
    printf("Inter-char delay (1.5 chars):  %u us\n", interchar_us);

    modbus_memory_map_free(&plc_map);
    printf("\nModbus RTU demo complete.\n");
    return 0;
}
