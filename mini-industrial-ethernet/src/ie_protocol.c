/**
 * ie_protocol.c -- Industrial Ethernet Protocol Implementation
 * Implements CIP (EtherNet/IP), Modbus TCP, and PROFINET IO messaging.
 * L1: CIP object model, Modbus data model, PROFINET device states
 * L2: Implicit vs explicit messaging, connection lifecycle
 * L5: CIP Forward Open, Modbus framing, EPATH encoding
 */
#include "ie_protocol.h"
#include <string.h>
#include <stdio.h>

/* ---- CIP EPATH Encoding ---- */
int cip_encode_epath(const cip_epath_t *path, uint8_t *buf, size_t buf_size) {
    /* Encode CIP electronic path. Format: [seg_type|seg_data...]
     * Class segment: 0x20 | (class_id & 0xF), then remaining class bytes
     * Instance segment: 0x24 | (instance_id & 0xF), then remaining inst bytes
     * Attribute segment: 0x30 | (attr_id & 0xF), then remaining attr bytes
     * Complexity: O(1). Returns bytes written or -1. */
    if (!path || !buf || buf_size < 10) return -1;
    int pos = 0;
    uint8_t cls_lo = path->class_id & 0xF;
    uint8_t cls_hi = (path->class_id >> 4) & 0xFF;
    if (cls_hi) { buf[pos++] = 0x20 | cls_lo; buf[pos++] = cls_hi; }
    else { buf[pos++] = 0x20 | cls_lo; }
    uint8_t inst_lo = path->instance_id & 0xF;
    uint8_t inst_hi = (path->instance_id >> 4) & 0xFF;
    if (inst_hi) { buf[pos++] = 0x24 | inst_lo; buf[pos++] = inst_hi; }
    else { buf[pos++] = 0x24 | inst_lo; }
    if (path->has_attribute) {
        uint8_t attr_lo = path->attribute_id & 0xF;
        uint8_t attr_hi = (path->attribute_id >> 4) & 0xFF;
        if (attr_hi) { buf[pos++] = 0x30 | attr_lo; buf[pos++] = attr_hi; }
        else { buf[pos++] = 0x30 | attr_lo; }
    }
    return pos;
}

/* ---- CIP Forward Open (Connection Establishment) ---- */
int cip_build_forward_open(const cip_conn_params_t *params, cip_request_t *req) {
    /* Build CIP Forward Open request for Class 1 I/O connection.
     * Forward Open is defined in CIP Vol 1, Chapter 3-6.
     * Checks: valid RPI (non-zero), valid connection sizes (non-zero).
     * Returns 0 on success, -1 on invalid parameters. */
    if (!params || !req) return -1;
    if (params->o_to_t_rpi_us == 0 || params->t_to_o_rpi_us == 0) return -1;
    if (params->o_to_t_size == 0 || params->t_to_o_size == 0) return -1;
    req->service = CIP_GET_ATTRIBUTE_SINGLE; /* Forward Open uses this service code with specific path */
    req->path.class_id = CIP_CLASS_CONNECTION;
    req->path.instance_id = 1;
    req->path.has_attribute = 0;
    /* Build Forward Open service data: priority+timer, O->T conn ID, T->O conn ID,
     * connection serial number, vendor ID, serial number, timeout multiplier,
     * O->T RPI, O->T params, T->O RPI, T->O params, transport trigger */
    int pos = 0;
    req->request_data[pos++] = 0x01; /* Priority */
    req->request_data[pos++] = 0x00; /* Timer class 0 */
    req->request_data[pos++] = params->connection_id[0];
    req->request_data[pos++] = params->connection_id[1];
    req->request_data[pos++] = params->connection_id[2];
    req->request_data[pos++] = params->connection_id[3];
    req->request_data[pos++] = params->connection_id[0]; /* T->O same ID */
    req->request_data[pos++] = params->connection_id[1];
    req->request_data[pos++] = params->connection_id[2];
    req->request_data[pos++] = params->connection_id[3];
    req->request_data[pos++] = 0x00; req->request_data[pos++] = 0x00; /* conn serial */
    req->request_data[pos++] = 0x00; req->request_data[pos++] = 0x01; /* vendor */
    req->request_data[pos++] = 0x00; req->request_data[pos++] = 0x00; /* serial */
    req->request_data[pos++] = 0x00; req->request_data[pos++] = 0x00;
    req->request_data[pos++] = 0x00; req->request_data[pos++] = 0x04; /* timeout x4 */
    /* O->T RPI (4 bytes, little-endian microseconds) */
    req->request_data[pos++] = (uint8_t)(params->o_to_t_rpi_us & 0xFF);
    req->request_data[pos++] = (uint8_t)((params->o_to_t_rpi_us >> 8) & 0xFF);
    req->request_data[pos++] = (uint8_t)((params->o_to_t_rpi_us >> 16) & 0xFF);
    req->request_data[pos++] = (uint8_t)((params->o_to_t_rpi_us >> 24) & 0xFF);
    req->request_data[pos++] = 0x00; req->request_data[pos++] = 0x00; /* O->T params */
    /* T->O RPI (4 bytes) */
    req->request_data[pos++] = (uint8_t)(params->t_to_o_rpi_us & 0xFF);
    req->request_data[pos++] = (uint8_t)((params->t_to_o_rpi_us >> 8) & 0xFF);
    req->request_data[pos++] = (uint8_t)((params->t_to_o_rpi_us >> 16) & 0xFF);
    req->request_data[pos++] = (uint8_t)((params->t_to_o_rpi_us >> 24) & 0xFF);
    req->request_data[pos++] = 0x00; req->request_data[pos++] = 0x00; /* T->O params */
    req->request_data[pos++] = 0x03; /* Transport: Class 1, server transport */
    req->request_data[pos++] = (uint8_t)(params->o_to_t_size & 0xFF);
    req->request_data[pos++] = (uint8_t)((params->o_to_t_size >> 8) & 0xFF);
    req->request_data[pos++] = 0x01; /* Connection type: point-to-point */
    req->request_data[pos++] = 0x00; /* Priority, redundant owner */
    req->request_data[pos++] = (uint8_t)(params->o_to_t_inst & 0xFF);
    req->request_data[pos++] = (uint8_t)((params->o_to_t_inst >> 8) & 0xFF);
    req->request_data[pos++] = (uint8_t)(params->t_to_o_inst & 0xFF);
    req->request_data[pos++] = (uint8_t)((params->t_to_o_inst >> 8) & 0xFF);
    req->request_data_len = (uint16_t)pos;
    return 0;
}

int cip_parse_forward_open_resp(const cip_response_t *resp,
                                uint32_t *o_to_t_cid, uint32_t *t_to_o_cid) {
    /* Parse Forward Open response. Extracts O->T and T->O connection IDs.
     * Connection IDs are at offset 8 and 12 in the response data.
     * Returns 0 on success, -1 if rejected or invalid. */
    if (!resp || !o_to_t_cid || !t_to_o_cid) return -1;
    if (resp->status != CIP_STATUS_SUCCESS) return -1;
    if (resp->response_data_len < 16) return -1;
    *o_to_t_cid = (uint32_t)resp->response_data[8]
                | ((uint32_t)resp->response_data[9] << 8)
                | ((uint32_t)resp->response_data[10] << 16)
                | ((uint32_t)resp->response_data[11] << 24);
    *t_to_o_cid = (uint32_t)resp->response_data[12]
                | ((uint32_t)resp->response_data[13] << 8)
                | ((uint32_t)resp->response_data[14] << 16)
                | ((uint32_t)resp->response_data[15] << 24);
    return 0;
}

int cip_send_explicit_message(const ie_mac_addr_t *server_mac,
                              const cip_request_t *req, cip_response_t *resp) {
    /* Simulated CIP explicit message exchange.
     * In a real device, this would open a TCP connection to port 44818
     * (EtherNet/IP explicit messaging), send an encapsulation header
     * with the CIP request, and parse the response.
     * This simulation returns a success response for service codes we handle.
     * Returns 0 on success, -1 on error. */
    if (!server_mac || !req || !resp) return -1;
    memset(resp, 0, sizeof(cip_response_t));
    resp->status = CIP_STATUS_SUCCESS;
    /* Echo back request data as response for simple services */
    if (req->service == CIP_GET_ATTRIBUTE_SINGLE) {
        resp->response_data[0] = 0x01; /* Dummy identity data */
        resp->response_data[1] = 0x00;
        resp->response_data_len = 2;
    }
    return 0;
}

/* ---- Modbus TCP Framing ---- */
int modbus_build_read_holding_regs(modbus_adu_t *adu, uint16_t trans_id,
    uint8_t unit_id, uint16_t start_addr, uint16_t count) {
    /* Build Read Holding Registers request (FC 03).
     * PDU: [FC=03] [StartAddr(2)] [Count(2)] = 5 bytes.
     * MBAP length = 1 (unit_id) + 5 (PDU) = 6.
     * Validates: count in [1, 125] per Modbus spec. */
    if (!adu || count < 1 || count > 125) return -1;
    memset(adu, 0, sizeof(modbus_adu_t));
    adu->mbap.transaction_id = trans_id;
    adu->mbap.protocol_id = 0;
    adu->mbap.length = 6;
    adu->mbap.unit_id = unit_id;
    adu->function_code = MODBUS_FC_READ_HOLDING_REGISTERS;
    adu->pdu_data[0] = (uint8_t)(start_addr >> 8);
    adu->pdu_data[1] = (uint8_t)(start_addr & 0xFF);
    adu->pdu_data[2] = (uint8_t)(count >> 8);
    adu->pdu_data[3] = (uint8_t)(count & 0xFF);
    adu->pdu_data_len = 4;
    return 0;
}

int modbus_build_write_multiple_regs(modbus_adu_t *adu, uint16_t trans_id,
    uint8_t unit_id, uint16_t start_addr, const uint16_t *values, uint16_t count) {
    /* Build Write Multiple Registers request (FC 16 = 0x10).
     * PDU: [FC=0x10] [StartAddr(2)] [Count(2)] [ByteCount] [Values(N*2)]
     * ByteCount = count * 2.
     * MBAP length = 1 + 5 + count*2.
     * Validates: count in [1, 123] (max PDU 253 bytes). */
    if (!adu || !values || count < 1 || count > 123) return -1;
    memset(adu, 0, sizeof(modbus_adu_t));
    adu->mbap.transaction_id = trans_id;
    adu->mbap.protocol_id = 0;
    adu->mbap.length = 6 + (uint16_t)(count * 2);
    adu->mbap.unit_id = unit_id;
    adu->function_code = MODBUS_FC_WRITE_MULTIPLE_REGISTERS;
    int pos = 0;
    adu->pdu_data[pos++] = (uint8_t)(start_addr >> 8);
    adu->pdu_data[pos++] = (uint8_t)(start_addr & 0xFF);
    adu->pdu_data[pos++] = (uint8_t)(count >> 8);
    adu->pdu_data[pos++] = (uint8_t)(count & 0xFF);
    adu->pdu_data[pos++] = (uint8_t)(count * 2);
    for (uint16_t i = 0; i < count; i++) {
        adu->pdu_data[pos++] = (uint8_t)(values[i] >> 8);
        adu->pdu_data[pos++] = (uint8_t)(values[i] & 0xFF);
    }
    adu->pdu_data_len = (uint16_t)pos;
    return 0;
}

int modbus_parse_read_regs_response(const modbus_adu_t *adu,
    uint16_t *values, uint16_t max_count) {
    /* Parse Read Holding Registers response.
     * Response PDU: [FC=0x03] [ByteCount] [Values...]
     * Returns number of registers extracted, or -1 on error.
     * Checks: function code must be 0x03, byte count must be consistent. */
    if (!adu || !values) return -1;
    if (adu->function_code != MODBUS_FC_READ_HOLDING_REGISTERS) return -1;
    if (adu->pdu_data_len < 2) return -1;
    uint8_t byte_count = adu->pdu_data[0];
    if (byte_count % 2 != 0) return -1;
    uint16_t reg_count = byte_count / 2;
    if (reg_count > max_count) return -1;
    for (uint16_t i = 0; i < reg_count; i++) {
        values[i] = ((uint16_t)adu->pdu_data[1 + i*2] << 8)
                   | adu->pdu_data[1 + i*2 + 1];
    }
    return reg_count;
}

modbus_exception_t modbus_check_exception(const modbus_adu_t *adu) {
    /* Check if response indicates a Modbus exception.
     * Exception: function_code bit 7 set (0x80 mask).
     * Exception code is in pdu_data[0]. */
    if (!adu) return MODBUS_EX_NONE;
    if ((adu->function_code & 0x80) == 0) return MODBUS_EX_NONE;
    if (adu->pdu_data_len < 1) return MODBUS_EX_SLAVE_DEVICE_FAIL;
    return (modbus_exception_t)adu->pdu_data[0];
}

int modbus_serialize_adu(const modbus_adu_t *adu, uint8_t *buf, size_t buf_size) {
    /* Serialize Modbus ADU to wire format.
     * MBAP(7) + PDU(N). Total = 7 + pdu_data_len.
     * Returns bytes written or -1 if buffer too small. */
    if (!adu || !buf) return -1;
    size_t total = 7 + adu->pdu_data_len;
    if (buf_size < total) return -1;
    int pos = 0;
    buf[pos++] = (uint8_t)(adu->mbap.transaction_id >> 8);
    buf[pos++] = (uint8_t)(adu->mbap.transaction_id & 0xFF);
    buf[pos++] = (uint8_t)(adu->mbap.protocol_id >> 8);
    buf[pos++] = (uint8_t)(adu->mbap.protocol_id & 0xFF);
    buf[pos++] = (uint8_t)(adu->mbap.length >> 8);
    buf[pos++] = (uint8_t)(adu->mbap.length & 0xFF);
    buf[pos++] = adu->mbap.unit_id;
    buf[pos++] = adu->function_code;
    memcpy(&buf[pos], adu->pdu_data, adu->pdu_data_len);
    pos += adu->pdu_data_len;
    return pos;
}

int modbus_deserialize_adu(const uint8_t *buf, size_t buf_len, modbus_adu_t *adu) {
    /* Deserialize wire-format Modbus TCP ADU.
     * Validates MBAP length field matches actual data.
     * Returns 0 on success, -1 on parse error. */
    if (!buf || !adu || buf_len < 8) return -1;
    memset(adu, 0, sizeof(modbus_adu_t));
    int pos = 0;
    adu->mbap.transaction_id = ((uint16_t)buf[pos] << 8) | buf[pos+1]; pos += 2;
    adu->mbap.protocol_id = ((uint16_t)buf[pos] << 8) | buf[pos+1]; pos += 2;
    uint16_t length = ((uint16_t)buf[pos] << 8) | buf[pos+1]; pos += 2;
    adu->mbap.length = length;
    adu->mbap.unit_id = buf[pos]; pos += 1;
    if (buf_len - pos < 1) return -1;
    adu->function_code = (modbus_function_code_t)buf[pos]; pos += 1;
    uint16_t pdu_len = length - 1; /* MBAP length = unit_id(1) + PDU; PDU = func(1) + data */
    if (pdu_len < 1) return -1;
    pdu_len -= 1; /* subtract function code byte already consumed */
    if (pdu_len > 253) return -1;
    if (buf_len - pos < pdu_len) return -1;
    memcpy(adu->pdu_data, &buf[pos], pdu_len);
    adu->pdu_data_len = pdu_len;
    return 0;
}

void modbus_data_model_init(modbus_data_model_t *model) {
    /* Initialize Modbus data model to all zeros.
     * 8192 coils (1 byte each for simplicity), 8192 discrete inputs,
     * 8192 holding registers, 8192 input registers. */
    if (!model) return;
    memset(model, 0, sizeof(modbus_data_model_t));
}

uint16_t modbus_read_holding_register(const modbus_data_model_t *model, uint16_t addr) {
    if (!model || addr >= 8192) return 0;
    return model->holding_registers[addr];
}

int modbus_write_holding_register(modbus_data_model_t *model, uint16_t addr, uint16_t value) {
    if (!model || addr >= 8192) return -1;
    model->holding_registers[addr] = value;
    return 0;
}


int cip_build_forward_close(uint32_t connection_id, cip_request_t *req) {
    if (!req) return -1;
    memset(req, 0, sizeof(cip_request_t));
    req->service = CIP_DELETE;
    req->path.class_id = CIP_CLASS_CONNECTION;
    req->path.instance_id = (uint16_t)(connection_id & 0xFFFF);
    req->path.has_attribute = 0;
    /* Forward Close path: Connection Manager class, specific connection instance */
    req->request_data[0] = 0x02; /* Priority: high */
    req->request_data[1] = (uint8_t)(connection_id & 0xFF);
    req->request_data[2] = (uint8_t)((connection_id >> 8) & 0xFF);
    req->request_data_len = 3;
    return 0;
}

int cip_parse_forward_close_resp(const cip_response_t *resp) {
    if (!resp) return -1;
    if (resp->status == CIP_STATUS_SUCCESS || resp->status == CIP_STATUS_CONNECTION_LOST)
        return 0;
    return -1;
}

int cip_build_get_attribute_single(uint16_t class_id, uint16_t instance_id,
                                   uint16_t attr_id, cip_request_t *req) {
    if (!req) return -1;
    memset(req, 0, sizeof(cip_request_t));
    req->service = CIP_GET_ATTRIBUTE_SINGLE;
    req->path.class_id = class_id;
    req->path.instance_id = instance_id;
    req->path.attribute_id = attr_id;
    req->path.has_attribute = 1;
    req->request_data_len = 0;
    return 0;
}
