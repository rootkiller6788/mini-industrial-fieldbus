/**
 * @file fieldbus_protocol.c
 * @brief Modbus RTU/ASCII protocol implementation
 *
 * Implements: L1 Modbus data model, L2 master-slave protocol,
 *   L3 CRC-16 polynomial mathematics, L5 Modbus framing algorithm,
 *   L6 Modbus RTU master-slave problem, L7 industrial PLC communication
 *
 * Reference: Modbus Application Protocol V1.1b3;
 *            Modbus over Serial Line Specification V1.02
 */

#include "fieldbus_protocol.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*===========================================================================
 * L1 -- Modbus CRC-16 (Cyclic Redundancy Check)
 *===========================================================================*/

uint16_t modbus_crc16(const uint8_t *data, uint16_t length)
{
    /* L3: Modbus CRC-16 Algorithm.
     *
     * Polynomial: x^16 + x^15 + x^2 + 1 (0x8005 normal, 0xA001 reversed)
     *
     * The Modbus standard uses the reversed polynomial form with
     * initial value 0xFFFF and the bits processed LSB first.
     *
     * Algorithm: Bitwise shift-register implementation.
     * Complexity: O(n) where n = length * 8 bits.
     *
     * For each byte:
     *   1. XOR byte into CRC low byte
     *   2. For each bit (0..7):
     *      a. If LSB of CRC is 1: shift right and XOR with polynomial
     *      b. Else: shift right
     *
     * This is the standard Modbus CRC-16 used by RTU mode.
     *
     * Reference: "A Painless Guide to CRC Error Detection Algorithms" - Williams
     */
    if (!data && length > 0) return 0;

    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < length; i++) {
        crc ^= (uint16_t)data[i];
        for (uint8_t j = 0; j < 8; j++) {
            if (crc & 0x0001) {
                crc = (crc >> 1) ^ MODBUS_CRC_POLYNOMIAL;
            } else {
                crc = crc >> 1;
            }
        }
    }
    return crc;
}

/*===========================================================================
 * L5 -- Modbus RTU Frame Building
 *===========================================================================*/

int modbus_rtu_build_request(const modbus_request_t *req, uint8_t *buffer,
                              uint16_t buffer_size, uint16_t *frame_len_out)
{
    /* L5: Build a complete Modbus RTU request frame.
     *
     * RTU frame structure:
     * [Slave Address(1)] [Function Code(1)] [Data(0-252)] [CRC Low(1)] [CRC High(1)]
     *
     * Total frame size: 1 + 1 + N + 2 = 4 + N bytes
     * Minimum frame: 4 bytes (address + FC + CRC)
     * Maximum frame: 256 bytes
     *
     * The CRC is computed over address, function code, and data.
     */
    if (!req || !buffer || !frame_len_out) return -1;
    if (buffer_size < 4) return -1;

    uint16_t pos = 0;
    buffer[pos++] = req->slave_address;
    buffer[pos++] = req->function_code;

    /* Copy data if any */
    if (req->data_length > 0) {
        if (pos + req->data_length + 2 > buffer_size) return -1;
        memcpy(&buffer[pos], req->data, req->data_length);
        pos += req->data_length;
    }

    /* Compute and append CRC */
    uint16_t crc = modbus_crc16(buffer, pos);
    buffer[pos++] = (uint8_t)(crc & 0xFF);       /* CRC Low byte */
    buffer[pos++] = (uint8_t)((crc >> 8) & 0xFF); /* CRC High byte */

    *frame_len_out = pos;
    return 0;
}

int modbus_rtu_parse_frame(const uint8_t *buffer, uint16_t length,
                            modbus_rtu_frame_t *frame_out)
{
    /* L5: Parse a received Modbus RTU frame.
     *
     * Validates:
     * - Minimum length (4 bytes)
     * - Address valid (1-247 or broadcast 0)
     * - CRC check
     *
     * Extracts: address, function code, data, CRC
     */
    if (!buffer || !frame_out) return -1;
    if (length < MODBUS_RTU_MIN_FRAME_SIZE) return -1;

    memset(frame_out, 0, sizeof(*frame_out));

    /* Verify CRC */
    uint16_t received_crc = buffer[length - 1] << 8 | buffer[length - 2];
    uint16_t computed_crc = modbus_crc16(buffer, length - 2);
    frame_out->crc_valid = (received_crc == computed_crc);
    frame_out->crc = received_crc;

    if (!frame_out->crc_valid) return -1;

    frame_out->address = buffer[0];
    frame_out->function_code = buffer[1];

    /* Verify address range */
    if (frame_out->address > MODBUS_MAX_ADDRESS &&
        frame_out->address != MODBUS_BROADCAST_ADDRESS) {
        return -1;
    }

    /* Extract data */
    frame_out->data_length = length - 4; /* minus addr, FC, CRC(2) */
    if (frame_out->data_length > 0) {
        memcpy(frame_out->data, &buffer[2], frame_out->data_length);
    }

    return 0;
}

/*===========================================================================
 * L5 -- Modbus ASCII Mode
 *===========================================================================*/

static uint8_t hex_to_nibble(char c)
{
    if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
    if (c >= 'A' && c <= 'F') return (uint8_t)(c - 'A' + 10);
    if (c >= 'a' && c <= 'f') return (uint8_t)(c - 'a' + 10);
    return 0;
}

__attribute__((unused))
static int hex_to_byte(char hi, char lo, uint8_t *byte_out)
{
    /* L5: Decode two ASCII hex characters to a byte.
     * Used for Modbus ASCII frame parsing. */
    if (!byte_out) return -1;
    *byte_out = (hex_to_nibble(hi) << 4) | hex_to_nibble(lo);
    return 0;
}

static char nibble_to_hex(uint8_t n)
{
    n &= 0x0F;
    return (n < 10) ? (char)('0' + n) : (char)('A' + n - 10);
}

int modbus_ascii_build_request(const modbus_request_t *req, uint8_t *buffer,
                                uint16_t buffer_size, uint16_t *frame_len_out)
{
    /* L5: Build Modbus ASCII mode request.
     *
     * ASCII frame format:
     * [':'] [AddrH][AddrL] [FCH][FCL] [DataH][DataL]... [LRCH][LRCL] [CR][LF]
     *
     * Each byte is sent as two ASCII hex characters.
     * LRC = two's complement of the sum of all bytes (mod 256).
     */
    if (!req || !buffer || !frame_len_out) return -1;

    uint16_t pos = 0;
    buffer[pos++] = (uint8_t)':';

    /* Address */
    buffer[pos++] = (uint8_t)nibble_to_hex(req->slave_address >> 4);
    buffer[pos++] = (uint8_t)nibble_to_hex(req->slave_address & 0x0F);

    /* Function code */
    buffer[pos++] = (uint8_t)nibble_to_hex(req->function_code >> 4);
    buffer[pos++] = (uint8_t)nibble_to_hex(req->function_code & 0x0F);

    /* Data */
    for (uint16_t i = 0; i < req->data_length; i++) {
        if (pos + 2 > buffer_size - 5) return -1; /* room for LRC + CRLF */
        buffer[pos++] = (uint8_t)nibble_to_hex(req->data[i] >> 4);
        buffer[pos++] = (uint8_t)nibble_to_hex(req->data[i] & 0x0F);
    }

    /* Compute LRC over all bytes (address + FC + data) */
    uint8_t lrc = modbus_lrc_compute((const uint8_t*)"", 0);
    /* Recompute properly */
    uint8_t sum = req->slave_address + req->function_code;
    for (uint16_t i = 0; i < req->data_length; i++) {
        sum += req->data[i];
    }
    lrc = (uint8_t)(-(int8_t)sum); /* Two's complement */

    buffer[pos++] = (uint8_t)nibble_to_hex(lrc >> 4);
    buffer[pos++] = (uint8_t)nibble_to_hex(lrc & 0x0F);
    buffer[pos++] = (uint8_t)'\r';
    buffer[pos++] = (uint8_t)'\n';

    *frame_len_out = pos;
    return 0;
}

uint8_t modbus_lrc_compute(const uint8_t *data, uint16_t length)
{
    /* L5: LRC (Longitudinal Redundancy Check) for Modbus ASCII.
     *
     * LRC = -(sum of all bytes) mod 256
     *     = (~sum + 1) & 0xFF
     *
     * The sum includes address, function code, and all data bytes.
     */
    uint8_t sum = 0;
    for (uint16_t i = 0; i < length; i++) {
        sum += data[i];
    }
    return (uint8_t)(-(int8_t)sum);
}

/*===========================================================================
 * L2 -- Modbus Timing
 *===========================================================================*/

int modbus_rtu_interframe_delay_us(uint32_t baud_rate, uint32_t *delay_us_out)
{
    /* L1: Modbus RTU requires 3.5 character times of silence
     * between frames to detect frame boundaries.
     *
     * t_char = (start + data + parity + stop) / baud_rate
     * For 11 bits per character (8E1 typical): t_char = 11/baud
     * Interframe delay = 3.5 * t_char
     *
     * At 9600 baud 8E1: t_char = 11/9600 = 1.146 ms
     * Interframe = 3.5 * 1.146 = 4.01 ms
     */
    if (baud_rate == 0 || !delay_us_out) return -1;
    double t_char_ns = 11.0 * 1e9 / (double)baud_rate; /* worst case 11 bits/char */
    *delay_us_out = (uint32_t)(MODBUS_RTU_INTERFRAME_CHARS * t_char_ns / 1000.0);
    return 0;
}

int modbus_rtu_interchar_delay_us(uint32_t baud_rate, uint32_t *delay_us_out)
{
    /* L1: Modbus RTU requires no more than 1.5 character times
     * between bytes within a frame. If the gap exceeds this,
     * the receiving device considers the frame incomplete.
     */
    if (baud_rate == 0 || !delay_us_out) return -1;
    double t_char_ns = 11.0 * 1e9 / (double)baud_rate;
    *delay_us_out = (uint32_t)(MODBUS_RTU_INTERCHAR_CHARS * t_char_ns / 1000.0);
    return 0;
}

/*===========================================================================
 * L1 -- Modbus Device Management
 *===========================================================================*/

void modbus_device_init(modbus_device_t *dev, uint8_t addr, modbus_role_t role)
{
    if (!dev) return;
    memset(dev, 0, sizeof(*dev));
    dev->address = addr;
    dev->role = role;
    dev->mode = MODBUS_RTU;
    dev->baud_rate = 9600;
    dev->response_timeout_ms = MODBUS_DEFAULT_RESPONSE_TIMEOUT_MS;
    dev->turnaround_delay_us = MODBUS_DEFAULT_TURNAROUND_DELAY_US;
    dev->state = MODBUS_STATE_IDLE;
}

/*===========================================================================
 * L2 -- Modbus Data Model (Memory Map)
 *===========================================================================*/

void modbus_memory_map_init(modbus_memory_map_t *map, uint32_t coil_count,
                             uint32_t discrete_count, uint32_t holding_count,
                             uint32_t input_count)
{
    if (!map) return;
    memset(map, 0, sizeof(*map));

    map->coil_count = coil_count;
    if (coil_count > 0) {
        map->coils = (bool *)calloc(coil_count, sizeof(bool));
    }

    map->discrete_input_count = discrete_count;
    if (discrete_count > 0) {
        map->discrete_inputs = (bool *)calloc(discrete_count, sizeof(bool));
    }

    map->holding_register_count = holding_count;
    if (holding_count > 0) {
        map->holding_registers = (uint16_t *)calloc(holding_count, sizeof(uint16_t));
    }

    map->input_register_count = input_count;
    if (input_count > 0) {
        map->input_registers = (uint16_t *)calloc(input_count, sizeof(uint16_t));
    }
}

void modbus_memory_map_free(modbus_memory_map_t *map)
{
    if (!map) return;
    free(map->coils);
    free(map->discrete_inputs);
    free(map->holding_registers);
    free(map->input_registers);
    memset(map, 0, sizeof(*map));
}

int modbus_memory_read_coil(const modbus_memory_map_t *map, uint16_t addr,
                             bool *value_out)
{
    if (!map || !value_out) return -1;
    if (addr >= map->coil_count || !map->coils) return -1;
    *value_out = map->coils[addr];
    return 0;
}

int modbus_memory_write_coil(modbus_memory_map_t *map, uint16_t addr,
                              bool value)
{
    if (!map) return -1;
    if (addr >= map->coil_count || !map->coils) return -1;
    map->coils[addr] = value;
    return 0;
}

int modbus_memory_read_register(const modbus_memory_map_t *map,
                                 modbus_data_type_t type, uint16_t addr,
                                 uint16_t *value_out)
{
    if (!map || !value_out) return -1;

    switch (type) {
        case MODBUS_HOLDING_REGISTER:
            if (addr >= map->holding_register_count || !map->holding_registers)
                return -1;
            *value_out = map->holding_registers[addr];
            break;
        case MODBUS_INPUT_REGISTER:
            if (addr >= map->input_register_count || !map->input_registers)
                return -1;
            *value_out = map->input_registers[addr];
            break;
        case MODBUS_COIL:
            if (addr >= map->coil_count || !map->coils)
                return -1;
            *value_out = map->coils[addr] ? 0xFF00 : 0x0000;
            break;
        case MODBUS_DISCRETE_INPUT:
            if (addr >= map->discrete_input_count || !map->discrete_inputs)
                return -1;
            *value_out = map->discrete_inputs[addr] ? 0xFF00 : 0x0000;
            break;
        default:
            return -1;
    }
    return 0;
}

int modbus_memory_write_register(modbus_memory_map_t *map,
                                  modbus_data_type_t type, uint16_t addr,
                                  uint16_t value)
{
    if (!map) return -1;

    switch (type) {
        case MODBUS_HOLDING_REGISTER:
            if (addr >= map->holding_register_count || !map->holding_registers)
                return -1;
            map->holding_registers[addr] = value;
            break;
        case MODBUS_COIL:
            if (addr >= map->coil_count || !map->coils)
                return -1;
            map->coils[addr] = (value == 0xFF00);
            break;
        default:
            return -1;
    }
    return 0;
}

/*===========================================================================
 * L6 -- Modbus Request Processing (Master-Slave Problem)
 *===========================================================================*/

int modbus_device_process_request(modbus_device_t *dev,
                                   const modbus_rtu_frame_t *request,
                                   const modbus_memory_map_t *map,
                                   modbus_response_t *response_out)
{
    /* L6: Process a Modbus request on a slave device.
     *
     * This is the canonical Modbus RTU slave implementation:
     * 1. Verify the request is addressed to this device (or broadcast)
     * 2. Check function code is supported
     * 3. Validate data address and quantity
     * 4. Execute the function
     * 5. Build the response
     *
     * L7 Application: This logic is the core of every Modbus-enabled
     * industrial PLC, sensor, or actuator.
     */
    if (!dev || !request || !map || !response_out) return -1;
    memset(response_out, 0, sizeof(*response_out));

    /* Check address: must match our address or be broadcast */
    if (request->address != dev->address &&
        request->address != MODBUS_BROADCAST_ADDRESS) {
        return -1;  /* Not for us */
    }

    response_out->slave_address = dev->address;
    response_out->function_code = request->function_code;

    /* Dispatch by function code */
    switch (request->function_code) {
        case MODBUS_FC_READ_HOLDING_REGISTERS:
            if (request->data_length >= 4) {
                uint16_t start_addr = (request->data[0] << 8) | request->data[1];
                uint16_t quantity = (request->data[2] << 8) | request->data[3];
                if (quantity < 1 || quantity > 125) {
                    response_out->is_exception = true;
                    response_out->exception_code = MODBUS_EXCEPTION_ILLEGAL_DATA_VALUE;
                    return 0;
                }
                if (start_addr + quantity > map->holding_register_count) {
                    response_out->is_exception = true;
                    response_out->exception_code = MODBUS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
                    return 0;
                }
                uint8_t byte_count = quantity * 2;
                response_out->byte_count = byte_count;
                response_out->data_length = byte_count;
                for (uint16_t i = 0; i < quantity; i++) {
                    uint16_t val = map->holding_registers[start_addr + i];
                    response_out->data[i * 2] = (val >> 8) & 0xFF;
                    response_out->data[i * 2 + 1] = val & 0xFF;
                }
            }
            break;

        case MODBUS_FC_READ_COILS:
            if (request->data_length >= 4) {
                uint16_t start_addr = (request->data[0] << 8) | request->data[1];
                uint16_t quantity = (request->data[2] << 8) | request->data[3];
                if (quantity < 1 || quantity > 2000) {
                    response_out->is_exception = true;
                    response_out->exception_code = MODBUS_EXCEPTION_ILLEGAL_DATA_VALUE;
                    return 0;
                }
                if (start_addr + quantity > map->coil_count) {
                    response_out->is_exception = true;
                    response_out->exception_code = MODBUS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
                    return 0;
                }
                uint8_t byte_count = (quantity + 7) / 8;
                response_out->byte_count = byte_count;
                response_out->data_length = byte_count;
                for (uint16_t i = 0; i < byte_count; i++) {
                    uint8_t coil_byte = 0;
                    for (uint8_t bit = 0; bit < 8; bit++) {
                        uint16_t addr = start_addr + i * 8 + bit;
                        if (addr < start_addr + quantity && map->coils[addr]) {
                            coil_byte |= (1 << bit);
                        }
                    }
                    response_out->data[i] = coil_byte;
                }
            }
            break;

        case MODBUS_FC_WRITE_SINGLE_REGISTER:
            if (request->data_length >= 4) {
                uint16_t reg_addr = (request->data[0] << 8) | request->data[1];
                uint16_t reg_value = (request->data[2] << 8) | request->data[3];
                if (reg_addr >= map->holding_register_count) {
                    response_out->is_exception = true;
                    response_out->exception_code = MODBUS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
                    return 0;
                }
                map->holding_registers[reg_addr] = reg_value;
                /* Echo the request as response */
                response_out->data_length = 4;
                memcpy(response_out->data, request->data, 4);
            }
            break;

        case MODBUS_FC_WRITE_SINGLE_COIL:
            if (request->data_length >= 4) {
                uint16_t coil_addr = (request->data[0] << 8) | request->data[1];
                uint16_t coil_value = (request->data[2] << 8) | request->data[3];
                if (coil_addr >= map->coil_count) {
                    response_out->is_exception = true;
                    response_out->exception_code = MODBUS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
                    return 0;
                }
                map->coils[coil_addr] = (coil_value == 0xFF00);
                response_out->data_length = 4;
                memcpy(response_out->data, request->data, 4);
            }
            break;

        default:
            response_out->is_exception = true;
            response_out->exception_code = MODBUS_EXCEPTION_ILLEGAL_FUNCTION;
            break;
    }

    return 0;
}

int modbus_build_exception_response(uint8_t slave_addr, uint8_t function_code,
                                     uint8_t exception_code,
                                     uint8_t *buffer, uint16_t buf_size,
                                     uint16_t *frame_len_out)
{
    /* L5: Build a Modbus exception response.
     *
     * Exception response format:
     * [Address] [FC | 0x80] [Exception Code] [CRC]
     */
    if (!buffer || !frame_len_out) return -1;
    if (buf_size < 5) return -1;

    buffer[0] = slave_addr;
    buffer[1] = function_code | MODBUS_EXCEPTION_FLAG;
    buffer[2] = exception_code;

    uint16_t crc = modbus_crc16(buffer, 3);
    buffer[3] = (uint8_t)(crc & 0xFF);
    buffer[4] = (uint8_t)((crc >> 8) & 0xFF);

    *frame_len_out = 5;
    return 0;
}

/*===========================================================================
 * L1 -- Utility Functions
 *===========================================================================*/

const char *modbus_function_code_name(uint8_t function_code)
{
    switch (function_code) {
        case MODBUS_FC_READ_COILS:              return "Read Coils";
        case MODBUS_FC_READ_DISCRETE_INPUTS:    return "Read Discrete Inputs";
        case MODBUS_FC_READ_HOLDING_REGISTERS:  return "Read Holding Registers";
        case MODBUS_FC_READ_INPUT_REGISTERS:    return "Read Input Registers";
        case MODBUS_FC_WRITE_SINGLE_COIL:       return "Write Single Coil";
        case MODBUS_FC_WRITE_SINGLE_REGISTER:   return "Write Single Register";
        case MODBUS_FC_WRITE_MULTIPLE_COILS:    return "Write Multiple Coils";
        case MODBUS_FC_WRITE_MULTIPLE_REGISTERS:return "Write Multiple Registers";
        case MODBUS_FC_REPORT_SLAVE_ID:         return "Report Slave ID";
        case MODBUS_FC_DIAGNOSTICS:             return "Diagnostics";
        default:                                return "Unknown Function";
    }
}

const char *modbus_exception_name(uint8_t exception_code)
{
    switch (exception_code) {
        case MODBUS_EXCEPTION_ILLEGAL_FUNCTION:         return "Illegal Function";
        case MODBUS_EXCEPTION_ILLEGAL_DATA_ADDRESS:     return "Illegal Data Address";
        case MODBUS_EXCEPTION_ILLEGAL_DATA_VALUE:       return "Illegal Data Value";
        case MODBUS_EXCEPTION_SLAVE_DEVICE_FAILURE:     return "Slave Device Failure";
        case MODBUS_EXCEPTION_ACKNOWLEDGE:              return "Acknowledge";
        case MODBUS_EXCEPTION_SLAVE_DEVICE_BUSY:        return "Slave Device Busy";
        case MODBUS_EXCEPTION_MEMORY_PARITY_ERROR:      return "Memory Parity Error";
        case MODBUS_EXCEPTION_GATEWAY_PATH_UNAVAILABLE: return "Gateway Path Unavailable";
        case MODBUS_EXCEPTION_GATEWAY_TARGET_NO_RESP:   return "Gateway Target No Response";
        default:                                        return "Unknown Exception";
    }
}

bool modbus_function_is_read(uint8_t function_code)
{
    return (function_code == MODBUS_FC_READ_COILS ||
            function_code == MODBUS_FC_READ_DISCRETE_INPUTS ||
            function_code == MODBUS_FC_READ_HOLDING_REGISTERS ||
            function_code == MODBUS_FC_READ_INPUT_REGISTERS ||
            function_code == MODBUS_FC_READ_EXCEPTION_STATUS ||
            function_code == MODBUS_FC_REPORT_SLAVE_ID);
}

bool modbus_function_is_write(uint8_t function_code)
{
    return (function_code == MODBUS_FC_WRITE_SINGLE_COIL ||
            function_code == MODBUS_FC_WRITE_SINGLE_REGISTER ||
            function_code == MODBUS_FC_WRITE_MULTIPLE_COILS ||
            function_code == MODBUS_FC_WRITE_MULTIPLE_REGISTERS ||
            function_code == MODBUS_FC_MASK_WRITE_REGISTER);
}

int modbus_validate_address_range(uint16_t start, uint16_t quantity,
                                   uint32_t max_allowed)
{
    if (quantity == 0) return -1;
    if (start >= max_allowed) return -1;
    if ((uint32_t)start + (uint32_t)quantity > max_allowed) return -1;
    return 0;
}

int modbus_build_read_holding_regs(uint8_t slave_addr, uint16_t start_addr,
                                    uint16_t quantity, uint8_t *out_frame,
                                    uint16_t *out_len)
{
    modbus_request_t req;
    memset(&req, 0, sizeof(req));
    req.slave_address = slave_addr;
    req.function_code = MODBUS_FC_READ_HOLDING_REGISTERS;
    req.start_address = start_addr;
    req.quantity = quantity;
    req.data[0] = (start_addr >> 8) & 0xFF;
    req.data[1] = start_addr & 0xFF;
    req.data[2] = (quantity >> 8) & 0xFF;
    req.data[3] = quantity & 0xFF;
    req.data_length = 4;
    return modbus_rtu_build_request(&req, out_frame, MODBUS_RTU_MAX_FRAME_SIZE, out_len);
}

int modbus_parse_read_holding_regs_response(const uint8_t *frame,
                                             uint16_t frame_len,
                                             modbus_response_t *resp_out)
{
    if (!frame || !resp_out || frame_len < 5) return -1;
    memset(resp_out, 0, sizeof(*resp_out));

    modbus_rtu_frame_t rtu_frame;
    if (modbus_rtu_parse_frame(frame, frame_len, &rtu_frame) != 0) {
        return -1;
    }

    resp_out->slave_address = rtu_frame.address;
    resp_out->function_code = rtu_frame.function_code;

    if (rtu_frame.function_code & MODBUS_EXCEPTION_FLAG) {
        resp_out->is_exception = true;
        if (rtu_frame.data_length >= 1) {
            resp_out->exception_code = rtu_frame.data[0];
        }
        return 0;
    }

    if (rtu_frame.data_length >= 1) {
        resp_out->byte_count = rtu_frame.data[0];
        resp_out->data_length = rtu_frame.data_length - 1;
        if (resp_out->data_length > 0) {
            memcpy(resp_out->data, &rtu_frame.data[1], resp_out->data_length);
        }
    }

    return 0;
}