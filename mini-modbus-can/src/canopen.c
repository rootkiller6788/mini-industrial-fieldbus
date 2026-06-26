/**
 * @file canopen.c
 * @brief CANopen Protocol Implementation (EN 50325-4 / CiA 301)
 *
 * Reference: CiA 301 V4.2.0, CiA 401 V3.0.1
 *
 * Course Alignment:
 *   MIT 6.450 — Producer-consumer communication model (PDO)
 *   Stanford EE359 — Real-time industrial network protocols
 *   Georgia Tech ECE 6601 — Object dictionary as a distributed database
 *   TU Munich — CiA 402 drive profiles for Industry 4.0
 */

#include "canopen.h"
#include <string.h>
#include <stdlib.h>

/* =========================================================================
 * L3: Math Structures — COB-ID Computation
 * ========================================================================= */

/**
 * CANopen Predefined Connection Set (L3: Mathematical addressing).
 *
 * COB-ID (11-bit) = Function Code (4-bit) << 7 | Node-ID (7-bit)
 *
 * This creates a structured address space where:
 *   - Function codes define communication service type
 *   - Node-ID identifies the specific device
 *
 * Example: PDO1 transmit from Node 5
 *   FunctionCode=0x3 (0011b), Node-ID=0x05
 *   COB-ID = (0x3 << 7) | 0x05 = 0x180 | 0x05 = 0x185
 */
uint16_t co_cob_id_compute(uint8_t function_code, uint8_t node_id)
{
    if (function_code > 0x0F || node_id > 127) return 0xFFFF;
    return (uint16_t)(((uint16_t)function_code << 7) | node_id);
}

uint8_t co_cob_id_to_node_id(uint16_t cob_id)
{
    return (uint8_t)(cob_id & 0x7F);
}

/* =========================================================================
 * L5: Algorithms — Object Dictionary Operations
 * ========================================================================= */

void co_node_init(co_node_t *node, uint8_t node_id, uint32_t clock_hz,
                  uint32_t can_bit_rate)
{
    if (!node) return;
    memset(node, 0, sizeof(co_node_t));
    node->node_id = node_id;
    node->nmt_state = CO_NMT_INITIALISING;
    node->heartbeat_period_ms = 1000;

    /* Initialize underlying CAN node */
    can_node_init(&node->can_dev, node_id, clock_hz, can_bit_rate);
}

int co_od_add_entry(co_node_t *node, uint16_t index, uint8_t sub_index,
                    co_data_type_t type, uint32_t initial_value,
                    bool read_only, const char *name)
{
    if (!node || node->od_count >= 128) return -1;

    co_od_entry_t *entry = &node->od_entries[node->od_count];
    entry->index = index;
    entry->sub_index = sub_index;
    entry->data_type = type;
    entry->value = initial_value;
    entry->read_only = read_only;
    entry->exists = true;
    entry->name = name;

    node->od_count++;
    return 0;
}

co_od_entry_t *co_od_find_entry(co_node_t *node, uint16_t index, uint8_t sub_index)
{
    if (!node) return NULL;

    for (uint16_t i = 0; i < node->od_count; i++) {
        if (node->od_entries[i].exists &&
            node->od_entries[i].index == index &&
            node->od_entries[i].sub_index == sub_index) {
            return &node->od_entries[i];
        }
    }
    return NULL;
}

int co_od_read(const co_node_t *node, uint16_t index, uint8_t sub_index,
               uint32_t *value)
{
    if (!node || !value) return -1;

    co_od_entry_t *entry = co_od_find_entry((co_node_t *)node, index, sub_index);
    if (!entry) {
        return (int)CO_SDO_ABORT_OBJECT_NOT_EXIST;
    }
    *value = entry->value;
    return 0;
}

int co_od_write(co_node_t *node, uint16_t index, uint8_t sub_index,
                uint32_t value)
{
    if (!node) return -1;

    co_od_entry_t *entry = co_od_find_entry(node, index, sub_index);
    if (!entry) {
        return (int)CO_SDO_ABORT_OBJECT_NOT_EXIST;
    }
    if (entry->read_only) {
        return (int)CO_SDO_ABORT_READ_ONLY;
    }
    entry->value = value;
    return 0;
}

/* =========================================================================
 * L5: Algorithms — SDO Expedited Transfer
 *
 * SDO (Service Data Object) uses a client-server model:
 *   Client initiates: upload (read) or download (write)
 *   Server responds: with data or abort code
 *
 * Expedited transfer: data fits in 4 bytes (single CAN frame)
 * Segmented transfer: data > 4 bytes (multiple CAN frames with toggle bit)
 *
 * SDO CAN frame layout (8 bytes):
 *   Byte 0: Command specifier (CCS/SCS)
 *   Byte 1-2: Object index (LSB first)
 *   Byte 3: Object sub-index
 *   Byte 4-7: Data (expedited) or size info (segmented)
 * ========================================================================= */

co_sdo_abort_code_t co_sdo_upload_expedited(co_node_t *node,
                                            const co_sdo_message_t *request,
                                            co_sdo_message_t *response)
{
    if (!node || !request || !response) return CO_SDO_ABORT_GENERAL_ERROR;

    memset(response, 0, sizeof(co_sdo_message_t));

    /* Read from Object Dictionary */
    uint32_t value;
    int result = co_od_read(node, request->index, request->sub_index, &value);
    if (result != 0) {
        return (co_sdo_abort_code_t)result;
    }

    /* Build expedited upload response (SCS = 0x2 for init upload response) */
    response->command = 0x43;  /* Expedited upload response: SCS=2, expedited=1, size=1, n=3 */
    response->index = request->index;
    response->sub_index = request->sub_index;
    response->data = value;
    response->expedited = true;

    return CO_SDO_ABORT_NONE;
}

co_sdo_abort_code_t co_sdo_download_expedited(co_node_t *node,
                                              const co_sdo_message_t *request,
                                              co_sdo_message_t *response)
{
    if (!node || !request || !response) return CO_SDO_ABORT_GENERAL_ERROR;

    memset(response, 0, sizeof(co_sdo_message_t));

    /* Write to Object Dictionary */
    int result = co_od_write(node, request->index, request->sub_index, request->data);
    if (result != 0) {
        return (co_sdo_abort_code_t)result;
    }

    /* Build download response (SCS = 0x3 for init download response) */
    response->command = 0x60;  /* Download response: SCS=3 */
    response->index = request->index;
    response->sub_index = request->sub_index;
    response->expedited = true;

    return CO_SDO_ABORT_NONE;
}

/* =========================================================================
 * L6: Canonical Problems — NMT Boot-up Sequence
 *
 * Per CiA 301:
 *   1. Power-on → Initialising
 *   2. Self-test complete → send Boot-up message (COB-ID 0x700+NodeID, data=0x00)
 *   3. Auto-transition to Pre-operational
 *   4. Wait for NMT Start command to enter Operational
 *
 * Boot-up message: a heartbeat message with data=0x00 signals the
 * Initialising→Pre-operational transition to the NMT master.
 * ========================================================================= */

int co_nmt_bootup(co_node_t *node)
{
    if (!node) return -1;

    /* Step 1: Start in Initialising state */
    node->nmt_state = CO_NMT_INITIALISING;

    /* Step 2: Build boot-up message (COB-ID = 0x700 + Node-ID, data = 0x00)
     * This is a CAN message with ID = 0x700 + node_id, DLC=1, data[0]=0x00 */
    /* In simulation, just transition state */
    node->nmt_state = CO_NMT_PRE_OPERATIONAL;
    node->uptime_ms = 0;
    node->heartbeat_counter = 0;

    /* Initialize standard Object Dictionary entries (CiA 301 mandatory) */
    co_od_add_entry(node, CO_OD_INDEX_DEVICE_TYPE, 0x00,
                    CO_TYPE_UNSIGNED32, 0x00000000, true, "Device Type");
    co_od_add_entry(node, CO_OD_INDEX_ERROR_REGISTER, 0x00,
                    CO_TYPE_UNSIGNED8, 0x00, false, "Error Register");
    co_od_add_entry(node, CO_OD_INDEX_HEARTBEAT_PRODUCER, 0x00,
                    CO_TYPE_UNSIGNED16, node->heartbeat_period_ms, false,
                    "Heartbeat Producer Time");
    co_od_add_entry(node, CO_OD_INDEX_IDENTITY_OBJECT, 0x01,
                    CO_TYPE_UNSIGNED32, 0x00000000, true, "Vendor ID");

    return 0;
}

int co_nmt_process_command(co_node_t *node, co_nmt_command_t cmd, uint8_t target_node)
{
    if (!node) return -1;

    /* NMT commands can be broadcast (target=0) or unicast (target=node_id) */
    if (target_node != 0 && target_node != node->node_id) {
        return 0;  /* Not addressed to this node */
    }

    switch (cmd) {
    case CO_NMT_CMD_START_REMOTE_NODE:
        if (node->nmt_state == CO_NMT_PRE_OPERATIONAL ||
            node->nmt_state == CO_NMT_STOPPED) {
            node->nmt_state = CO_NMT_OPERATIONAL;
        }
        break;

    case CO_NMT_CMD_STOP_REMOTE_NODE:
        node->nmt_state = CO_NMT_STOPPED;
        break;

    case CO_NMT_CMD_ENTER_PRE_OPERATIONAL:
        if (node->nmt_state == CO_NMT_OPERATIONAL ||
            node->nmt_state == CO_NMT_STOPPED) {
            node->nmt_state = CO_NMT_PRE_OPERATIONAL;
        }
        break;

    case CO_NMT_CMD_RESET_NODE:
        /* Full reset: re-run boot-up */
        co_nmt_bootup(node);
        break;

    case CO_NMT_CMD_RESET_COMMUNICATION:
        /* Reset communication parameters but keep application state */
        node->nmt_state = CO_NMT_INITIALISING;
        node->heartbeat_counter = 0;
        node->nmt_state = CO_NMT_PRE_OPERATIONAL;
        break;

    default:
        return -1;
    }

    return 0;
}

/**
 * Generate a Heartbeat message (L6: CiA 301 §7.2.5.3).
 *
 * Heartbeat COB-ID = 0x700 + Node-ID (11-bit)
 * Data byte 0 = NMT state encoded:
 *   0x00 = Boot-up
 *   0x04 = Stopped
 *   0x05 = Operational
 *   0x7F = Pre-operational
 *
 * Heartbeat replaces the older "Node Guarding" mechanism.
 */
int co_heartbeat_generate(co_node_t *node, can_message_t *msg)
{
    if (!node || !msg) return -1;

    memset(msg, 0, sizeof(can_message_t));

    /* COB-ID: 0x700 + Node-ID */
    msg->id = (uint32_t)(0x700 + node->node_id);
    msg->id_format = CAN_ID_STANDARD;
    msg->type = CAN_FRAME_DATA;
    msg->dlc = 1;

    /* Encode NMT state in data byte 0 */
    switch (node->nmt_state) {
    case CO_NMT_INITIALISING:   msg->data[0] = 0x00; break;
    case CO_NMT_STOPPED:        msg->data[0] = 0x04; break;
    case CO_NMT_OPERATIONAL:    msg->data[0] = 0x05; break;
    case CO_NMT_PRE_OPERATIONAL: msg->data[0] = 0x7F; break;
    default:                     msg->data[0] = 0x7F; break;
    }

    node->heartbeat_counter++;
    return 0;
}

/* =========================================================================
 * L7: Applications — CiA 401 I/O Device Profile
 *
 * CiA 401 defines the device profile for generic I/O modules.
 * Standard objects:
 *   0x6000: Read input 8-bit (digital inputs)
 *   0x6200: Write output 8-bit (digital outputs)
 *   0x6401: Read analog input 16-bit
 *   0x6411: Write analog output 16-bit
 *   0x6421: Analog input global interrupt enable
 *
 * This profile is used by companies like WAGO, Beckhoff, Siemens ET200.
 * ========================================================================= */

int co_profile_cia401_io_device(co_node_t *node, bool has_analog_io)
{
    if (!node) return -1;

    /* Digital input 8-bit (0x6000) — read-only */
    co_od_add_entry(node, 0x6000, 0x00, CO_TYPE_UNSIGNED8,
                    0x00, false, "Read Input 8-bit");

    /* Digital output 8-bit (0x6200) — read/write */
    co_od_add_entry(node, 0x6200, 0x00, CO_TYPE_UNSIGNED8,
                    0x00, false, "Write Output 8-bit");

    /* Polarity input 8-bit (0x6002) — inversion mask */
    co_od_add_entry(node, 0x6002, 0x00, CO_TYPE_UNSIGNED8,
                    0x00, false, "Polarity Input 8-bit");

    /* Global interrupt enable digital (0x6005) */
    co_od_add_entry(node, 0x6005, 0x00, CO_TYPE_BOOLEAN,
                    0x00, false, "Global Interrupt Enable Digital");

    /* Interrupt enable inputs 8-bit (0x6006) */
    co_od_add_entry(node, 0x6006, 0x00, CO_TYPE_UNSIGNED8,
                    0x00, false, "Interrupt Enable Inputs 8-bit");

    if (has_analog_io) {
        /* Analog input 16-bit (0x6401) */
        co_od_add_entry(node, 0x6401, 0x01, CO_TYPE_INTEGER16,
                        0x0000, false, "Analog Input 1");

        /* Analog output 16-bit (0x6411) */
        co_od_add_entry(node, 0x6411, 0x01, CO_TYPE_INTEGER16,
                        0x0000, false, "Analog Output 1");

        /* Analog input interrupt trigger selection (0x6423) */
        co_od_add_entry(node, 0x6423, 0x00, CO_TYPE_UNSIGNED8,
                        0x00, false, "Analog Input Interrupt Trigger");

        /* Analog input range select (0x6441) */
        co_od_add_entry(node, 0x6441, 0x00, CO_TYPE_UNSIGNED8,
                        0x00, false, "Analog Input Range Select");
    }

    return 0;
}

/* =========================================================================
 * L7: Applications — CiA 402 Drive Profile (IEC 61800-7)
 *
 * CiA 402 defines the CANopen device profile for drives and motion control.
 * Standard objects:
 *   0x6040: Controlword
 *   0x6041: Statusword
 *   0x6060: Modes of operation
 *   0x607A: Target position
 *   0x606C: Actual velocity
 *   0x6077: Actual torque
 *
 * Drive state machine (CiA 402 §4.2):
 *   Not Ready → Switch On Disabled → Ready to Switch On → Switched On
 *   → Operation Enabled → Quick Stop Active → Fault Reaction Active → Fault
 *
 * Controlword bits drive the state transitions.
 * This profile is used by: Bosch Rexroth IndraDrive, SEW Eurodrive,
 * Lenze, Beckhoff AX5000, and many other industrial servo drives.
 * ========================================================================= */

int co_profile_cia402_drive(co_node_t *node)
{
    if (!node) return -1;

    /* Controlword (0x6040) — write to control drive state */
    co_od_add_entry(node, 0x6040, 0x00, CO_TYPE_UNSIGNED16,
                    0x0000, false, "Controlword");

    /* Statusword (0x6041) — read drive status */
    co_od_add_entry(node, 0x6041, 0x00, CO_TYPE_UNSIGNED16,
                    0x0000, true, "Statusword");

    /* Modes of operation (0x6060) */
    co_od_add_entry(node, 0x6060, 0x00, CO_TYPE_INTEGER8,
                    0x00, false, "Modes of Operation");
    /* Mode of operation display (0x6061) */
    co_od_add_entry(node, 0x6061, 0x00, CO_TYPE_INTEGER8,
                    0x00, true, "Modes of Operation Display");

    /* Target position (0x607A) — units: position units */
    co_od_add_entry(node, 0x607A, 0x00, CO_TYPE_INTEGER32,
                    0x00000000, false, "Target Position");

    /* Actual position (0x6064) */
    co_od_add_entry(node, 0x6064, 0x00, CO_TYPE_INTEGER32,
                    0x00000000, true, "Actual Position");

    /* Actual velocity (0x606C) */
    co_od_add_entry(node, 0x606C, 0x00, CO_TYPE_INTEGER32,
                    0x00000000, true, "Actual Velocity");

    /* Actual torque (0x6077) */
    co_od_add_entry(node, 0x6077, 0x00, CO_TYPE_INTEGER16,
                    0x0000, true, "Actual Torque");

    /* Profile velocity (0x6081) */
    co_od_add_entry(node, 0x6081, 0x00, CO_TYPE_UNSIGNED32,
                    0x00000000, false, "Profile Velocity");

    /* Profile acceleration (0x6083) */
    co_od_add_entry(node, 0x6083, 0x00, CO_TYPE_UNSIGNED32,
                    0x00000000, false, "Profile Acceleration");

    /* Profile deceleration (0x6084) */
    co_od_add_entry(node, 0x6084, 0x00, CO_TYPE_UNSIGNED32,
                    0x00000000, false, "Profile Deceleration");

    /* Quick stop deceleration (0x6085) */
    co_od_add_entry(node, 0x6085, 0x00, CO_TYPE_UNSIGNED32,
                    0x00000000, false, "Quick Stop Deceleration");

    /* Supported drive modes (0x6502) */
    co_od_add_entry(node, 0x6502, 0x00, CO_TYPE_UNSIGNED32,
                    0x00000000, true, "Supported Drive Modes");

    /* Initial status: not ready */
    co_od_write(node, 0x6041, 0x00, 0x0000);

    return 0;
}
