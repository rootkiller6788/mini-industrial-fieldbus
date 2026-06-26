/**
 * @file modbus_core.c
 * @brief Modbus Protocol Core Implementation
 *
 * Implements: CRC-16, LRC, PDU construction/parsing, function code handlers,
 * slave device model, throughput analysis.
 *
 * Reference: MODBUS Application Protocol Specification V1.1b3
 *
 * Course Alignment:
 *   MIT 6.003 — Signal processing (CRC as polynomial division)
 *   Stanford EE359 — Throughput analysis (Shannon capacity for serial channels)
 *   Berkeley EE16A/B — CRC polynomial arithmetic in GF(2)
 *   Illinois ECE 459 — Protocol state machine design
 *   Michigan EECS 455 — Error detection via CRC
 */

#include "modbus_core.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

/* =========================================================================
 * L3: Mathematical Structures — CRC-16 (polynomial 0x8005 / 0xA001 reflected)
 *
 * G(x) = x^16 + x^15 + x^2 + 1
 * The table uses the reflected polynomial 0xA001.
 * CRC(data || CRC) = 0 for valid frames — this property enables
 * efficient verification without comparing against stored CRC.
 * ========================================================================= */

uint16_t modbus_crc16(const uint8_t *data, size_t length)
{
    static const uint16_t crc_table[256] = {
        0x0000,0xC0C1,0xC181,0x0140,0xC301,0x03C0,0x0280,0xC241,0xC601,0x06C0,0x0780,0xC741,0x0500,0xC5C1,0xC481,0x0440,
        0xCC01,0x0CC0,0x0D80,0xCD41,0x0F00,0xCFC1,0xCE81,0x0E40,0x0A00,0xCAC1,0xCB81,0x0B40,0xC901,0x09C0,0x0880,0xC841,
        0xD801,0x18C0,0x1980,0xD941,0x1B00,0xDBC1,0xDA81,0x1A40,0x1E00,0xDEC1,0xDF81,0x1F40,0xDD01,0x1DC0,0x1C80,0xDC41,
        0x1400,0xD4C1,0xD581,0x1540,0xD701,0x17C0,0x1680,0xD641,0xD201,0x12C0,0x1380,0xD341,0x1100,0xD1C1,0xD081,0x1040,
        0xF001,0x30C0,0x3180,0xF141,0x3300,0xF3C1,0xF281,0x3240,0x3600,0xF6C1,0xF781,0x3740,0xF501,0x35C0,0x3480,0xF441,
        0x3C00,0xFCC1,0xFD81,0x3D40,0xFF01,0x3FC0,0x3E80,0xFE41,0xFA01,0x3AC0,0x3B80,0xFB41,0x3900,0xF9C1,0xF881,0x3840,
        0x2800,0xE8C1,0xE981,0x2940,0xEB01,0x2BC0,0x2A80,0xEA41,0xEE01,0x2EC0,0x2F80,0xEF41,0x2D00,0xEDC1,0xEC81,0x2C40,
        0xE401,0x24C0,0x2580,0xE541,0x2700,0xE7C1,0xE681,0x2640,0x2200,0xE2C1,0xE381,0x2340,0xE101,0x21C0,0x2080,0xE041,
        0xA001,0x60C0,0x6180,0xA141,0x6300,0xA3C1,0xA281,0x6240,0x6600,0xA6C1,0xA781,0x6740,0xA501,0x65C0,0x6480,0xA441,
        0x6C00,0xACC1,0xAD81,0x6D40,0xAF01,0x6FC0,0x6E80,0xAE41,0xAA01,0x6AC0,0x6B80,0xAB41,0x6900,0xA9C1,0xA881,0x6840,
        0x7800,0xB8C1,0xB981,0x7940,0xBB01,0x7BC0,0x7A80,0xBA41,0xBE01,0x7EC0,0x7F80,0xBF41,0x7D00,0xBDC1,0xBC81,0x7C40,
        0xB401,0x74C0,0x7580,0xB541,0x7700,0xB7C1,0xB681,0x7640,0x7200,0xB2C1,0xB381,0x7340,0xB101,0x71C0,0x7080,0xB041,
        0x5000,0x90C1,0x9181,0x5140,0x9301,0x53C0,0x5280,0x9241,0x9601,0x56C0,0x5780,0x9741,0x5500,0x95C1,0x9481,0x5440,
        0x9C01,0x5CC0,0x5D80,0x9D41,0x5F00,0x9FC1,0x9E81,0x5E40,0x5A00,0x9AC1,0x9B81,0x5B40,0x9901,0x59C0,0x5880,0x9841,
        0x8801,0x48C0,0x4980,0x8941,0x4B00,0x8BC1,0x8A81,0x4A40,0x4E00,0x8EC1,0x8F81,0x4F40,0x8D01,0x4DC0,0x4C80,0x8C41,
        0x4400,0x84C1,0x8581,0x4540,0x8701,0x47C0,0x4680,0x8641,0x8201,0x42C0,0x4380,0x8341,0x4100,0x81C1,0x8081,0x4040
    };

    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < length; i++) {
        uint8_t idx = (uint8_t)(crc ^ data[i]);
        crc = (uint16_t)((crc >> 8) ^ crc_table[idx]);
    }
    return crc;
}

/* =========================================================================
 * L3: Mathematical Structures — LRC (Longitudinal Redundancy Check)
 *
 * LRC = -(sum of all bytes) mod 256 = two's complement of byte sum.
 * Used in Modbus ASCII mode.
 * In GF(2^8): addition ≡ subtraction, so LRC would just be the sum.
 * But Modbus ASCII uses regular unsigned arithmetic.
 * Complexity: O(n).
 * ========================================================================= */

uint8_t modbus_lrc(const uint8_t *data, size_t length)
{
    uint16_t sum = 0;
    for (size_t i = 0; i < length; i++) {
        sum = (uint16_t)(sum + data[i]);
    }
    return (uint8_t)((0x100 - (sum & 0xFF)) & 0xFF);
}

/* =========================================================================
 * L4: Fundamental Laws — Bus Timing (Shannon Capacity Application)
 *
 * Shannon-Hartley: C = B * log2(1 + SNR)
 * RS-485 at SNR=20dB: C ≈ B * 6.66, but practical Modbus is far lower
 * due to half-duplex turnaround and framing overhead (~10-30% of line rate).
 *
 * Character time: 8N1=10 bits, 8E1/8O1=11 bits
 * t1.5 = 1.5 char times (inter-char silence threshold)
 * t3.5 = 3.5 char times (inter-frame silence delimiter)
 * ========================================================================= */

void modbus_rtu_timing(uint32_t baud_rate, bool parity_en,
                       uint32_t *t15_us, uint32_t *t35_us)
{
    if (baud_rate == 0) {
        if (t15_us) *t15_us = 0;
        if (t35_us) *t35_us = 0;
        return;
    }

    uint32_t bits_per_char = parity_en ? 11 : 10;
    /* char_time_us = bits_per_char * 1e6 / baud_rate, with rounding */
    uint32_t char_time_us = (bits_per_char * 1000000UL + baud_rate / 2) / baud_rate;

    if (t15_us) {
        *t15_us = (3 * char_time_us + 1) / 2;  /* 1.5x = 3/2 */
    }
    if (t35_us) {
        *t35_us = (7 * char_time_us + 1) / 2;  /* 3.5x = 7/2 */
    }
}

/**
 * Estimate Modbus RTU effective data throughput.
 * L4: Channel capacity — accounts for frame overhead and silence guard.
 *
 * Frame: [Addr 1B][FC 1B][Data N B][CRC 2B] = N+4 bytes
 * Request + Response + 2 * t3.5 silence = total transaction time
 */
double modbus_throughput_estimate(uint32_t baud_rate, uint16_t avg_data_bytes, bool parity_en)
{
    if (baud_rate == 0 || avg_data_bytes == 0) return 0.0;

    uint32_t bits_per_char = parity_en ? 11U : 10U;
    uint32_t frame_bytes = 4U + (uint32_t)avg_data_bytes;
    double frame_time_s = (double)(frame_bytes * bits_per_char) / (double)baud_rate;
    double silence_s = (7.0 * (double)bits_per_char) / (double)baud_rate;

    /* Approximate: slave response = same size as request */
    double total_time_s = frame_time_s + silence_s + frame_time_s + silence_s;
    double data_bits = (double)(avg_data_bytes * 8);

    return data_bits / total_time_s;
}

/* =========================================================================
 * L5: Algorithms — PDU Construction, Parsing, Serialization
 * ========================================================================= */

void modbus_pdu_init(modbus_pdu_t *pdu)
{
    if (!pdu) return;
    pdu->function_code = 0;
    pdu->data_length = 0;
    memset(pdu->data, 0, sizeof(pdu->data));
}

int modbus_pdu_build_request(modbus_pdu_t *pdu, uint8_t func_code,
                             const uint8_t *data, uint16_t data_len)
{
    if (!pdu) return -1;
    if (func_code & 0x80) return -1;  /* MSB must be clear for requests */
    if (func_code < 0x01 || func_code > 0x2B) return -1;
    if (data_len > MODBUS_PDU_MAX_SIZE - 1) return -1;
    if (data_len > 0 && !data) return -1;

    pdu->function_code = func_code;
    pdu->data_length = data_len;
    if (data_len > 0 && data) {
        memcpy(pdu->data, data, data_len);
    }
    return 0;
}

int modbus_pdu_parse(const uint8_t *raw_bytes, size_t length, modbus_pdu_t *pdu)
{
    if (!raw_bytes || !pdu || length == 0) return -1;
    modbus_pdu_init(pdu);

    uint8_t fc = raw_bytes[0];
    if (fc & 0x80) {
        /* Exception response: MSB set + exception code */
        pdu->function_code = fc & 0x7F;
        if (length > 1) {
            pdu->data[0] = raw_bytes[1];
            pdu->data_length = 1;
        }
    } else {
        pdu->function_code = fc;
        size_t data_len = length - 1;
        if (data_len > MODBUS_PDU_MAX_SIZE - 1)
            data_len = MODBUS_PDU_MAX_SIZE - 1;
        if (data_len > 0) {
            memcpy(pdu->data, raw_bytes + 1, data_len);
            pdu->data_length = (uint16_t)data_len;
        }
    }
    return 0;
}

int modbus_pdu_build_exception(modbus_pdu_t *pdu, uint8_t func_code,
                               modbus_exception_code_t exc_code)
{
    if (!pdu || exc_code == MODBUS_EXC_NONE) return -1;
    if (func_code & 0x80) return -1;
    pdu->function_code = func_code | 0x80;
    pdu->data[0] = (uint8_t)exc_code;
    pdu->data_length = 1;
    return 0;
}

int modbus_pdu_serialize(const modbus_pdu_t *pdu, uint8_t *buffer, size_t bufsize)
{
    if (!pdu || !buffer) return -1;
    size_t total_len = (size_t)(1 + pdu->data_length);
    if (total_len > bufsize) return -1;
    buffer[0] = pdu->function_code;
    if (pdu->data_length > 0) {
        memcpy(buffer + 1, pdu->data, pdu->data_length);
    }
    return (int)total_len;
}

/* =========================================================================
 * L2: Address Space Model — Bounds Checking
 * ========================================================================= */

bool modbus_addr_valid(modbus_table_t table, uint16_t addr, uint16_t count,
                       uint16_t num_coils, uint16_t num_di,
                       uint16_t num_hr, uint16_t num_ir)
{
    if (count == 0) return false;
    if ((uint32_t)addr + (uint32_t)count > 0x10000UL) return false;  /* overflow */
    uint16_t end_addr = (uint16_t)(addr + count - 1);

    switch (table) {
    case MODBUS_TABLE_COILS:           return num_coils > 0 && end_addr < num_coils;
    case MODBUS_TABLE_DISCRETE_INPUTS: return num_di > 0 && end_addr < num_di;
    case MODBUS_TABLE_HOLDING_REGS:    return num_hr > 0 && end_addr < num_hr;
    case MODBUS_TABLE_INPUT_REGS:      return num_ir > 0 && end_addr < num_ir;
    default: return false;
    }
}

/* =========================================================================
 * L6: Canonical Problems — Function Code Handlers
 * ========================================================================= */

int modbus_read_holding_registers(modbus_slave_t *slave,
                                  uint16_t start_addr, uint16_t num_regs,
                                  uint16_t *values)
{
    if (!slave || !values) return MODBUS_EXC_SLAVE_DEVICE_FAILURE;
    if (num_regs < 1 || num_regs > MODBUS_MAX_READ_HOLDING_REGISTERS)
        return MODBUS_EXC_ILLEGAL_DATA_VALUE;
    if (!modbus_addr_valid(MODBUS_TABLE_HOLDING_REGS, start_addr, num_regs,
                           slave->num_coils, slave->num_discrete_inputs,
                           slave->num_holding_regs, slave->num_input_regs))
        return MODBUS_EXC_ILLEGAL_DATA_ADDRESS;

    for (uint16_t i = 0; i < num_regs; i++)
        values[i] = slave->holding_regs[start_addr + i];
    slave->slave_message_count++;
    return 0;
}

int modbus_write_single_coil(modbus_slave_t *slave, uint16_t addr, bool value)
{
    if (!slave) return MODBUS_EXC_SLAVE_DEVICE_FAILURE;
    if (!modbus_addr_valid(MODBUS_TABLE_COILS, addr, 1,
                           slave->num_coils, slave->num_discrete_inputs,
                           slave->num_holding_regs, slave->num_input_regs))
        return MODBUS_EXC_ILLEGAL_DATA_ADDRESS;
    slave->coils[addr] = value;
    slave->slave_message_count++;
    return 0;
}

int modbus_write_multiple_registers(modbus_slave_t *slave,
                                    uint16_t start_addr, uint16_t num_regs,
                                    const uint16_t *values)
{
    if (!slave || !values) return MODBUS_EXC_SLAVE_DEVICE_FAILURE;
    if (num_regs < 1 || num_regs > MODBUS_MAX_WRITE_MULTIPLE_REGISTERS)
        return MODBUS_EXC_ILLEGAL_DATA_VALUE;
    if (!modbus_addr_valid(MODBUS_TABLE_HOLDING_REGS, start_addr, num_regs,
                           slave->num_coils, slave->num_discrete_inputs,
                           slave->num_holding_regs, slave->num_input_regs))
        return MODBUS_EXC_ILLEGAL_DATA_ADDRESS;

    for (uint16_t i = 0; i < num_regs; i++)
        slave->holding_regs[start_addr + i] = values[i];
    slave->slave_message_count++;
    return 0;
}

int modbus_write_single_register(modbus_slave_t *slave, uint16_t addr, uint16_t value)
{
    if (!slave) return MODBUS_EXC_SLAVE_DEVICE_FAILURE;
    if (!modbus_addr_valid(MODBUS_TABLE_HOLDING_REGS, addr, 1,
                           slave->num_coils, slave->num_discrete_inputs,
                           slave->num_holding_regs, slave->num_input_regs))
        return MODBUS_EXC_ILLEGAL_DATA_ADDRESS;
    slave->holding_regs[addr] = value;
    slave->slave_message_count++;
    return 0;
}

int modbus_read_coils(const modbus_slave_t *slave,
                      uint16_t start_addr, uint16_t num_coils,
                      bool *values)
{
    if (!slave || !values) return MODBUS_EXC_SLAVE_DEVICE_FAILURE;
    if (num_coils < 1 || num_coils > MODBUS_MAX_READ_COILS)
        return MODBUS_EXC_ILLEGAL_DATA_VALUE;
    if (!modbus_addr_valid(MODBUS_TABLE_COILS, start_addr, num_coils,
                           slave->num_coils, slave->num_discrete_inputs,
                           slave->num_holding_regs, slave->num_input_regs))
        return MODBUS_EXC_ILLEGAL_DATA_ADDRESS;

    for (uint16_t i = 0; i < num_coils; i++)
        values[i] = slave->coils[start_addr + i];
    return 0;
}

/**
 * Mask Write Register (FC 0x16) — Atomic read-modify-write.
 * L6 Canonical Problem.
 * Operation: reg = (reg & and_mask) | (or_mask & ~and_mask)
 * The AND mask clears selected bits; the OR mask sets selected bits.
 * This provides atomic bit manipulation without a separate read-modify-write cycle.
 */
int modbus_mask_write_register(modbus_slave_t *slave, uint16_t addr,
                               uint16_t and_mask, uint16_t or_mask)
{
    if (!slave) return MODBUS_EXC_SLAVE_DEVICE_FAILURE;
    if (!modbus_addr_valid(MODBUS_TABLE_HOLDING_REGS, addr, 1,
                           slave->num_coils, slave->num_discrete_inputs,
                           slave->num_holding_regs, slave->num_input_regs))
        return MODBUS_EXC_ILLEGAL_DATA_ADDRESS;

    uint16_t current = slave->holding_regs[addr];
    slave->holding_regs[addr] = (current & and_mask) | (or_mask & ~and_mask);
    slave->slave_message_count++;
    return 0;
}

/* =========================================================================
 * L6: Canonical Problems — Main Request Processor
 *
 * This function implements the complete Modbus request dispatch:
 * parse → validate → dispatch → assemble response.
 * ========================================================================= */

int modbus_process_request(modbus_slave_t *slave,
                           const modbus_pdu_t *request,
                           modbus_pdu_t *response)
{
    if (!slave || !request || !response)
        return MODBUS_EXC_SLAVE_DEVICE_FAILURE;

    modbus_pdu_init(response);
    uint8_t fc = request->function_code;
    int result = 0;

    switch (fc) {
    case MODBUS_FC_READ_COILS: {
        if (request->data_length < 4) { result = MODBUS_EXC_ILLEGAL_DATA_VALUE; break; }
        uint16_t start_addr = (uint16_t)(((uint16_t)request->data[0] << 8) | request->data[1]);
        uint16_t num_items  = (uint16_t)(((uint16_t)request->data[2] << 8) | request->data[3]);

        bool coil_vals[MODBUS_MAX_READ_COILS];
        result = modbus_read_coils(slave, start_addr, num_items, coil_vals);
        if (result == 0) {
            uint16_t byte_count = (uint16_t)((num_items + 7) / 8);
            uint8_t resp_data[253];
            resp_data[0] = (uint8_t)byte_count;
            for (uint16_t i = 0; i < byte_count; i++) {
                uint8_t byte_val = 0;
                for (uint8_t b = 0; b < 8 && (i * 8 + b) < num_items; b++) {
                    if (coil_vals[i * 8 + b])
                        byte_val |= (uint8_t)(1 << b);
                }
                resp_data[1 + i] = byte_val;
            }
            modbus_pdu_build_request(response, fc, resp_data, (uint16_t)(1 + byte_count));
        }
        break;
    }

    case MODBUS_FC_READ_HOLDING_REGISTERS: {
        if (request->data_length < 4) { result = MODBUS_EXC_ILLEGAL_DATA_VALUE; break; }
        uint16_t start_addr = (uint16_t)(((uint16_t)request->data[0] << 8) | request->data[1]);
        uint16_t num_regs   = (uint16_t)(((uint16_t)request->data[2] << 8) | request->data[3]);

        uint16_t reg_vals[MODBUS_MAX_READ_HOLDING_REGISTERS];
        result = modbus_read_holding_registers(slave, start_addr, num_regs, reg_vals);
        if (result == 0) {
            uint8_t resp_data[253];
            uint8_t byte_count = (uint8_t)(num_regs * 2);
            resp_data[0] = byte_count;
            for (uint16_t i = 0; i < num_regs; i++) {
                resp_data[1 + i * 2]     = (uint8_t)(reg_vals[i] >> 8);
                resp_data[1 + i * 2 + 1] = (uint8_t)(reg_vals[i] & 0xFF);
            }
            modbus_pdu_build_request(response, fc, resp_data, (uint16_t)(1 + byte_count));
        }
        break;
    }

    case MODBUS_FC_WRITE_SINGLE_COIL: {
        if (request->data_length < 4) { result = MODBUS_EXC_ILLEGAL_DATA_VALUE; break; }
        uint16_t addr  = (uint16_t)(((uint16_t)request->data[0] << 8) | request->data[1]);
        uint16_t value = (uint16_t)(((uint16_t)request->data[2] << 8) | request->data[3]);
        if (value != 0xFF00 && value != 0x0000) {
            result = MODBUS_EXC_ILLEGAL_DATA_VALUE; break;
        }
        result = modbus_write_single_coil(slave, addr, (value == 0xFF00));
        if (result == 0) modbus_pdu_build_request(response, fc, request->data, 4);
        break;
    }

    case MODBUS_FC_WRITE_SINGLE_REGISTER: {
        if (request->data_length < 4) { result = MODBUS_EXC_ILLEGAL_DATA_VALUE; break; }
        uint16_t addr  = (uint16_t)(((uint16_t)request->data[0] << 8) | request->data[1]);
        uint16_t value = (uint16_t)(((uint16_t)request->data[2] << 8) | request->data[3]);
        result = modbus_write_single_register(slave, addr, value);
        if (result == 0) modbus_pdu_build_request(response, fc, request->data, 4);
        break;
    }

    case MODBUS_FC_WRITE_MULTIPLE_REGISTERS: {
        if (request->data_length < 5) { result = MODBUS_EXC_ILLEGAL_DATA_VALUE; break; }
        uint16_t start_addr = (uint16_t)(((uint16_t)request->data[0] << 8) | request->data[1]);
        uint16_t num_regs   = (uint16_t)(((uint16_t)request->data[2] << 8) | request->data[3]);
        uint8_t  byte_count = request->data[4];

        if (byte_count != num_regs * 2 || request->data_length < (uint16_t)(5 + byte_count)) {
            result = MODBUS_EXC_ILLEGAL_DATA_VALUE; break;
        }

        uint16_t reg_vals[MODBUS_MAX_WRITE_MULTIPLE_REGISTERS];
        for (uint16_t i = 0; i < num_regs && i < MODBUS_MAX_WRITE_MULTIPLE_REGISTERS; i++) {
            reg_vals[i] = (uint16_t)((request->data[5 + i * 2] << 8) | request->data[5 + i * 2 + 1]);
        }
        result = modbus_write_multiple_registers(slave, start_addr, num_regs, reg_vals);
        if (result == 0) modbus_pdu_build_request(response, fc, request->data, 4);
        break;
    }

    case MODBUS_FC_MASK_WRITE_REGISTER: {
        if (request->data_length < 6) { result = MODBUS_EXC_ILLEGAL_DATA_VALUE; break; }
        uint16_t addr      = (uint16_t)(((uint16_t)request->data[0] << 8) | request->data[1]);
        uint16_t and_mask  = (uint16_t)(((uint16_t)request->data[2] << 8) | request->data[3]);
        uint16_t or_mask   = (uint16_t)(((uint16_t)request->data[4] << 8) | request->data[5]);
        result = modbus_mask_write_register(slave, addr, and_mask, or_mask);
        if (result == 0) modbus_pdu_build_request(response, fc, request->data, 6);
        break;
    }

    case MODBUS_FC_REPORT_SLAVE_ID: {
        uint8_t resp_data[64];
        resp_data[0] = slave->slave_id_length + 1;
        if (slave->slave_id_length > 0 && slave->slave_id_length <= 32)
            memcpy(resp_data + 1, slave->slave_id_data, slave->slave_id_length);
        resp_data[slave->slave_id_length + 1] = slave->run_indicator ? 0xFF : 0x00;
        modbus_pdu_build_request(response, fc, resp_data,
                                 (uint16_t)(slave->slave_id_length + 2));
        break;
    }

    default:
        result = MODBUS_EXC_ILLEGAL_FUNCTION;
        break;
    }

    if (result != 0) {
        modbus_pdu_build_exception(response, fc, (modbus_exception_code_t)result);
        slave->bus_exception_count++;
        return result;
    }
    return 0;
}

/* =========================================================================
 * L7: Applications — Temperature Sensor Device Profile
 *
 * Simulates a Modbus-compatible industrial temperature sensor
 * (e.g., Rosemount 248, Siemens SITRANS TH).
 *
 * Register 0x0000: Temperature in tenths of degree C (signed int16)
 * Register 0x0001: Status (bit0=fault, bit1=alarm)
 * Register 0x0002: Firmware version BCD (e.g., 0x0103 = v1.03)
 * ========================================================================= */

void modbus_sensor_profile_temperature(modbus_slave_t *slave,
                                       double temperature_c,
                                       bool fault, bool alarm)
{
    if (!slave || slave->num_holding_regs < 3) return;

    /* Temperature in tenths of degrees C, clamped to int16 range */
    int16_t temp_deci_c;
    if (temperature_c > 3276.7) temp_deci_c = 32767;
    else if (temperature_c < -3276.8) temp_deci_c = -32768;
    else temp_deci_c = (int16_t)(temperature_c * 10.0);
    slave->holding_regs[0] = (uint16_t)temp_deci_c;

    /* Status register */
    uint16_t status = 0;
    if (fault) status |= (1U << 0);
    if (alarm) status |= (1U << 1);
    slave->holding_regs[1] = status;

    /* Firmware version v1.03 */
    slave->holding_regs[2] = 0x0103;
}

/* =========================================================================
 * L2: Slave Context Management
 * ========================================================================= */

int modbus_slave_init(modbus_slave_t *slave, uint8_t id,
                      uint16_t n_coils, uint16_t n_di,
                      uint16_t n_hr, uint16_t n_ir)
{
    if (!slave || id > MODBUS_MAX_ADDR) return -1;
    memset(slave, 0, sizeof(modbus_slave_t));

    slave->slave_id = id;
    slave->state = MODBUS_STATE_IDLE;
    slave->run_indicator = true;
    slave->response_timeout_ms = 1000;
    slave->retry_count = 3;

    /* Allocate each non-zero table */
    if (n_coils > 0) {
        slave->coils = (bool *)calloc(n_coils, sizeof(bool));
        if (!slave->coils) goto alloc_fail;
        slave->num_coils = n_coils;
    }
    if (n_di > 0) {
        slave->discrete_inputs = (bool *)calloc(n_di, sizeof(bool));
        if (!slave->discrete_inputs) goto alloc_fail;
        slave->num_discrete_inputs = n_di;
    }
    if (n_hr > 0) {
        slave->holding_regs = (uint16_t *)calloc(n_hr, sizeof(uint16_t));
        if (!slave->holding_regs) goto alloc_fail;
        slave->num_holding_regs = n_hr;
    }
    if (n_ir > 0) {
        slave->input_regs = (uint16_t *)calloc(n_ir, sizeof(uint16_t));
        if (!slave->input_regs) goto alloc_fail;
        slave->num_input_regs = n_ir;
    }

    slave->slave_id_data[0] = 0x01;  /* Device type: general purpose */
    slave->slave_id_length = 1;
    return 0;

alloc_fail:
    modbus_slave_deinit(slave);
    return -1;
}

void modbus_slave_deinit(modbus_slave_t *slave)
{
    if (!slave) return;
    free(slave->coils);          slave->coils = NULL;
    free(slave->discrete_inputs); slave->discrete_inputs = NULL;
    free(slave->holding_regs);    slave->holding_regs = NULL;
    free(slave->input_regs);      slave->input_regs = NULL;
    slave->num_coils = 0;
    slave->num_discrete_inputs = 0;
    slave->num_holding_regs = 0;
    slave->num_input_regs = 0;
}

void modbus_slave_reset_counters(modbus_slave_t *slave)
{
    if (!slave) return;
    slave->bus_message_count = 0;
    slave->bus_comm_error = 0;
    slave->bus_exception_count = 0;
    slave->slave_message_count = 0;
    slave->slave_no_response = 0;
    slave->slave_nak_count = 0;
    slave->slave_busy_count = 0;
    slave->char_overrun_count = 0;
}

/* =========================================================================
 * L2: Human-Readable Name Mappings
 * ========================================================================= */

const char *modbus_fc_name(uint8_t function_code)
{
    switch (function_code) {
    case MODBUS_FC_READ_COILS:                    return "Read Coils (0x01)";
    case MODBUS_FC_READ_DISCRETE_INPUTS:          return "Read Discrete Inputs (0x02)";
    case MODBUS_FC_READ_HOLDING_REGISTERS:        return "Read Holding Registers (0x03)";
    case MODBUS_FC_READ_INPUT_REGISTERS:          return "Read Input Registers (0x04)";
    case MODBUS_FC_WRITE_SINGLE_COIL:             return "Write Single Coil (0x05)";
    case MODBUS_FC_WRITE_SINGLE_REGISTER:         return "Write Single Register (0x06)";
    case MODBUS_FC_READ_EXCEPTION_STATUS:         return "Read Exception Status (0x07)";
    case MODBUS_FC_DIAGNOSTICS:                   return "Diagnostics (0x08)";
    case MODBUS_FC_GET_COMM_EVENT_COUNTER:        return "Get Comm Event Counter (0x0B)";
    case MODBUS_FC_GET_COMM_EVENT_LOG:            return "Get Comm Event Log (0x0C)";
    case MODBUS_FC_WRITE_MULTIPLE_COILS:          return "Write Multiple Coils (0x0F)";
    case MODBUS_FC_WRITE_MULTIPLE_REGISTERS:      return "Write Multiple Registers (0x10)";
    case MODBUS_FC_REPORT_SLAVE_ID:               return "Report Slave ID (0x11)";
    case MODBUS_FC_READ_FILE_RECORD:              return "Read File Record (0x14)";
    case MODBUS_FC_WRITE_FILE_RECORD:             return "Write File Record (0x15)";
    case MODBUS_FC_MASK_WRITE_REGISTER:           return "Mask Write Register (0x16)";
    case MODBUS_FC_READ_WRITE_MULTIPLE_REGISTERS: return "Read/Write Multiple Registers (0x17)";
    case MODBUS_FC_READ_FIFO_QUEUE:               return "Read FIFO Queue (0x18)";
    case MODBUS_FC_ENCAPSULATED_INTERFACE:        return "Encapsulated Interface (0x2B)";
    default:                                       return "Unknown Function Code";
    }
}

const char *modbus_exc_name(uint8_t exception_code)
{
    switch (exception_code) {
    case MODBUS_EXC_NONE:                     return "No Exception";
    case MODBUS_EXC_ILLEGAL_FUNCTION:         return "Illegal Function";
    case MODBUS_EXC_ILLEGAL_DATA_ADDRESS:     return "Illegal Data Address";
    case MODBUS_EXC_ILLEGAL_DATA_VALUE:       return "Illegal Data Value";
    case MODBUS_EXC_SLAVE_DEVICE_FAILURE:     return "Slave Device Failure";
    case MODBUS_EXC_ACKNOWLEDGE:              return "Acknowledge";
    case MODBUS_EXC_SLAVE_DEVICE_BUSY:        return "Slave Device Busy";
    case MODBUS_EXC_NEGATIVE_ACKNOWLEDGE:     return "Negative Acknowledge";
    case MODBUS_EXC_MEMORY_PARITY_ERROR:      return "Memory Parity Error";
    case MODBUS_EXC_GATEWAY_PATH_UNAVAILABLE: return "Gateway Path Unavailable";
    case MODBUS_EXC_GATEWAY_TARGET_FAILED:    return "Gateway Target Failed";
    default:                                   return "Unknown Exception";
    }
}
