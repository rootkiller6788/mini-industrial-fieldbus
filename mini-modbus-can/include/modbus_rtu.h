/**
 * @file modbus_rtu.h
 * @brief Modbus RTU (Remote Terminal Unit) Protocol Implementation
 *
 * Reference: MODBUS over Serial Line Specification and Implementation Guide V1.02
 *
 * RTU framing uses silent intervals to delimit frames:
 *   - Frame start: >= 3.5 character times of silence
 *   - Frame end: >= 3.5 character times of silence
 *   - Intra-frame gap must be < 1.5 character times
 *
 * RTU ADU format: [Slave Address (1B)] [PDU (N bytes)] [CRC-16 (2B)]
 *
 * Knowledge Coverage:
 *   L1: RTU frame format, baud rate definitions
 *   L2: Master-slave transaction model, broadcast handling
 *   L3: CRC-16 integration with framing
 *   L4: Baud rate vs. cable length tradeoffs (RS-485 electrical)
 *   L5: Frame transmit/receive state machine, CRC validation
 *   L6: End-to-end RTU master transaction
 */

#ifndef MODBUS_RTU_H
#define MODBUS_RTU_H

#include "modbus_core.h"
#include <stdint.h>
#include <stddef.h>

/* =========================================================================
 * L1: Definitions — RTU Frame Constants
 * ========================================================================= */

/** RTU ADU byte layout offsets */
#define MODBUS_RTU_ADDR_OFFSET    0
#define MODBUS_RTU_PDU_OFFSET     1
#define MODBUS_RTU_CRC_SIZE       2

/** Maximum RTU ADU size: 1 addr + 1 FC + 252 data + 2 CRC = 256 */
#define MODBUS_RTU_MAX_FRAME      (1 + MODBUS_PDU_MAX_SIZE + MODBUS_RTU_CRC_SIZE)

/** Standard Modbus RTU serial parameters */
typedef enum {
    MODBUS_RTU_BAUD_1200   = 1200,
    MODBUS_RTU_BAUD_2400   = 2400,
    MODBUS_RTU_BAUD_4800   = 4800,
    MODBUS_RTU_BAUD_9600   = 9600,
    MODBUS_RTU_BAUD_19200  = 19200,
    MODBUS_RTU_BAUD_38400  = 38400,
    MODBUS_RTU_BAUD_57600  = 57600,
    MODBUS_RTU_BAUD_115200 = 115200
} modbus_rtu_baud_t;

/** Serial parity options for Modbus RTU */
typedef enum {
    MODBUS_RTU_PARITY_NONE = 0,  /**< 8N1: 1 start + 8 data + 1 stop = 10 bits */
    MODBUS_RTU_PARITY_EVEN = 1,  /**< 8E1: 1 start + 8 data + 1 parity + 1 stop = 11 bits */
    MODBUS_RTU_PARITY_ODD  = 2   /**< 8O1: 1 start + 8 data + 1 parity + 1 stop = 11 bits */
} modbus_rtu_parity_t;

/* =========================================================================
 * L1: Definitions — RTU Frame Structure
 * ========================================================================= */

/**
 * @brief Raw RTU frame buffer
 * L1: The complete byte-stream representation of an RTU message.
 *
 * Frame layout (byte order):
 *   buf[0] = slave address (1-247 or 0 for broadcast)
 *   buf[1..N-2] = PDU (function code + data)
 *   buf[N-1] = CRC low byte
 *   buf[N] = CRC high byte
 */
typedef struct {
    uint8_t  data[MODBUS_RTU_MAX_FRAME];
    uint16_t length;    /**< Total frame length including address and CRC */
    bool     crc_valid;  /**< false if CRC check failed */
} modbus_rtu_frame_t;

/* =========================================================================
 * L2: Core Concepts — Master-Slave Transaction
 * ========================================================================= */

/**
 * @brief Modbus RTU Master context
 * L2: Manages master-side protocol state for serial transactions.
 *
 * The master initiates all transactions and waits for slave responses.
 * Only one transaction is active at a time (half-duplex RS-485).
 */
typedef struct {
    uint32_t baud_rate;
    uint8_t  parity;        /**< modbus_rtu_parity_t */
    uint8_t  current_slave; /**< Currently addressed slave (0 if idle) */
    bool     transaction_active; /**< True while waiting for slave response */

    /* Timing (L4: derived from baud rate) */
    uint32_t t15_us;  /**< t1.5 character timeout */
    uint32_t t35_us;  /**< t3.5 inter-frame timeout */

    /* Diagnostics */
    uint32_t tx_count;     /**< Frames transmitted */
    uint32_t rx_count;     /**< Frames received */
    uint32_t crc_errors;   /**< CRC mismatch count */
    uint32_t timeout_count;/**< Slave response timeout count */
} modbus_rtu_master_t;

/* =========================================================================
 * L3: Math Structures — CRC Integration
 * ========================================================================= */

/**
 * @brief Compute CRC-16 over an RTU frame buffer
 * L3: Mathematical structure — CRC is computed over address + PDU
 *
 * The CRC covers buf[0] through buf[length-3] (address + PDU).
 * The last 2 bytes (buf[length-2], buf[length-1]) are the CRC itself.
 *
 * @param frame  Frame with populated address and PDU
 * @return 16-bit CRC value
 */
uint16_t modbus_rtu_crc_compute(const modbus_rtu_frame_t *frame);

/**
 * @brief Verify CRC of a received RTU frame
 * L3: Recv CRC(bytes) == 0 is equivalent to computed CRC == 0.
 *
 * @param frame  Received frame
 * @return true if CRC is correct
 */
bool modbus_rtu_crc_verify(const modbus_rtu_frame_t *frame);

/* =========================================================================
 * L4: Fundamental Laws — RS-485 Physical Layer Constraints
 * ========================================================================= */

/**
 * @brief Maximum RS-485 cable length at given baud rate
 * L4: Fundamental Law — transmission line bandwidth-distance product
 *
 * RS-485 (TIA/EIA-485-A) cable length limits based on signal rise time:
 *   100 kbps → 1200m
 *   1 Mbps   → 120m
 *   10 Mbps  → 12m
 *
 * Conservative estimate: L_max (m) ≈ 12 × 10^6 / baud_rate (bps)
 * This derives from the Fourier bandwidth requirement: cable must pass
 * at minimum the fundamental frequency f = baud_rate / 2.
 *
 * @param baud_rate Baud rate in bps
 * @return Maximum recommended cable length in meters
 */
double modbus_rtu_max_cable_length(uint32_t baud_rate);

/**
 * @brief Estimate maximum number of devices on an RS-485 bus
 * L4: Unit load concept — standard RS-485 transceivers are 1 UL.
 *     Typical: 32 unit loads (1/8 UL chips allow 256 devices).
 *
 * @param unit_load_per_device UL rating of each transceiver
 * @return Max devices (32 UL total)
 */
uint16_t modbus_rtu_max_devices(double unit_load_per_device);

/* =========================================================================
 * L5: Algorithms — RTU Frame Construction and Parsing
 * ========================================================================= */

/**
 * @brief Initialize an RTU master context
 * L5: Algorithm — master initialization with derived timing
 */
void modbus_rtu_master_init(modbus_rtu_master_t *master,
                            uint32_t baud_rate, uint8_t parity);

/**
 * @brief Assemble an RTU request frame
 * L5: Algorithm — frame assembly
 *
 * Constructs a complete RTU frame: [Addr][PDU][CRC-low][CRC-high]
 *
 * @param frame        Output frame
 * @param slave_addr   Target slave address
 * @param pdu          Request PDU
 * @return 0 on success, -1 on error
 */
int modbus_rtu_build_request(modbus_rtu_frame_t *frame,
                             uint8_t slave_addr,
                             const modbus_pdu_t *pdu);

/**
 * @brief Parse a received byte stream into an RTU frame
 * L5: Algorithm — frame parsing with CRC validation
 *
 * @param raw_bytes  Received bytes
 * @param length     Number of bytes received
 * @param frame      Output parsed frame
 * @return 0 on success, -1 on format error, -2 on CRC error
 */
int modbus_rtu_parse_frame(const uint8_t *raw_bytes, size_t length,
                           modbus_rtu_frame_t *frame);

/**
 * @brief Extract PDU from an RTU frame
 * L5: Algorithm — PDU extraction
 *
 * @param frame  RTU frame
 * @param pdu    Output PDU
 * @return 0 on success
 */
int modbus_rtu_extract_pdu(const modbus_rtu_frame_t *frame, modbus_pdu_t *pdu);

/* =========================================================================
 * L5: Algorithms — Serial Transmission State Machine
 * ========================================================================= */

/**
 * @brief RTU receive state machine: process one incoming byte
 * L5: Algorithm — byte-level frame assembly with timing
 *
 * Manages the t1.5/t3.5 silent interval detection for frame delimiting.
 * Returns state: 0=receiving, 1=frame complete, -1=framing error.
 *
 * @param master    Master context
 * @param byte_val  Incoming byte
 * @param delta_us  Microseconds since previous byte
 * @param frame     Output: populated when frame is complete
 * @return 0=continue receiving, 1=frame ready, -1=framing error
 */
int modbus_rtu_rx_sm_process(modbus_rtu_master_t *master,
                             uint8_t byte_val, uint32_t delta_us,
                             modbus_rtu_frame_t *frame);

/* =========================================================================
 * L6: Canonical Problems — End-to-End RTU Master Transaction
 * ========================================================================= */

/**
 * @brief Perform a complete RTU master read-holding-registers transaction
 * L6: Canonical problem — the primary Modbus RTU use case
 *
 * Simulates: master builds request → sends → receives response → validates → extracts data
 *
 * @param master      Master context
 * @param slave_addr  Target slave address
 * @param start_addr  Starting register address
 * @param num_regs    Number of registers to read
 * @param slave       Slave context (for simulated processing)
 * @param values      Output register values
 * @return 0 on success, exception code or negative on comm error
 */
int modbus_rtu_master_read_holding_regs(modbus_rtu_master_t *master,
                                        uint8_t slave_addr,
                                        uint16_t start_addr, uint16_t num_regs,
                                        modbus_slave_t *slave,
                                        uint16_t *values);

/**
 * @brief Perform a complete RTU master write-single-register transaction
 * L6: Canonical problem — single register write
 */
int modbus_rtu_master_write_single_reg(modbus_rtu_master_t *master,
                                       uint8_t slave_addr,
                                       uint16_t reg_addr, uint16_t value,
                                       modbus_slave_t *slave);

#endif /* MODBUS_RTU_H */
