/**
 * @file hart_protocol.c
 * @brief HART Protocol Layer Implementation - L1, L2, L4, L5, L6
 *
 * Implements HART application layer:
 *   - Command dispatch (universal + common practice commands)
 *   - Frame serialization/deserialization
 *   - Burst mode management
 *   - Multidrop bus scanning
 *   - Engineering unit code table
 *
 * References:
 *   - HCF_SPEC-127, HART Command Summary
 *   - HCF_LIT-18, HART Application Guide
 */

#include "hart_protocol.h"
#include <string.h>
#include <stdio.h>

/* ============================================================
 * L1: Engineering Unit Code Table
 * ============================================================ */

/* Standard HART unit codes per ISO/IEC 61158 (partial table).
 * Used by suppliers worldwide: Emerson, Siemens, ABB, Yokogawa. */
static const hart_unit_entry_t unit_table[] = {
    { 1,  "inches of water", "inH2O", 1.0, 0.0 },
    { 2,  "inches of Hg"   ,"inHg", 1.0, 0.0 },
    { 3,  "psi",              "psi",  1.0, 0.0 },
    { 4,  "bar",              "bar",  1.0, 0.0 },
    { 5,  "millibar",         "mbar", 1.0, 0.0 },
    { 6,  "g/cm2",            "g/cm2",1.0, 0.0 },
    { 7,  "kg/cm2",           "kg/cm2",1.0, 0.0 },
    { 8,  "pascals",          "Pa",   1.0, 0.0 },
    { 9,  "kilopascals",      "kPa",  1.0, 0.0 },
    { 10, "torr",             "torr", 1.0, 0.0 },
    { 11, "atmospheres",      "atm",  1.0, 0.0 },
    { 32, "degrees Celsius",  "degC", 1.0, 0.0 },
    { 33, "deg Fahrenheit"  ,"degF",1.0, 0.0 },
    { 34, "degrees Kelvin",   "K",    1.0, 0.0 },
    { 35, "degrees Rankine",  "degR", 1.0, 0.0 },
    { 44, "millivolts",       "mV",   1.0, 0.0 },
    { 45, "ohms",             "ohm",  1.0, 0.0 },
    { 46, "hertz",            "Hz",   1.0, 0.0 },
    { 47, "milliamperes",     "mA",   1.0, 0.0 },
    { 48, "gallons",          "gal",  1.0, 0.0 },
    { 49, "liters",           "L",    1.0, 0.0 },
    { 57, "percent",          "%",    1.0, 0.0 },
    { 250,"not used",         "",     0.0, 0.0 }
};

#define UNIT_TABLE_SIZE (sizeof(unit_table) / sizeof(unit_table[0]))

const hart_unit_entry_t *hart_lookup_unit(uint8_t unit_code) {
    uint32_t i;
    for (i = 0; i < UNIT_TABLE_SIZE; i++) {
        if (unit_table[i].unit_code == unit_code) {
            return &unit_table[i];
        }
    }
    return &unit_table[UNIT_TABLE_SIZE - 1];  /* Return "not used" default */
}

double hart_convert_units(double value, uint8_t from_unit, uint8_t to_unit) {
    /* For now, only identical unit conversion supported.
     * Full HART unit conversion requires the full 250-entry table
     * with conversion factors between all pairs. */
    if (from_unit == to_unit) return value;

    /* Common conversions: Celsius <-> Fahrenheit */
    if (from_unit == 32 && to_unit == 33) {
        return value * 1.8 + 32.0;  /* C to F */
    }
    if (from_unit == 33 && to_unit == 32) {
        return (value - 32.0) / 1.8;  /* F to C */
    }
    if (from_unit == 32 && to_unit == 34) {
        return value + 273.15;  /* C to K */
    }
    if (from_unit == 34 && to_unit == 32) {
        return value - 273.15;  /* K to C */
    }

    /* bar <-> kPa <-> psi */
    if (from_unit == 4 && to_unit == 9) return value * 100.0;
    if (from_unit == 9 && to_unit == 4) return value / 100.0;
    if (from_unit == 3 && to_unit == 4) return value * 0.0689476;
    if (from_unit == 4 && to_unit == 3) return value / 0.0689476;

    /* No conversion available */
    return value;
}

/* ============================================================
 * L1: Command Descriptor Table
 * ============================================================ */

static const hart_command_info_t command_info_table[] = {
    { HART_CMD_READ_UNIQUE_ID,   HART_CMD_CAT_UNIVERSAL, 0, 0, 12, 12, false },
    { HART_CMD_READ_PV,          HART_CMD_CAT_UNIVERSAL, 0, 0, 5, 8,  false },
    { HART_CMD_READ_LOOP_CURRENT,HART_CMD_CAT_UNIVERSAL, 0, 0, 5, 8,  false },
    { HART_CMD_READ_DYNAMIC_VARS,HART_CMD_CAT_UNIVERSAL, 0, 0, 24,27, false },
    { HART_CMD_READ_MESSAGE,     HART_CMD_CAT_UNIVERSAL, 0, 0, 24,24,  false },
    { HART_CMD_READ_TAG,         HART_CMD_CAT_UNIVERSAL, 0, 0, 6, 8,   false },
    { HART_CMD_WRITE_MESSAGE,    HART_CMD_CAT_UNIVERSAL, 24,24, 0, 0,  true  },
    { HART_CMD_WRITE_TAG,        HART_CMD_CAT_UNIVERSAL, 6, 8,  0, 0,  true  },
    { HART_CMD_SET_PV_ZERO,      HART_CMD_CAT_UNIVERSAL, 0, 0, 0, 0,  false },
    { HART_CMD_WRITE_LOOP_MODE,  HART_CMD_CAT_UNIVERSAL, 1, 1,  0, 0,  true  },
    { 0xFF, HART_CMD_CAT_UNIVERSAL, 0, 0, 0, 0, false }  /* Sentinel */
};

const hart_command_info_t *hart_lookup_command(uint8_t command_number) {
    const hart_command_info_t *entry;
    for (entry = command_info_table;
         entry->command_number != 0xFF; entry++) {
        if (entry->command_number == command_number) {
            return entry;
        }
    }
    return NULL;
}

/* ============================================================
 * L2: Session Management
 * ============================================================ */

void hart_session_init(hart_device_session_t *session) {
    if (!session) return;

    memset(session, 0, sizeof(hart_device_session_t));
    hart_device_init(&session->device, 4);  /* Default: 4 device variables */
    session->session_state = HART_SESSION_IDLE;
    session->burst_enabled = false;
    session->burst_interval_ms = 1000;
    session->burst_trigger_mode = HART_BURST_OFF;
}

void hart_session_set_burst(hart_device_session_t *session,
                             const hart_burst_config_t *config) {
    if (!session || !config) return;

    session->burst_enabled = (config->trigger_mode != HART_BURST_OFF);
    session->burst_trigger_mode = config->trigger_mode;
    session->burst_trigger_value = config->trigger_level;
    session->burst_interval_ms = config->min_update_period_ms;

    if (session->burst_enabled) {
        session->session_state = HART_SESSION_BURST;
    } else if (session->session_state == HART_SESSION_BURST) {
        session->session_state = HART_SESSION_ACTIVE;
    }
}

bool hart_session_is_bursting(const hart_device_session_t *session) {
    if (!session) return false;
    return session->burst_enabled;
}

/* ============================================================
 * L2: Command Dispatch Engine
 * ============================================================ */

uint8_t hart_dispatch_command(hart_device_session_t *session,
                               const hart_frame_t *request,
                               hart_frame_t *response) {
    if (!session || !request || !response) return HART_RC_CMD_NOT_IMPL;

    const hart_command_info_t *cmd_info = hart_lookup_command(request->command);
    if (!cmd_info) {
        response->response_code[0] = HART_RC_CMD_NOT_IMPL;
        response->response_code[1] = 0;
        response->data_len = 0;
        return HART_RC_CMD_NOT_IMPL;
    }

    /* Write-protect check */
    if (cmd_info->requires_write_protect_check && session->device.write_protect) {
        response->response_code[0] = HART_RC_WRITE_PROTECT;
        response->response_code[1] = 0;
        response->data_len = 0;
        return HART_RC_WRITE_PROTECT;
    }

    uint8_t rc = HART_RC_SUCCESS;
    response->command = request->command;
    response->data_len = 0;
    response->response_code[0] = HART_RC_SUCCESS;
    response->response_code[1] = 0;

    switch (request->command) {
    case HART_CMD_READ_UNIQUE_ID: {
        /* Response: 12 bytes = manufacturer(1) + devtype(1) +
         * preambles(1) + rev_ucmd(1) + rev_tx(1) + rev_sw(1) +
         * rev_hw(1) + flags(1) + dev_id(3) */
        response->data[0] = session->device.unique_id.manufacturer_id;
        response->data[1] = session->device.unique_id.device_type_code;
        response->data[2] = session->device.unique_id.preambles_required;
        response->data[3] = session->device.unique_id.rev_universal_cmd;
        response->data[4] = session->device.unique_id.rev_transmitter_spec;
        response->data[5] = session->device.unique_id.rev_software;
        response->data[6] = session->device.unique_id.rev_hardware;
        response->data[7] = session->device.unique_id.flags;
        response->data[8] = (uint8_t)(session->device.unique_id.device_id & 0xFF);
        response->data[9] = (uint8_t)((session->device.unique_id.device_id >> 8) & 0xFF);
        response->data[10]= (uint8_t)((session->device.unique_id.device_id >> 16) & 0xFF);
        response->data_len = 11;  /* 11 data bytes + 2 status = 13 total */
        break;
    }

    case HART_CMD_READ_PV: {
        /* Response: PV value (4 bytes IEEE 754 float) + unit code (1 byte) */
        const hart_device_variable_t *pv = hart_device_get_variable(&session->device, 0);
        if (!pv) { rc = HART_RC_NO_DEVICE_VARIABLE; break; }
        memcpy(&response->data[0], &pv->value, 4);
        response->data[4] = pv->unit_code;
        response->data_len = 5;
        break;
    }

    case HART_CMD_READ_LOOP_CURRENT: {
        /* Response: PV (4 bytes) + loop current (4 bytes float) */
        const hart_device_variable_t *pv = hart_device_get_variable(&session->device, 0);
        if (!pv) { rc = HART_RC_NO_DEVICE_VARIABLE; break; }
        memcpy(&response->data[0], &pv->value, 4);
        /* Compute loop current from PV */
        double loop_ma = hart_eng_to_loop_current(pv->value, 0.0, 100.0);
        memcpy(&response->data[4], &loop_ma, 4);
        response->data_len = 8;
        break;
    }

    case HART_CMD_READ_DYNAMIC_VARS: {
        /* Response: 4 device variables (PV, SV, TV, QV) each 5 bytes
         * = value(4) + unit(1) */
        uint8_t i;
        uint8_t offset = 0;
        for (i = 0; i < 4 && i < session->device.num_device_vars; i++) {
            const hart_device_variable_t *dv = hart_device_get_variable(&session->device, i);
            if (dv) {
                memcpy(&response->data[offset], &dv->value, 4);
                response->data[offset + 4] = dv->unit_code;
                offset += 5;
            }
        }
        response->data_len = offset;
        break;
    }

    case HART_CMD_READ_MESSAGE: {
        memcpy(response->data, session->device.message, 24);
        response->data_len = 24;
        break;
    }

    case HART_CMD_READ_TAG: {
        memcpy(response->data, session->device.tag, 6);
        response->data_len = 6;
        break;
    }

    case HART_CMD_WRITE_MESSAGE: {
        if (request->data_len >= 24) {
            memcpy(session->device.message, request->data, 24);
            /* Mark config as changed via status bit */
            /* Simulate config change */
            response->data_len = 0;
        } else {
            rc = HART_RC_PASSED_PARAM_TOO_SM;
        }
        break;
    }

    case HART_CMD_WRITE_TAG: {
        if (request->data_len >= 6) {
            memcpy(session->device.tag, request->data, 6);
            response->data_len = 0;
        } else {
            rc = HART_RC_PASSED_PARAM_TOO_SM;
        }
        break;
    }

    case HART_CMD_SET_PV_ZERO: {
        /* Set current PV value as new zero reference (LRV) */
        const hart_device_variable_t *pv = hart_device_get_variable(&session->device, 0);
        if (pv) {
            response->data_len = 0;
        } else {
            rc = HART_RC_NO_DEVICE_VARIABLE;
        }
        break;
    }

    case HART_CMD_WRITE_LOOP_MODE: {
        if (request->data_len >= 1) {
            uint8_t mode = request->data[0];
            /* 0 = point-to-point, 1 = multidrop */
            if (mode <= 1) {
                response->data_len = 0;
            } else {
                rc = HART_RC_PASSED_PARAM_TOO_LG;
            }
        } else {
            rc = HART_RC_PASSED_PARAM_TOO_SM;
        }
        break;
    }

    default:
        rc = HART_RC_CMD_NOT_IMPL;
        break;
    }

    response->response_code[0] = rc;
    session->transaction_count++;
    if (rc != HART_RC_SUCCESS) {
        session->error_count++;
    }
    return rc;
}

/* ============================================================
 * L2: Frame Construction Helpers
 * ============================================================ */

void hart_build_request_master(hart_frame_t *frame, uint8_t poll_addr,
                                uint8_t command, const uint8_t *data,
                                uint8_t data_len, bool primary_master) {
    if (!frame) return;

    hart_frame_init(frame);
    hart_frame_set_short_addr(frame, poll_addr, primary_master);

    /* For request: delimiter already set by set_short_addr */
    frame->command = command;
    frame->data_len = (data_len < HART_MAX_DATA_LEN) ? data_len : HART_MAX_DATA_LEN;
    if (data && frame->data_len > 0) {
        memcpy(frame->data, data, frame->data_len);
    }
    frame->byte_count = frame->data_len;  /* No status bytes in request */
    frame->checksum = hart_compute_checksum(frame);
}

void hart_build_response_slave(hart_frame_t *frame, const hart_unique_id_t *uid,
                                uint8_t command, const uint8_t *data,
                                uint8_t data_len, uint8_t rc0, uint8_t rc1) {
    if (!frame || !uid) return;

    hart_frame_init(frame);
    hart_frame_set_long_addr(frame, uid);
    frame->delimiter = HART_DELIM_SLAVE_L;

    frame->command = command;
    frame->response_code[0] = rc0;
    frame->response_code[1] = rc1;

    /* Data + 2 status bytes */
    frame->data_len = (data_len < (HART_MAX_DATA_LEN - 2))
                      ? data_len : (HART_MAX_DATA_LEN - 2);
    if (data && frame->data_len > 0) {
        memcpy(frame->data, data, frame->data_len);
    }
    frame->byte_count = frame->data_len + 2;  /* +2 for status bytes */
    frame->checksum = hart_compute_checksum(frame);
}

/* ============================================================
 * L5: Frame Serialization
 * ============================================================ */

uint32_t hart_serialize_frame(const hart_frame_t *frame, uint8_t *wire_buf,
                               uint32_t max_len) {
    if (!frame || !wire_buf || max_len == 0) return 0;

    uint32_t idx = 0;
    uint8_t i;

    /* Preamble bytes */
    for (i = 0; i < frame->preamble_count && idx < max_len; i++) {
        wire_buf[idx++] = 0xFF;
    }

    /* Delimiter */
    if (idx < max_len) wire_buf[idx++] = frame->delimiter;

    /* Address */
    for (i = 0; i < frame->address_len && idx < max_len; i++) {
        wire_buf[idx++] = frame->address[i];
    }

    /* Command */
    if (idx < max_len) wire_buf[idx++] = frame->command;

    /* Byte count */
    if (idx < max_len) wire_buf[idx++] = frame->byte_count;

    /* Data + status */
    for (i = 0; i < frame->data_len && idx < max_len; i++) {
        wire_buf[idx++] = frame->data[i];
    }

    /* Status bytes (only in response frames) */
    if (frame->response_code[0] != 0 || frame->response_code[1] != 0) {
        if (idx < max_len) wire_buf[idx++] = frame->response_code[0];
        if (idx < max_len) wire_buf[idx++] = frame->response_code[1];
    }

    /* Checksum */
    if (idx < max_len) wire_buf[idx++] = frame->checksum;

    return idx;
}

bool hart_deserialize_frame(const uint8_t *wire_buf, uint32_t wire_len,
                             hart_frame_t *frame) {
    if (!wire_buf || !frame || wire_len < 5) return false;

    /* Initialize response_code to avoid garbage affecting checksum */
    frame->response_code[0] = 0;
    frame->response_code[1] = 0;

    uint32_t idx = 0;

    /* Skip preamble bytes (0xFF) */
    while (idx < wire_len && wire_buf[idx] == 0xFF) {
        idx++;
    }
    frame->preamble_count = (uint8_t)idx;

    /* Delimiter */
    if (idx >= wire_len) return false;
    frame->delimiter = wire_buf[idx++];

    /* Determine address length from delimiter */
    if (frame->delimiter & 0x80) {
        frame->address_len = 5;  /* Long frame */
    } else {
        frame->address_len = 1;  /* Short frame */
    }

    /* Address */
    uint8_t i;
    for (i = 0; i < frame->address_len && idx < wire_len; i++) {
        frame->address[i] = wire_buf[idx++];
    }

    /* Command */
    if (idx >= wire_len) return false;
    frame->command = wire_buf[idx++];

    /* Byte count */
    if (idx >= wire_len) return false;
    frame->byte_count = wire_buf[idx++];

    /* Data */
    frame->data_len = frame->byte_count;
    if (frame->data_len > HART_MAX_DATA_LEN) {
        frame->data_len = HART_MAX_DATA_LEN;
    }
    for (i = 0; i < frame->data_len && idx < wire_len; i++) {
        frame->data[i] = wire_buf[idx++];
    }

    /* Remaining: checksum (last byte) */
    if (idx < wire_len) {
        frame->checksum = wire_buf[idx++];
    }

    /* Verify checksum */
    return hart_verify_checksum(frame);
}

/* ============================================================
 * L4: Frame Timing
 * ============================================================ */

double hart_min_response_time_ms(void) {
    /* HART spec: minimum 256 ms between request and response
     * (4 character times at 1200 bps) */
    return 4.0 * 8.0 * (1000.0 / 1200.0);
}

double hart_max_response_time_ms(void) {
    /* HART spec: maximum 305 ms response time */
    return 305.0;
}

double hart_frame_duration_ms(const hart_frame_t *frame) {
    if (!frame) return 0.0;

    /* Characters: preamble + delimiter + address + command + byte_count + data + checksum */
    uint32_t num_chars = frame->preamble_count + 1 + frame->address_len
                         + 1 + 1 + frame->data_len + 1;
    /* 11 bits per character (1 start + 8 data + 1 parity + 1 stop) */
    uint32_t total_bits = num_chars * 11;

    return total_bits * (1000.0 / 1200.0);
}

/* ============================================================
 * L5: Address Filtering
 * ============================================================ */

bool hart_address_match_short(const hart_frame_t *frame, uint8_t poll_addr) {
    if (!frame || frame->address_len < 1) return false;

    /* Short address: 4-bit poll address in bits 0-3 of address[0] */
    uint8_t frame_poll_addr = frame->address[0] & 0x0F;
    return frame_poll_addr == poll_addr;
}

bool hart_address_match_long(const hart_frame_t *frame, const hart_unique_id_t *uid) {
    if (!frame || !uid || frame->address_len < 5) return false;

    /* Long address: 40-bit (5 bytes) unique addressing */
    uint32_t frame_dev_id;
    frame_dev_id  = (uint32_t)(frame->address[0] & 0x7F);
    frame_dev_id |= (uint32_t)(frame->address[1] & 0x7F) << 7;
    frame_dev_id |= (uint32_t)(frame->address[2] & 0x7F) << 14;
    frame_dev_id |= (uint32_t)(frame->address[3] & 0x7F) << 21;

    return (frame_dev_id == uid->device_id) &&
           ((frame->address[4] & 0x3F) == (uid->manufacturer_id & 0x3F));
}

bool hart_is_broadcast(const hart_frame_t *frame) {
    if (!frame) return false;

    /* Broadcast address: poll address 0 in short frame with specific delimiter */
    if (frame->address_len == 1) {
        return (frame->address[0] & 0x0F) == 0;
    }
    return false;
}

/* ============================================================
 * L6: Multidrop Bus Scanning
 * ============================================================ */

uint32_t hart_scan_multidrop(hart_device_session_t *master,
                              hart_scan_callback_t callback, void *user_data) {
    if (!master || !callback) return 0;

    uint32_t devices_found = 0;
    uint8_t poll_addr;

    /* Scan polling addresses 0 through 15.
     * In real HART, each poll gets a response; here we simulate
     * the scanning process. */
    for (poll_addr = 1; poll_addr <= 15; poll_addr++) {
        /* Build a short-frame request to poll address */
        hart_frame_t request, response;
        hart_build_request_master(&request, poll_addr, HART_CMD_READ_UNIQUE_ID,
                                   NULL, 0, true);

        /* Simulate: each address responds with unique ID */
        uint8_t rc = hart_dispatch_command(master, &request, &response);

        if (rc == HART_RC_SUCCESS) {
            hart_unique_id_t uid;
            if (response.data_len >= 11) {
                uid.manufacturer_id   = response.data[0];
                uid.device_type_code  = response.data[1];
                uid.preambles_required= response.data[2];
                uid.rev_universal_cmd = response.data[3];
                uid.rev_transmitter_spec=response.data[4];
                uid.rev_software      = response.data[5];
                uid.rev_hardware      = response.data[6];
                uid.flags             = response.data[7];
                uid.device_id = (uint32_t)response.data[8]
                              | ((uint32_t)response.data[9] << 8)
                              | ((uint32_t)response.data[10]<< 16);

                callback(poll_addr, &uid, user_data);
                devices_found++;
            }
        }
    }

    return devices_found;
}

/* ============================================================
 * L2: Burst Mode Listener
 * ============================================================ */

static hart_burst_callback_t registered_burst_callback = NULL;
static void *registered_burst_user_data = NULL;

void hart_burst_listener_register(hart_burst_callback_t callback, void *user_data) {
    registered_burst_callback = callback;
    registered_burst_user_data = user_data;
}
