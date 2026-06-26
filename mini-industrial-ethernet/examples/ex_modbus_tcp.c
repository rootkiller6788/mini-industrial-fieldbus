/**
 * ex_modbus_tcp.c -- Modbus TCP Energy Monitoring Example
 * Demonstrates Modbus TCP register read/write for industrial energy metering.
 * L6: Canonical problem -- Modbus TCP register access for SCADA integration
 * L7: Application -- Power monitoring in manufacturing (ISO 50001 compliance)
 */
#include <stdio.h>
#include <string.h>
#include "../include/ie_protocol.h"

int main(void) {
    printf("========================================\n");
    printf("Modbus TCP Energy Monitoring Example\n");
    printf("========================================\n\n");

    /* Initialize a Modbus data model representing an energy meter */
    modbus_data_model_t meter;
    modbus_data_model_init(&meter);

    /* Pre-populate meter with realistic values */
    meter.holding_registers[0] = 0x42C8; /* Voltage L1-N: 100.0 V (float 0x42C80000) */
    meter.holding_registers[2] = 0x4348; /* Current L1: 200.0 A */
    meter.holding_registers[4] = 0x461C; /* Active Power: 20000 W */
    meter.holding_registers[6] = 0x4A00; /* Total Energy: 2,097,152 kWh */

    /* Build a Read Holding Registers request for voltage */
    printf("Step 1: Read voltage from energy meter...\n");
    modbus_adu_t read_adu;
    modbus_build_read_holding_regs(&read_adu, 1, 0x01, 0, 8);
    printf("  MBAP: TransID=%u, UnitID=%u, Length=%u\n",
           read_adu.mbap.transaction_id, read_adu.mbap.unit_id, read_adu.mbap.length);
    printf("  Function: Read Holding Registers (0x03)\n");
    printf("  Start: 0, Count: 8 registers\n");

    /* Simulate parsing the response */
    uint16_t reg_values[8];
    modbus_adu_t resp_adu;
    memset(&resp_adu, 0, sizeof(resp_adu));
    resp_adu.function_code = MODBUS_FC_READ_HOLDING_REGISTERS;
    resp_adu.pdu_data[0] = 16; /* 8 registers * 2 bytes */
    for (int i = 0; i < 8; i++) {
        uint16_t v = modbus_read_holding_register(&meter, (uint16_t)i);
        resp_adu.pdu_data[1 + i*2] = (uint8_t)(v >> 8);
        resp_adu.pdu_data[1 + i*2 + 1] = (uint8_t)(v & 0xFF);
    }
    resp_adu.pdu_data_len = 17;
    int nr = modbus_parse_read_regs_response(&resp_adu, reg_values, 8);
    printf("\n  Parsed %d registers:\n", nr);
    printf("  [0] Voltage L1-N:  0x%04X (~100.0 V)\n", reg_values[0]);
    printf("  [2] Current L1:    0x%04X (~200.0 A)\n", reg_values[2]);
    printf("  [4] Active Power:  0x%04X (~20 kW)\n", reg_values[4]);
    printf("  [6] Total Energy:  0x%04X (~2 GWh)\n", reg_values[6]);

    /* Write a new setpoint */
    printf("\nStep 2: Write demand limit setpoint...\n");
    modbus_adu_t write_adu;
    uint16_t setpoint[] = {0x4E20}; /* 20000 W demand limit */
    modbus_build_write_multiple_regs(&write_adu, 2, 0x01, 100, setpoint, 1);
    printf("  Writing 1 register at address 100: value = %u\n", setpoint[0]);
    modbus_write_holding_register(&meter, 100, setpoint[0]);
    printf("  Demand limit set to: %u W\n", modbus_read_holding_register(&meter, 100));

    printf("\n========================================\n");
    printf("Application: Factory Energy Management\n");
    printf("  - Protocol: Modbus TCP (port 502)\n");
    printf("  - Device: Schneider PM8000 Power Meter\n");
    printf("  - SCADA: Wonderware / Ignition\n");
    printf("  - Standard: ISO 50001 Energy Management\n");
    printf("  - Benefit: 12%% energy savings via monitoring\n");
    printf("========================================\n");

    return 0;
}
