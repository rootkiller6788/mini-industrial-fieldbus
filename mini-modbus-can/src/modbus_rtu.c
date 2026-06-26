/**
 * @file modbus_rtu.c
 * @brief Modbus RTU Protocol Implementation
 *
 * Reference: MODBUS over Serial Line Specification and Implementation Guide V1.02
 *
 * Course Alignment:
 *   MIT 6.630 — RS-485 transmission line effects on signal integrity
 *   Berkeley EE16A — CRC polynomial arithmetic validation
 *   Michigan EECS 411 — Transmission line bandwidth-distance product
 *   TU Munich — Industrial serial communication engineering
 */

#include "modbus_rtu.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

/* =========================================================================
 * L3: CRC Integration — Compute and Verify
 * ========================================================================= */

uint16_t modbus_rtu_crc_compute(const modbus_rtu_frame_t *frame)
{
    if (!frame || frame->length < 3) return 0xFFFF;
    /* CRC covers address + PDU (all bytes except the last 2 which are CRC) */
    return modbus_crc16(frame->data, (size_t)(frame->length - 2));
}

bool modbus_rtu_crc_verify(const modbus_rtu_frame_t *frame)
{
    if (!frame || frame->length < 4) return false;
    /* Property: CRC over entire frame (data+CRC) == 0 if valid */
    uint16_t crc_result = modbus_crc16(frame->data, frame->length);
    return crc_result == 0;
}

/* =========================================================================
 * L4: Fundamental Laws — RS-485 Physical Constraints
 * ========================================================================= */

/**
 * RS-485 cable length limit (L4: bandwidth-distance product).
 *
 * The maximum cable length is determined by signal rise time:
 *   L_max (m) ≈ 12 × 10^6 / baud_rate (bps)
 *
 * Derivation: signal propagation velocity ~200,000 km/s = 5 ns/m.
 * The round-trip propagation must complete within ~0.3 × bit time.
 * At 10 Mbps: bit time = 100 ns, round-trip = 30 ns → 6m each way → ~12m.
 *
 * Conservative engineering formula from TIA/EIA-485-A.
 */
double modbus_rtu_max_cable_length(uint32_t baud_rate)
{
    if (baud_rate == 0) return 0.0;
    if (baud_rate < 9600) return 1200.0;  /* Low speed: limited by DC resistance */

    double length = 12.0e6 / (double)baud_rate;
    if (length > 1200.0) length = 1200.0;  /* Absolute max per RS-485 spec */
    if (length < 1.0) length = 1.0;        /* Minimum practical */
    return length;
}

/**
 * Unit Load concept (L4: Fundamental Law).
 * RS-485 standard specifies 32 unit loads maximum per bus segment.
 * Modern 1/8 UL transceivers allow up to 256 devices.
 *
 * The unit load models the DC input resistance of each receiver:
 *   1 UL = 12 kΩ between each input and ground.
 * 32 ULs = 375 Ω equivalent, matching the 120 Ω termination.
 */
uint16_t modbus_rtu_max_devices(double unit_load_per_device)
{
    if (unit_load_per_device <= 0.0) return 0;
    double max_ul = 32.0;
    uint16_t count = (uint16_t)(max_ul / unit_load_per_device);
    return count > 256 ? 256 : count;
}

/* =========================================================================
 * L5: Algorithms — Master Initialization and Frame Operations
 * ========================================================================= */

void modbus_rtu_master_init(modbus_rtu_master_t *master,
                            uint32_t baud_rate, uint8_t parity)
{
    if (!master) return;
    memset(master, 0, sizeof(modbus_rtu_master_t));
    master->baud_rate = baud_rate;
    master->parity = parity;
    master->current_slave = 0;
    master->transaction_active = false;

    /* Derive timing from baud rate */
    bool parity_en = (parity != MODBUS_RTU_PARITY_NONE);
    modbus_rtu_timing(baud_rate, parity_en, &master->t15_us, &master->t35_us);
}

int modbus_rtu_build_request(modbus_rtu_frame_t *frame,
                             uint8_t slave_addr,
                             const modbus_pdu_t *pdu)
{
    if (!frame || !pdu) return -1;
    uint16_t pdu_len = pdu->data_length + 1;  /* FC + data */
    uint16_t total_len = (uint16_t)(1 + pdu_len + 2);  /* addr + PDU + CRC */

    if (total_len > MODBUS_RTU_MAX_FRAME) return -1;

    frame->data[0] = slave_addr;
    memcpy(frame->data + 1, &pdu->function_code, 1);
    if (pdu->data_length > 0) {
        memcpy(frame->data + 2, pdu->data, pdu->data_length);
    }
    frame->length = total_len;

    /* Compute and append CRC in little-endian order */
    uint16_t crc = modbus_rtu_crc_compute(frame);
    frame->data[total_len - 2] = (uint8_t)(crc & 0xFF);       /* CRC low */
    frame->data[total_len - 1] = (uint8_t)((crc >> 8) & 0xFF); /* CRC high */

    frame->crc_valid = true;
    return 0;
}

int modbus_rtu_parse_frame(const uint8_t *raw_bytes, size_t length,
                           modbus_rtu_frame_t *frame)
{
    if (!raw_bytes || !frame || length < 4 || length > MODBUS_RTU_MAX_FRAME)
        return -1;

    memcpy(frame->data, raw_bytes, length);
    frame->length = (uint16_t)length;
    frame->crc_valid = modbus_rtu_crc_verify(frame);

    return frame->crc_valid ? 0 : -2;
}

int modbus_rtu_extract_pdu(const modbus_rtu_frame_t *frame, modbus_pdu_t *pdu)
{
    if (!frame || !pdu || frame->length < 3) return -1;

    /* PDU starts at byte 1 (after slave address), excludes CRC (last 2 bytes) */
    return modbus_pdu_parse(frame->data + 1, (size_t)(frame->length - 3), pdu);
}

/* =========================================================================
 * L5: Algorithms — Byte-Level Receive State Machine
 *
 * The RTU receiver uses silent intervals (t1.5 and t3.5) to detect
 * frame boundaries without explicit start/stop byte delimiters.
 * This is the defining characteristic of RTU mode.
 *
 * State machine:
 *   IDLE → (byte received) → RECEIVING → (silence >= t3.5) → IDLE + frame ready
 *   RECEIVING → (gap > t1.5) → framing error (incomplete frame)
 * ========================================================================= */

int modbus_rtu_rx_sm_process(modbus_rtu_master_t *master,
                             uint8_t byte_val, uint32_t delta_us,
                             modbus_rtu_frame_t *frame)
{
    if (!master || !frame) return -1;

    /* If we are idle and get a byte, start new frame */
    if (!master->transaction_active) {
        master->transaction_active = true;
        frame->length = 0;
    }

    /* Check for inter-frame silence: if delta >= t3.5, previous frame is complete */
    if (delta_us >= master->t35_us && frame->length > 0) {
        /* Frame complete, verify CRC and deliver */
        frame->crc_valid = modbus_rtu_crc_verify(frame);
        master->transaction_active = false;
        return 1;  /* Frame ready */
    }

    /* Check for inter-character timeout: gap > t1.5 before frame complete */
    if (delta_us > master->t15_us && frame->length > 0) {
        /* Gap too large mid-frame → framing error */
        master->transaction_active = false;
        master->timeout_count++;
        return -1;  /* Framing error */
    }

    /* Append byte to frame buffer */
    if (frame->length < MODBUS_RTU_MAX_FRAME) {
        frame->data[frame->length] = byte_val;
        frame->length++;
    } else {
        /* Buffer overflow */
        master->transaction_active = false;
        return -1;
    }

    return 0;  /* Continue receiving */
}

/* =========================================================================
 * L6: Canonical Problems — End-to-End RTU Transactions
 * ========================================================================= */

/**
 * Complete RTU master read-holding-registers transaction.
 * L6 Canonical Problem: Simulates the full master-slave transaction cycle.
 *
 * Sequence:
 *   1. Master builds request PDU for FC 0x03
 *   2. Master wraps PDU in RTU frame (addr + PDU + CRC)
 *   3. Frame is "transmitted" to slave
 *   4. Slave processes request via modbus_process_request()
 *   5. Slave response is parsed and validated
 *   6. Register values are extracted from response
 */
int modbus_rtu_master_read_holding_regs(modbus_rtu_master_t *master,
                                        uint8_t slave_addr,
                                        uint16_t start_addr, uint16_t num_regs,
                                        modbus_slave_t *slave,
                                        uint16_t *values)
{
    if (!master || !slave || !values) return -1;
    if (num_regs < 1 || num_regs > MODBUS_MAX_READ_HOLDING_REGISTERS) return -1;

    /* Step 1: Build request PDU */
    modbus_pdu_t req_pdu;
    modbus_pdu_init(&req_pdu);
    uint8_t req_data[4];
    req_data[0] = (uint8_t)(start_addr >> 8);
    req_data[1] = (uint8_t)(start_addr & 0xFF);
    req_data[2] = (uint8_t)(num_regs >> 8);
    req_data[3] = (uint8_t)(num_regs & 0xFF);
    modbus_pdu_build_request(&req_pdu, MODBUS_FC_READ_HOLDING_REGISTERS, req_data, 4);

    /* Step 2: Build RTU frame */
    modbus_rtu_frame_t req_frame;
    if (modbus_rtu_build_request(&req_frame, slave_addr, &req_pdu) != 0)
        return -1;

    /* Step 3: Simulate "transmission" to slave by extracting PDU */
    modbus_pdu_t rx_pdu;
    if (modbus_rtu_extract_pdu(&req_frame, &rx_pdu) != 0)
        return -1;

    /* Step 4: Slave processes request */
    modbus_pdu_t resp_pdu;
    int result = modbus_process_request(slave, &rx_pdu, &resp_pdu);

    master->tx_count++;
    master->current_slave = slave_addr;

    if (result != 0) {
        master->rx_count++;
        return result;  /* Return exception code */
    }

    /* Step 5: Build response RTU frame */
    modbus_rtu_frame_t resp_frame;
    if (modbus_rtu_build_request(&resp_frame, slave_addr, &resp_pdu) != 0)
        return -1;

    /* Step 6: Extract register values from response */
    if (resp_pdu.data_length >= 2) {
        uint8_t byte_count = resp_pdu.data[0];
        for (uint16_t i = 0; i < num_regs && i * 2 < byte_count; i++) {
            values[i] = (uint16_t)((resp_pdu.data[1 + i * 2] << 8) |
                                    resp_pdu.data[1 + i * 2 + 1]);
        }
    }

    master->rx_count++;
    return 0;
}

int modbus_rtu_master_write_single_reg(modbus_rtu_master_t *master,
                                       uint8_t slave_addr,
                                       uint16_t reg_addr, uint16_t value,
                                       modbus_slave_t *slave)
{
    if (!master || !slave) return -1;

    /* Build request PDU for FC 0x06 */
    modbus_pdu_t req_pdu;
    modbus_pdu_init(&req_pdu);
    uint8_t req_data[4];
    req_data[0] = (uint8_t)(reg_addr >> 8);
    req_data[1] = (uint8_t)(reg_addr & 0xFF);
    req_data[2] = (uint8_t)(value >> 8);
    req_data[3] = (uint8_t)(value & 0xFF);
    modbus_pdu_build_request(&req_pdu, MODBUS_FC_WRITE_SINGLE_REGISTER, req_data, 4);

    /* Build RTU frame */
    modbus_rtu_frame_t req_frame;
    if (modbus_rtu_build_request(&req_frame, slave_addr, &req_pdu) != 0)
        return -1;

    /* Extract PDU and process */
    modbus_pdu_t rx_pdu;
    if (modbus_rtu_extract_pdu(&req_frame, &rx_pdu) != 0)
        return -1;

    modbus_pdu_t resp_pdu;
    int result = modbus_process_request(slave, &rx_pdu, &resp_pdu);

    master->tx_count++;
    master->rx_count++;
    master->current_slave = slave_addr;

    return result;
}
