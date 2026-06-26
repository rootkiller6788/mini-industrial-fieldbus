/**
 * @file fbg_protocol.c
 * @brief Protocol-specific implementations — Modbus services, CANopen NMT, PROFIBUS FSM (L2/L3)
 *
 * L2: Service primitives (read, write, subscribe)
 * L3: Finite state machines (CANopen NMT, PROFIBUS DP master/slave FSM)
 *
 * Reference: CiA 301 (CANopen), IEC 61158 Type 3 (PROFIBUS), MODBUS spec
 */

#include "fbg_protocol.h"
#include <string.h>

/*===========================================================================
 * L2: Modbus Request Validation (Protocol Sanity Checks)
 *===========================================================================*/

fbg_error_t fbg_modbus_validate_request(const modbus_request_t *req)
{
    if (!req) return FBG_ERR_PARAM_INVALID;

    /* Slave address: 0=broadcast, 1-247=unicast */
    if (req->slave_addr > 247 && req->slave_addr != 255) {
        return FBG_ERR_ADDR_OUT_OF_RANGE;
    }

    /* Check function code is valid */
    if (!fbg_modbus_fc_valid(req->function_code)) {
        return FBG_ERR_UNSUPPORTED_FC;
    }

    /* Function-code-specific validations (L2: protocol semantics) */
    switch (req->function_code) {
    case MB_FC_READ_COILS:
    case MB_FC_READ_DISCRETE_INPUTS:
        /* Quantity: 1-2000 */
        if (req->quantity < 1 || req->quantity > 2000) {
            return FBG_ERR_CHECK_FAILED;
        }
        /* Start address + quantity must not overflow 65536 */
        if ((uint32_t)req->start_address + req->quantity > 65536) {
            return FBG_ERR_ADDR_OUT_OF_RANGE;
        }
        break;

    case MB_FC_READ_HOLDING_REGISTERS:
    case MB_FC_READ_INPUT_REGISTERS:
        /* Quantity: 1-125 registers */
        if (req->quantity < 1 || req->quantity > 125) {
            return FBG_ERR_CHECK_FAILED;
        }
        if ((uint32_t)req->start_address + req->quantity > 65536) {
            return FBG_ERR_ADDR_OUT_OF_RANGE;
        }
        break;

    case MB_FC_WRITE_SINGLE_COIL:
        /* Value must be 0x0000 or 0xFF00 */
        if (req->data_len >= 2) {
            uint16_t val = ((uint16_t)req->data[0] << 8) | req->data[1];
            if (val != 0x0000 && val != 0xFF00) {
                return FBG_ERR_CHECK_FAILED;
            }
        }
        break;

    case MB_FC_WRITE_SINGLE_REGISTER:
        /* Register address always valid for uint16_t (range 0-65535) */
        break;

    case MB_FC_WRITE_MULTIPLE_COILS:
        /* Quantity: 1-1968, byte count must match */
        if (req->quantity < 1 || req->quantity > 1968) {
            return FBG_ERR_CHECK_FAILED;
        }
        {
            uint8_t expected_byte_count = (uint8_t)((req->quantity + 7) / 8);
            if (req->data_len < 1 || req->data[0] != expected_byte_count) {
                return FBG_ERR_CHECK_FAILED;
            }
        }
        break;

    case MB_FC_WRITE_MULTIPLE_REGISTERS:
        /* Quantity: 1-123, byte count = quantity * 2 */
        if (req->quantity < 1 || req->quantity > 123) {
            return FBG_ERR_CHECK_FAILED;
        }
        {
            uint8_t expected_byte_count = (uint8_t)(req->quantity * 2);
            if (req->data_len < 1 || req->data[0] != expected_byte_count) {
                return FBG_ERR_CHECK_FAILED;
            }
        }
        /* Start address + quantity overflow check */
        if ((uint32_t)req->start_address + req->quantity > 65536) {
            return FBG_ERR_ADDR_OUT_OF_RANGE;
        }
        break;

    default:
        /* Other function codes: accept without strict validation */
        break;
    }

    return FBG_OK;
}

/*===========================================================================
 * L2: Modbus Response Building
 *===========================================================================*/

uint16_t fbg_modbus_build_response(const modbus_request_t *req,
                                    const uint8_t *data, uint16_t data_len,
                                    uint8_t *buffer, uint16_t buf_len)
{
    if (!req || !buffer) return 0;

    /* Minimal response: slave_addr + function_code = 2 bytes */
    if (buf_len < 2) return 0;

    buffer[0] = req->slave_addr;
    buffer[1] = req->function_code;
    uint16_t offset = 2;

    switch (req->function_code) {
    case MB_FC_READ_COILS:
    case MB_FC_READ_DISCRETE_INPUTS:
        /* Response: [Addr] [FC] [ByteCount] [CoilStatus...] */
        if (buf_len < offset + 1 + data_len) return 0;
        buffer[offset] = (uint8_t)data_len;
        offset++;
        if (data_len > 0 && data) {
            memcpy(buffer + offset, data, data_len);
            offset += data_len;
        }
        break;

    case MB_FC_READ_HOLDING_REGISTERS:
    case MB_FC_READ_INPUT_REGISTERS:
        /* Response: [Addr] [FC] [ByteCount] [RegisterValues...] */
        if (buf_len < offset + 1 + data_len) return 0;
        buffer[offset] = (uint8_t)data_len;
        offset++;
        if (data_len > 0 && data) {
            memcpy(buffer + offset, data, data_len);
            offset += data_len;
        }
        break;

    case MB_FC_WRITE_SINGLE_COIL:
    case MB_FC_WRITE_SINGLE_REGISTER:
        /* Echo: [Addr] [FC] [Address_HI] [Address_LO] [Value_HI] [Value_LO] */
        if (buf_len < offset + 4) return 0;
        buffer[offset]     = (uint8_t)(req->start_address >> 8);
        buffer[offset + 1] = (uint8_t)(req->start_address & 0xFF);
        if (req->data_len >= 2) {
            buffer[offset + 2] = req->data[0];
            buffer[offset + 3] = req->data[1];
        }
        offset += 4;
        break;

    case MB_FC_WRITE_MULTIPLE_COILS:
    case MB_FC_WRITE_MULTIPLE_REGISTERS:
        /* Echo: [Addr] [FC] [Address_HI] [Address_LO] [Quantity_HI] [Quantity_LO] */
        if (buf_len < offset + 4) return 0;
        buffer[offset]     = (uint8_t)(req->start_address >> 8);
        buffer[offset + 1] = (uint8_t)(req->start_address & 0xFF);
        buffer[offset + 2] = (uint8_t)(req->quantity >> 8);
        buffer[offset + 3] = (uint8_t)(req->quantity & 0xFF);
        offset += 4;
        break;

    default:
        break;
    }

    return offset;
}

uint16_t fbg_modbus_build_exception(const modbus_request_t *req,
                                     modbus_exception_t ex,
                                     uint8_t *buffer, uint16_t buf_len)
{
    if (!req || !buffer || buf_len < 3) return 0;

    buffer[0] = req->slave_addr;
    buffer[1] = req->function_code | MB_FC_ERROR_MASK;
    buffer[2] = (uint8_t)ex;

    return 3;
}

/*===========================================================================
 * L3: PROFIBUS DP Service Access Point Validation
 *===========================================================================*/

bool fbg_profibus_sap_valid(profibus_sap_t sap, profibus_mst_state_t state)
{
    /* SAP availability depends on master state (L3: FSM constraints) */
    switch (state) {
    case PROFIBUS_MST_OFFLINE:
        return false;  /* No services available offline */

    case PROFIBUS_MST_STOP:
        /* In STOP, only Set_Slave_Add and Get_Cfg are available */
        return (sap == PROFIBUS_SAP_SET_SLAVE_ADD ||
                sap == PROFIBUS_SAP_GET_CFG);

    case PROFIBUS_MST_CLEAR:
        /* In CLEAR, only diagnosis and parameterization allowed */
        return (sap == PROFIBUS_SAP_DIAGNOSIS ||
                sap == PROFIBUS_SAP_SET_PRM ||
                sap == PROFIBUS_SAP_CHK_CFG ||
                sap == PROFIBUS_SAP_GET_CFG ||
                sap == PROFIBUS_SAP_GLOBAL_CTRL);

    case PROFIBUS_MST_OPERATE:
        /* In OPERATE, all SAPs are available */
        return true;

    default:
        return false;
    }
}

/*===========================================================================
 * L3: CANopen NMT Finite State Machine
 *
 * NMT State Machine (CiA 301 §7.3.2):
 *   Power-on / HW reset → Initialisation
 *   Initialisation done  → Pre-Operational
 *   NMT Start Remote     → Operational
 *   NMT Stop Remote      → Stopped
 *   NMT Enter Pre-Op     → Pre-Operational
 *   NMT Reset Node       → Initialisation
 *   NMT Reset Comm       → Initialisation
 *
 * Allowed state transitions:
 *   (1) Initialising  → Pre-Operational  [automatic after init complete]
 *   (2) Pre-Op        → Operational       [Start Remote Node]
 *   (3) Operational   → Pre-Op            [Enter Pre-Operational]
 *   (4) Operational   → Stopped           [Stop Remote Node]
 *   (5) Stopped       → Pre-Op            [Enter Pre-Operational]
 *   (6) Stopped       → Operational       [Start Remote Node]
 *   (7) Pre-Op        → Stopped           [Stop Remote Node]
 *   (any)             → Initialising      [Reset Node / Reset Communication]
 *===========================================================================*/

canopen_nmt_state_t fbg_canopen_nmt_next(canopen_nmt_state_t current,
                                          canopen_nmt_cmd_t command)
{
    switch (command) {
    case CO_NMT_CMD_START_REMOTE:
        if (current == CO_NMT_PRE_OPERATIONAL || current == CO_NMT_STOPPED) {
            return CO_NMT_OPERATIONAL;
        }
        break;

    case CO_NMT_CMD_STOP_REMOTE:
        if (current == CO_NMT_OPERATIONAL || current == CO_NMT_PRE_OPERATIONAL) {
            return CO_NMT_STOPPED;
        }
        break;

    case CO_NMT_CMD_ENTER_PRE_OP:
        if (current == CO_NMT_OPERATIONAL || current == CO_NMT_STOPPED) {
            return CO_NMT_PRE_OPERATIONAL;
        }
        break;

    case CO_NMT_CMD_RESET_NODE:
    case CO_NMT_CMD_RESET_COMM:
        return CO_NMT_INITIALISING;

    default:
        break;
    }

    return current;  /* Invalid transition → stay in current state */
}

bool fbg_canopen_nmt_valid(canopen_nmt_state_t from, canopen_nmt_state_t to)
{
    /* Valid transitions per CiA 301 Table 37 */
    switch (from) {
    case CO_NMT_INITIALISING:
        return (to == CO_NMT_PRE_OPERATIONAL ||
                to == CO_NMT_INITIALISING);  /* Self-loop during init */

    case CO_NMT_PRE_OPERATIONAL:
        return (to == CO_NMT_OPERATIONAL ||
                to == CO_NMT_STOPPED ||
                to == CO_NMT_INITIALISING);

    case CO_NMT_OPERATIONAL:
        return (to == CO_NMT_PRE_OPERATIONAL ||
                to == CO_NMT_STOPPED ||
                to == CO_NMT_INITIALISING);

    case CO_NMT_STOPPED:
        return (to == CO_NMT_PRE_OPERATIONAL ||
                to == CO_NMT_OPERATIONAL ||
                to == CO_NMT_INITIALISING);

    default:
        return false;
    }
}

/*===========================================================================
 * L2: Protocol Mapping Defaults
 *===========================================================================*/

fbg_error_t fbg_proto_mapping_default(fbg_bus_type_t src, fbg_bus_type_t dst,
                                       fbg_proto_mapping_t *mapping)
{
    if (!mapping) return FBG_ERR_PARAM_INVALID;

    memset(mapping, 0, sizeof(*mapping));
    mapping->src_bus = src;
    mapping->dst_bus = dst;
    mapping->enabled = true;

    /* Determine byte order for conversion */
    if (src == FBG_BUS_MODBUS_RTU || src == FBG_BUS_MODBUS_TCP) {
        mapping->byte_order = FBG_ENDIAN_BIG;
    } else if (src == FBG_BUS_CANOPEN || src == FBG_BUS_CAN_20A) {
        mapping->byte_order = FBG_ENDIAN_LITTLE;
    } else {
        mapping->byte_order = FBG_ENDIAN_BIG;
    }

    mapping->scale_factor = 1.0;
    mapping->offset       = 0.0;

    return FBG_OK;
}

/*===========================================================================
 * L2: Data Scaling and Endianness Conversion
 *===========================================================================*/

uint32_t fbg_apply_scaling(uint32_t raw_val, double scale, double offset)
{
    /* Linear scaling: y = m * x + b
     * Applied to industrial data: e.g., 0-65535 raw → 0.0-100.0% scaled */
    double scaled = (double)raw_val * scale + offset;

    /* Clamp to uint32_t range */
    if (scaled < 0.0) return 0;
    if (scaled > 4294967295.0) return 0xFFFFFFFF;

    return (uint32_t)scaled;
}

uint16_t fbg_swap16(uint16_t val)
{
    return (uint16_t)((val >> 8) | (val << 8));
}

uint32_t fbg_swap32(uint32_t val)
{
    return ((val & 0x000000FF) << 24) |
           ((val & 0x0000FF00) << 8)  |
           ((val & 0x00FF0000) >> 8)  |
           ((val & 0xFF000000) >> 24);
}

uint16_t fbg_read_be16(const uint8_t *buf)
{
    if (!buf) return 0;
    return ((uint16_t)buf[0] << 8) | buf[1];
}

void fbg_write_be16(uint8_t *buf, uint16_t val)
{
    if (!buf) return;
    buf[0] = (uint8_t)(val >> 8);
    buf[1] = (uint8_t)(val & 0xFF);
}

uint16_t fbg_read_le16(const uint8_t *buf)
{
    if (!buf) return 0;
    return (uint16_t)buf[0] | ((uint16_t)buf[1] << 8);
}

void fbg_write_le16(uint8_t *buf, uint16_t val)
{
    if (!buf) return;
    buf[0] = (uint8_t)(val & 0xFF);
    buf[1] = (uint8_t)(val >> 8);
}
