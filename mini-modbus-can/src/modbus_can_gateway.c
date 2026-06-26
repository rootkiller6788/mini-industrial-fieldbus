/**
 * @file modbus_can_gateway.c
 * @brief Modbus-to-CANopen Protocol Gateway Implementation
 *
 * Course Alignment:
 *   MIT 6.450 — Protocol conversion as a networking problem
 *   Stanford EE359 — Industrial IoT interoperability
 *   Georgia Tech ECE 6601 — Multi-protocol gateway architectures
 *   TU Munich — Industry 4.0 system integration
 */

#include "modbus_can_gateway.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

/* =========================================================================
 * L3: Math Structures — Address Translation
 * ========================================================================= */

/**
 * Default Modbus-to-CANopen address mapping (L3).
 *
 * Direct mapping (when no explicit mapping table entry exists):
 *   Modbus Coil 0x0000 → CANopen 0x6000 (digital inputs)
 *   Modbus Holding Register 0x0000 → CANopen 0x2000 (manufacturer area)
 *   Modbus Input Register 0x0000 → CANopen 0x6401 (analog inputs)
 */
int gw_translate_mb_to_co(modbus_table_t mb_table, uint16_t mb_addr,
                          uint16_t *co_index, uint8_t *co_subindex)
{
    if (!co_index || !co_subindex) return -1;

    switch (mb_table) {
    case MODBUS_TABLE_COILS:
        /* Map coils to CiA 401 digital outputs */
        *co_index = 0x6200;
        *co_subindex = (uint8_t)((mb_addr / 8) + 1);
        return 0;
    case MODBUS_TABLE_DISCRETE_INPUTS:
        *co_index = 0x6000;
        *co_subindex = (uint8_t)((mb_addr / 8) + 1);
        return 0;
    case MODBUS_TABLE_HOLDING_REGS:
        /* Manufacturer-specific area: 0x2000 + offset */
        *co_index = (uint16_t)(0x2000 + mb_addr);
        *co_subindex = 0x00;
        return 0;
    case MODBUS_TABLE_INPUT_REGS:
        /* Analog input area */
        *co_index = 0x6401;
        *co_subindex = (uint8_t)(mb_addr + 1);
        return 0;
    default:
        return -1;
    }
}

/**
 * Data scaling for cross-protocol conversion (L3).
 *
 * CAN_value = Modbus_value * scale + offset
 *
 * Modbus uses unsigned 16-bit registers (0-65535).
 * CANopen uses various data types (int8, int16, int32, uint32, etc.).
 *
 * Common scale factors:
 *   Temperature: Modbus raw 0-65535 → °C: scale=0.01, offset=-273.15
 *   Pressure: 0-65535 → 0-100 bar: scale=0.001526
 *   4-20mA: 0-65535 → 4-20 mA: scale=0.000244, offset=4.0
 */
uint32_t gw_scale_value(uint16_t mb_value, double scale, double offset)
{
    double result = (double)mb_value * scale + offset;
    if (result < 0.0) result = 0.0;
    if (result > 4294967295.0) result = 4294967295.0;
    return (uint32_t)result;
}

uint16_t gw_unscale_value(uint32_t co_value, double scale, double offset)
{
    if (scale == 0.0) return 0;
    double result = ((double)co_value - offset) / scale;
    if (result < 0.0) result = 0.0;
    if (result > 65535.0) result = 65535.0;
    return (uint16_t)result;
}

/* =========================================================================
 * L5: Algorithms — Gateway Engine
 * ========================================================================= */

void gw_init(gw_context_t *gw)
{
    if (!gw) return;
    memset(gw, 0, sizeof(gw_context_t));
    gw->status = GW_STATUS_IDLE;
    gw->running = false;
    gw->tcp_enabled = false;
    gw->mapping_count = 0;
    gw->default_co_node = 1;
    gw->transaction_timeout_ms = 500;

    /* Initialize sub-modules */
    modbus_rtu_master_init(&gw->mb_master, MODBUS_RTU_BAUD_19200, MODBUS_RTU_PARITY_NONE);
    modbus_tcp_client_init(&gw->mb_tcp_client, 0, MODBUS_TCP_PORT);
    co_node_init(&gw->co_node, 1, 8000000, 500000);
    gw->can_dev = &gw->co_node.can_dev;
}

int gw_add_mapping(gw_context_t *gw, const gw_mapping_entry_t *entry)
{
    if (!gw || !entry || gw->mapping_count >= GW_MAX_MAPPINGS) return -1;

    memcpy(&gw->mappings[gw->mapping_count], entry, sizeof(gw_mapping_entry_t));
    gw->mapping_count++;
    return 0;
}

int gw_find_mapping(const gw_context_t *gw, modbus_table_t table, uint16_t addr)
{
    if (!gw) return -1;

    for (uint16_t i = 0; i < gw->mapping_count; i++) {
        if (gw->mappings[i].mb_table == table &&
            addr >= gw->mappings[i].mb_addr &&
            addr < gw->mappings[i].mb_addr + gw->mappings[i].mb_count) {
            return (int)i;
        }
    }
    return -1;
}

int gw_remove_mapping(gw_context_t *gw, uint16_t mapping_idx)
{
    if (!gw || mapping_idx >= gw->mapping_count) return -1;

    /* Shift remaining entries down */
    for (uint16_t i = mapping_idx; i < gw->mapping_count - 1; i++) {
        gw->mappings[i] = gw->mappings[i + 1];
    }
    gw->mapping_count--;
    memset(&gw->mappings[gw->mapping_count], 0, sizeof(gw_mapping_entry_t));

    return 0;
}

/* =========================================================================
 * L6: Canonical Problems — Gateway Transactions
 * ========================================================================= */

/**
 * Modbus-to-CANopen bridge transaction (L6).
 *
 * This implements the core gateway function:
 *   1. Read value from Modbus slave register
 *   2. Apply scaling transformation
 *   3. Write to CANopen Object Dictionary via SDO
 *
 * This is the fundamental cross-protocol operation.
 */
gw_status_t gw_mb_to_co_bridge(gw_context_t *gw, uint16_t entry_idx,
                               modbus_slave_t *mb_slave)
{
    if (!gw || !mb_slave || entry_idx >= gw->mapping_count)
        return GW_STATUS_ERROR_ROUTING;

    gw_mapping_entry_t *mapping = &gw->mappings[entry_idx];
    gw->status = GW_STATUS_PROCESSING;

    /* Step 1: Read from Modbus */
    uint16_t mb_value = 0;
    int mb_result;

    switch (mapping->mb_table) {
    case MODBUS_TABLE_COILS: {
        bool coil_val;
        mb_result = modbus_read_coils(mb_slave, mapping->mb_addr, 1, &coil_val);
        mb_value = coil_val ? 1 : 0;
        break;
    }
    case MODBUS_TABLE_HOLDING_REGS:
        mb_result = modbus_read_holding_registers(mb_slave, mapping->mb_addr, 1, &mb_value);
        break;
    case MODBUS_TABLE_INPUT_REGS:
        /* Input registers are read-only; simulate by reading holding regs mapping */
        mb_result = 0;
        if (mb_slave->num_input_regs > mapping->mb_addr) {
            mb_value = mb_slave->input_regs[mapping->mb_addr];
        }
        break;
    default:
        return GW_STATUS_ERROR_PROTOCOL;
    }

    if (mb_result != 0) {
        gw->stats.protocol_error_count++;
        gw->status = GW_STATUS_ERROR_PROTOCOL;
        return GW_STATUS_ERROR_PROTOCOL;
    }

    /* Step 2: Scale value */
    uint32_t co_value = gw_scale_value(mb_value, mapping->scale, mapping->offset);

    /* Step 3: Write to CANopen OD */
    int co_result = co_od_write(&gw->co_node, mapping->co_od_index,
                                mapping->co_od_subindex, co_value);

    if (co_result != 0) {
        gw->stats.protocol_error_count++;
        gw->status = GW_STATUS_ERROR_PROTOCOL;
        return GW_STATUS_ERROR_PROTOCOL;
    }

    /* Success */
    gw->stats.modbus_to_can_count++;
    gw->stats.success_count++;
    gw->stats.total_bytes_forwarded += 2;
    gw->status = GW_STATUS_SUCCESS;

    return GW_STATUS_SUCCESS;
}

/**
 * CANopen-to-Modbus bridge (reverse direction) (L6).
 *
 * Used when CANopen sensor data needs to be forwarded to a Modbus SCADA system.
 */
gw_status_t gw_co_to_mb_bridge(gw_context_t *gw, uint16_t entry_idx,
                               modbus_slave_t *mb_slave)
{
    if (!gw || !mb_slave || entry_idx >= gw->mapping_count)
        return GW_STATUS_ERROR_ROUTING;

    gw_mapping_entry_t *mapping = &gw->mappings[entry_idx];
    gw->status = GW_STATUS_PROCESSING;

    /* Step 1: Read from CANopen OD */
    uint32_t co_value = 0;
    int co_result = co_od_read(&gw->co_node, mapping->co_od_index,
                               mapping->co_od_subindex, &co_value);

    if (co_result != 0) {
        gw->stats.protocol_error_count++;
        gw->status = GW_STATUS_ERROR_PROTOCOL;
        return GW_STATUS_ERROR_PROTOCOL;
    }

    /* Step 2: Unscale value */
    uint16_t mb_value = gw_unscale_value(co_value, mapping->scale, mapping->offset);

    /* Step 3: Write to Modbus */
    int mb_result = 0;
    switch (mapping->mb_table) {
    case MODBUS_TABLE_HOLDING_REGS:
        mb_result = modbus_write_single_register(mb_slave, mapping->mb_addr, mb_value);
        break;
    case MODBUS_TABLE_COILS:
        mb_result = modbus_write_single_coil(mb_slave, mapping->mb_addr, (mb_value != 0));
        break;
    default:
        return GW_STATUS_ERROR_PROTOCOL;
    }

    if (mb_result != 0) {
        gw->stats.protocol_error_count++;
        gw->status = GW_STATUS_ERROR_PROTOCOL;
        return GW_STATUS_ERROR_PROTOCOL;
    }

    gw->stats.can_to_modbus_count++;
    gw->stats.success_count++;
    gw->stats.total_bytes_forwarded += 2;
    gw->status = GW_STATUS_SUCCESS;

    return GW_STATUS_SUCCESS;
}

/**
 * Poll all Modbus→CANopen mappings in batch (L6).
 */
int gw_poll_all_mb_to_co(gw_context_t *gw, modbus_slave_t *mb_slave)
{
    if (!gw || !mb_slave) return -1;

    int success_count = 0;
    for (uint16_t i = 0; i < gw->mapping_count; i++) {
        if (gw->mappings[i].direction == GW_DIR_MODBUS_TO_CAN ||
            gw->mappings[i].direction == GW_DIR_MODBUS_TO_CAN) {
            gw_status_t result = gw_mb_to_co_bridge(gw, i, mb_slave);
            if (result == GW_STATUS_SUCCESS) {
                success_count++;
            }
        }
    }
    return success_count;
}

/**
 * Diagnostic heartbeat check (L6).
 *
 * Uses CANopen heartbeat to verify all mapped CANopen nodes are alive.
 * In a real implementation, this would monitor for heartbeat timeouts.
 * Here we simulate by checking that the gateway's own CAN node is functional.
 */
int gw_diagnostic_heartbeat_check(gw_context_t *gw, uint8_t *dead_nodes,
                                  uint8_t *dead_count)
{
    if (!gw || !dead_nodes || !dead_count) return -1;

    *dead_count = 0;

    /* Check gateway's own heartbeat capability */
    can_message_t hb_msg;
    if (co_heartbeat_generate(&gw->co_node, &hb_msg) != 0) {
        dead_nodes[(*dead_count)++] = gw->co_node.node_id;
    }

    /* In a full implementation: iterate over all mapped nodes,
     * check last heartbeat timestamp, mark timed-out nodes */

    return 0;
}

/* =========================================================================
 * L7: Applications — Factory Floor Integration Profile
 *
 * Typical factory automation scenario (L7 Application):
 *   PLC with Modbus RTU/TCP ↔ Servo Drive with CANopen CiA 402
 *
 * Mappings:
 *   PLC writes Controlword (Modbus HR 0) → Drive Controlword (CANopen 0x6040)
 *   PLC writes Target Position (Modbus HR 2) → Target Position (CANopen 0x607A)
 *   PLC reads Statusword (Modbus IR 0) ← Drive Statusword (CANopen 0x6041)
 *   PLC reads Actual Velocity (Modbus IR 2) ← Actual Velocity (CANopen 0x606C)
 *
 * This is the most common gateway use case in discrete manufacturing.
 * ========================================================================= */

int gw_profile_factory_floor(gw_context_t *gw)
{
    if (!gw) return -1;

    gw_mapping_entry_t entry;

    /* 1. Modbus HR 0x0000 → CANopen Controlword (0x6040) */
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_HOLDING_REGS;
    entry.mb_addr = 0x0000;
    entry.mb_count = 1;
    entry.co_node_id = 2;  /* Assume drive is Node 2 */
    entry.co_od_index = 0x6040;
    entry.co_od_subindex = 0x00;
    entry.scale = 1.0;
    entry.offset = 0.0;
    entry.direction = GW_DIR_MODBUS_TO_CAN;
    strncpy(entry.label, "Controlword", sizeof(entry.label) - 1);
    gw_add_mapping(gw, &entry);

    /* 2. Modbus HR 0x0002 → CANopen Target Position (0x607A, 32-bit) */
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_HOLDING_REGS;
    entry.mb_addr = 0x0002;
    entry.mb_count = 2;  /* 2 registers = 32-bit position */
    entry.co_node_id = 2;
    entry.co_od_index = 0x607A;
    entry.co_od_subindex = 0x00;
    entry.scale = 1.0;
    entry.offset = 0.0;
    entry.direction = GW_DIR_MODBUS_TO_CAN;
    strncpy(entry.label, "Target Position", sizeof(entry.label) - 1);
    gw_add_mapping(gw, &entry);

    /* 3. CANopen Statusword (0x6041) → Modbus IR 0x0000 */
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_INPUT_REGS;
    entry.mb_addr = 0x0000;
    entry.mb_count = 1;
    entry.co_node_id = 2;
    entry.co_od_index = 0x6041;
    entry.co_od_subindex = 0x00;
    entry.scale = 1.0;
    entry.offset = 0.0;
    entry.direction = GW_DIR_CAN_TO_MODBUS;
    strncpy(entry.label, "Statusword", sizeof(entry.label) - 1);
    gw_add_mapping(gw, &entry);

    /* 4. CANopen Actual Velocity (0x606C) → Modbus IR 0x0002 */
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_INPUT_REGS;
    entry.mb_addr = 0x0002;
    entry.mb_count = 2;
    entry.co_node_id = 2;
    entry.co_od_index = 0x606C;
    entry.co_od_subindex = 0x00;
    entry.scale = 1.0;
    entry.offset = 0.0;
    entry.direction = GW_DIR_CAN_TO_MODBUS;
    strncpy(entry.label, "Actual Velocity", sizeof(entry.label) - 1);
    gw_add_mapping(gw, &entry);

    gw->stats.uptime_seconds = 0;
    return 0;
}

/**
 * Building automation gateway profile (L7 Application).
 *
 * Scenario: Building Management System (BMS) with Modbus TCP
 *          ↔ CANopen-based room sensors and actuators.
 *
 * This is typical for smart buildings using:
 *   - Modbus for legacy HVAC controllers (BACnet-to-Modbus gateways)
 *   - CANopen for modern sensor/actuator networks (elevator, lighting, HVAC)
 *
 * ISO 16484-5 (BACnet) interoperability is common in building automation.
 */
int gw_profile_building_automation(gw_context_t *gw)
{
    if (!gw) return -1;

    gw_mapping_entry_t entry;

    /* Temperature setpoint: Modbus HR 0x0000 → CANopen 0x2000 (room temp SP) */
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_HOLDING_REGS;
    entry.mb_addr = 0x0000;
    entry.mb_count = 1;
    entry.co_node_id = 10;
    entry.co_od_index = 0x2000;
    entry.co_od_subindex = 0x00;
    entry.scale = 0.1;    /* Modbus raw * 0.1 = °C */
    entry.offset = 0.0;
    entry.direction = GW_DIR_MODBUS_TO_CAN;
    strncpy(entry.label, "Room Temp Setpoint", sizeof(entry.label) - 1);
    gw_add_mapping(gw, &entry);

    /* Actual temperature: CANopen 0x6401 (analog input) → Modbus IR 0x0000 */
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_INPUT_REGS;
    entry.mb_addr = 0x0000;
    entry.mb_count = 1;
    entry.co_node_id = 10;
    entry.co_od_index = 0x6401;
    entry.co_od_subindex = 0x01;
    entry.scale = 0.1;
    entry.offset = 0.0;
    entry.direction = GW_DIR_CAN_TO_MODBUS;
    strncpy(entry.label, "Actual Room Temp", sizeof(entry.label) - 1);
    gw_add_mapping(gw, &entry);

    /* Humidity: CANopen 0x6401 sub2 → Modbus IR 0x0002 */
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_INPUT_REGS;
    entry.mb_addr = 0x0002;
    entry.mb_count = 1;
    entry.co_node_id = 10;
    entry.co_od_index = 0x6401;
    entry.co_od_subindex = 0x02;
    entry.scale = 0.01;   /* 0-10000 → 0-100% RH */
    entry.offset = 0.0;
    entry.direction = GW_DIR_CAN_TO_MODBUS;
    strncpy(entry.label, "Humidity", sizeof(entry.label) - 1);
    gw_add_mapping(gw, &entry);

    /* Fan speed command: Modbus HR 0x0002 → CANopen 0x2001 */
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_HOLDING_REGS;
    entry.mb_addr = 0x0002;
    entry.mb_count = 1;
    entry.co_node_id = 11;  /* Fan controller is Node 11 */
    entry.co_od_index = 0x2001;
    entry.co_od_subindex = 0x00;
    entry.scale = 1.0;     /* 0-100% direct */
    entry.offset = 0.0;
    entry.direction = GW_DIR_MODBUS_TO_CAN;
    strncpy(entry.label, "Fan Speed", sizeof(entry.label) - 1);
    gw_add_mapping(gw, &entry);

    return 0;
}

/* =========================================================================
 * L8: Advanced Topics — CAN FD Gateway Analysis
 * ========================================================================= */

/**
 * CAN FD throughput improvement for gateway (L8 Advanced Topic).
 *
 * CAN FD (ISO 11898-1:2015) extends classic CAN:
 *   - Payload: up to 64 bytes (vs. 8 bytes)
 *   - Data phase bit rate: up to 8 Mbps (vs. 1 Mbps)
 *   - Uses BRS (Bit Rate Switch) to accelerate data phase
 *
 * For a gateway, this means:
 *   - 8 Modbus registers (16 bytes) in 1 CAN FD frame vs. 2 classic CAN frames
 *   - Higher throughput reduces gateway latency
 *
 * Improvement factor = (registers per CAN FD frame) / (registers per classic CAN frame)
 *                    = (64/2) / (8/2) = 32/4 = 8
 *
 * Accounting for arbitration: classic CAN data phase at 1 Mbps,
 *   CAN FD data phase at 5 Mbps → additional 5x throughput gain.
 * Total improvement: up to 40x for bulk data transfers.
 */
double gw_canfd_improvement_factor(uint16_t mb_regs_per_transaction)
{
    if (mb_regs_per_transaction == 0) return 1.0;

    /* Classic CAN: 8 data bytes = 4 registers per frame */
    double classic_frames = (double)(mb_regs_per_transaction + 3) / 4.0;

    /* CAN FD: 64 data bytes = 32 registers per frame */
    double canfd_frames = (double)(mb_regs_per_transaction + 31) / 32.0;

    /* CAN FD data phase at 5x bit rate gives 5x throughput for data field */
    double classic_time = classic_frames;  /* Normalized */
    double canfd_time = canfd_frames / 5.0;

    return classic_time / canfd_time;
}

/**
 * Check if gateway would benefit from CAN FD (L8).
 *
 * Heuristic: if the average mapping has contiguous registers that
 * would benefit from larger payload, CAN FD is recommended.
 */
bool gw_recommends_canfd(const gw_context_t *gw)
{
    if (!gw || gw->mapping_count == 0) return false;

    uint16_t total_mb_regs = 0;

    for (uint16_t i = 0; i < gw->mapping_count; i++) {
        total_mb_regs += gw->mappings[i].mb_count;
    }

    /* Average registers per mapping */
    double avg_regs = (double)total_mb_regs / (double)gw->mapping_count;

    /* If any mapping needs > 4 registers (exceeds 1 classic CAN frame),
     * or average > 2, CAN FD would help */
    for (uint16_t i = 0; i < gw->mapping_count; i++) {
        if (gw->mappings[i].mb_count > 4) return true;
    }

    return avg_regs > 2.0;
}

/* =========================================================================
 * Utility Functions
 * ========================================================================= */

const char *gw_status_name(gw_status_t status)
{
    switch (status) {
    case GW_STATUS_IDLE:             return "Idle";
    case GW_STATUS_PROCESSING:       return "Processing";
    case GW_STATUS_SUCCESS:          return "Success";
    case GW_STATUS_ERROR_TIMEOUT:    return "Error: Timeout";
    case GW_STATUS_ERROR_PROTOCOL:   return "Error: Protocol";
    case GW_STATUS_ERROR_ROUTING:    return "Error: Routing";
    default:                         return "Unknown";
    }
}

void gw_stats_reset(gw_statistics_t *stats)
{
    if (!stats) return;
    memset(stats, 0, sizeof(gw_statistics_t));
}

void gw_stats_print(const gw_statistics_t *stats)
{
    if (!stats) return;
    printf("=== Gateway Statistics ===\n");
    printf("  Modbus→CAN:    %u\n", (unsigned int)stats->modbus_to_can_count);
    printf("  CAN→Modbus:    %u\n", (unsigned int)stats->can_to_modbus_count);
    printf("  Success:       %u\n", (unsigned int)stats->success_count);
    printf("  Timeouts:      %u\n", (unsigned int)stats->timeout_count);
    printf("  Proto Errors:  %u\n", (unsigned int)stats->protocol_error_count);
    printf("  Routing Errors:%u\n", (unsigned int)stats->routing_error_count);
    printf("  Bytes Fwd:     %u\n", (unsigned int)stats->total_bytes_forwarded);
    printf("  Avg Latency:   %.1f us\n", stats->avg_latency_us);
    printf("  Uptime:        %u s\n", (unsigned int)stats->uptime_seconds);
}
