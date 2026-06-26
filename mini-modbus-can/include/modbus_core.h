/**
 * @file modbus_core.h
 * @brief Modbus Protocol Core Definitions and Data Structures
 *
 * Reference: MODBUS Application Protocol Specification V1.1b3
 * Reference: MODBUS over Serial Line Specification and Implementation Guide V1.02
 *
 * Knowledge Coverage:
 *   L1 Definitions: Function codes, exception codes, frame structure, data model
 *   L2 Core Concepts: Master-Slave protocol model, addressing model, state machine
 *   L3 Math Structures: CRC-16 (polynomial 0x8005 / 0xA001 reflected)
 *   L4 Fundamental Laws: Serial throughput, frame timing constraints
 *   L5 Algorithms: PDU construction/parsing, CRC computation
 *   L6 Canonical Problems: Read/Write coils/registers, exception handling
 */

#ifndef MODBUS_CORE_H
#define MODBUS_CORE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* =========================================================================
 * L1: Definitions — Data Model
 * The Modbus data model defines four primary tables accessible by the master.
 * This is the fundamental abstraction that makes Modbus device-independent.
 * ========================================================================= */

/** Modbus data model: four primary tables as per Modbus specification §4.3 */
typedef enum {
    MODBUS_TABLE_COILS            = 0,
    MODBUS_TABLE_DISCRETE_INPUTS  = 1,
    MODBUS_TABLE_HOLDING_REGS     = 2,
    MODBUS_TABLE_INPUT_REGS       = 3
} modbus_table_t;

/* =========================================================================
 * L1: Definitions — Function Codes (complete enumeration, §6)
 * Bit 7 (0x80) set in response indicates an exception.
 * ========================================================================= */

typedef enum {
    MODBUS_FC_READ_COILS                    = 0x01,
    MODBUS_FC_READ_DISCRETE_INPUTS          = 0x02,
    MODBUS_FC_READ_HOLDING_REGISTERS        = 0x03,
    MODBUS_FC_READ_INPUT_REGISTERS          = 0x04,
    MODBUS_FC_WRITE_SINGLE_COIL             = 0x05,
    MODBUS_FC_WRITE_SINGLE_REGISTER         = 0x06,
    MODBUS_FC_READ_EXCEPTION_STATUS         = 0x07,
    MODBUS_FC_DIAGNOSTICS                   = 0x08,
    MODBUS_FC_GET_COMM_EVENT_COUNTER        = 0x0B,
    MODBUS_FC_GET_COMM_EVENT_LOG            = 0x0C,
    MODBUS_FC_WRITE_MULTIPLE_COILS          = 0x0F,
    MODBUS_FC_WRITE_MULTIPLE_REGISTERS      = 0x10,
    MODBUS_FC_REPORT_SLAVE_ID               = 0x11,
    MODBUS_FC_READ_FILE_RECORD              = 0x14,
    MODBUS_FC_WRITE_FILE_RECORD             = 0x15,
    MODBUS_FC_MASK_WRITE_REGISTER           = 0x16,
    MODBUS_FC_READ_WRITE_MULTIPLE_REGISTERS = 0x17,
    MODBUS_FC_READ_FIFO_QUEUE               = 0x18,
    MODBUS_FC_ENCAPSULATED_INTERFACE        = 0x2B
} modbus_function_code_t;

/* =========================================================================
 * L1: Definitions — Exception Codes (complete enumeration, §7)
 * ========================================================================= */

typedef enum {
    MODBUS_EXC_NONE                     = 0x00,
    MODBUS_EXC_ILLEGAL_FUNCTION         = 0x01,
    MODBUS_EXC_ILLEGAL_DATA_ADDRESS     = 0x02,
    MODBUS_EXC_ILLEGAL_DATA_VALUE       = 0x03,
    MODBUS_EXC_SLAVE_DEVICE_FAILURE     = 0x04,
    MODBUS_EXC_ACKNOWLEDGE              = 0x05,
    MODBUS_EXC_SLAVE_DEVICE_BUSY        = 0x06,
    MODBUS_EXC_NEGATIVE_ACKNOWLEDGE     = 0x07,
    MODBUS_EXC_MEMORY_PARITY_ERROR      = 0x08,
    MODBUS_EXC_GATEWAY_PATH_UNAVAILABLE = 0x0A,
    MODBUS_EXC_GATEWAY_TARGET_FAILED    = 0x0B
} modbus_exception_code_t;

/* =========================================================================
 * L1: Definitions — Diagnostic Sub-Functions (FC 0x08)
 * ========================================================================= */

typedef enum {
    MODBUS_DIAG_RETURN_QUERY_DATA       = 0x0000,
    MODBUS_DIAG_RESTART_COMM_OPTION     = 0x0001,
    MODBUS_DIAG_RETURN_DIAG_REGISTER    = 0x0002,
    MODBUS_DIAG_CHANGE_ASCII_INPUT_DEL  = 0x0003,
    MODBUS_DIAG_FORCE_LISTEN_ONLY       = 0x0004,
    MODBUS_DIAG_CLEAR_COUNTERS          = 0x000A,
    MODBUS_DIAG_RETURN_BUS_MSG_COUNT    = 0x000B,
    MODBUS_DIAG_RETURN_BUS_CRC_ERR      = 0x000C,
    MODBUS_DIAG_RETURN_BUS_EXC_COUNT    = 0x000D,
    MODBUS_DIAG_RETURN_SLAVE_MSG_COUNT  = 0x000E,
    MODBUS_DIAG_RETURN_SLAVE_NO_RESP    = 0x000F,
    MODBUS_DIAG_RETURN_SLAVE_NAK        = 0x0010,
    MODBUS_DIAG_RETURN_SLAVE_BUSY       = 0x0011,
    MODBUS_DIAG_RETURN_BUS_CHAR_OVERRUN = 0x0012
} modbus_diag_subfunc_t;

/* =========================================================================
 * L1: Definitions — PDU and ADU Structures
 * ========================================================================= */

#define MODBUS_PDU_MAX_SIZE    253
#define MODBUS_ADU_MAX_SIZE    256
#define MODBUS_BROADCAST_ADDR  0
#define MODBUS_MIN_ADDR        1
#define MODBUS_MAX_ADDR        247
#define MODBUS_TCP_PORT        502

/** Modbus Protocol Data Unit — transport-independent message core */
typedef struct {
    uint8_t  function_code;
    uint8_t  data[MODBUS_PDU_MAX_SIZE - 1];
    uint16_t data_length;
} modbus_pdu_t;

/** Modbus Application Data Unit — complete message with addressing */
typedef struct {
    uint8_t      slave_address;
    modbus_pdu_t pdu;
    bool         is_exception;
} modbus_adu_t;

/** MBAP Header for Modbus TCP (7 bytes per specification) */
typedef struct {
    uint16_t transaction_id;
    uint16_t protocol_id;
    uint16_t length;
    uint8_t  unit_id;
} modbus_mbap_header_t;

/* =========================================================================
 * L1: Definitions — Per-FC Item Limits
 * ========================================================================= */

#define MODBUS_MAX_READ_COILS              2000
#define MODBUS_MAX_READ_DISCRETE_INPUTS    2000
#define MODBUS_MAX_READ_HOLDING_REGISTERS  125
#define MODBUS_MAX_READ_INPUT_REGISTERS    125
#define MODBUS_MAX_WRITE_MULTIPLE_COILS    1968
#define MODBUS_MAX_WRITE_MULTIPLE_REGISTERS 123
#define MODBUS_MAX_READ_WRITE_REGISTERS_RD 125
#define MODBUS_MAX_READ_WRITE_REGISTERS_WR 121
#define MODBUS_MAX_FIFO_COUNT              32

/* =========================================================================
 * L2: Core Concepts — Slave State Machine and Context
 * ========================================================================= */

typedef enum {
    MODBUS_STATE_IDLE          = 0,
    MODBUS_STATE_RECEIVING     = 1,
    MODBUS_STATE_PROCESSING    = 2,
    MODBUS_STATE_FORMATTING    = 3,
    MODBUS_STATE_TRANSMITTING  = 4,
    MODBUS_STATE_ERROR         = 5
} modbus_state_t;

typedef struct {
    uint8_t  slave_id;
    uint8_t  state;
    bool     listen_only;

    bool     *coils;
    bool     *discrete_inputs;
    uint16_t *holding_regs;
    uint16_t *input_regs;

    uint16_t num_coils;
    uint16_t num_discrete_inputs;
    uint16_t num_holding_regs;
    uint16_t num_input_regs;

    uint32_t bus_message_count;
    uint32_t bus_comm_error;
    uint32_t bus_exception_count;
    uint32_t slave_message_count;
    uint32_t slave_no_response;
    uint32_t slave_nak_count;
    uint32_t slave_busy_count;
    uint32_t char_overrun_count;

    uint8_t  slave_id_data[32];
    uint8_t  slave_id_length;
    bool     run_indicator;

    uint32_t response_timeout_ms;
    uint8_t  retry_count;
} modbus_slave_t;

/* =========================================================================
 * L3: Mathematical Structures — CRC and LRC
 * ========================================================================= */

/**
 * @brief Compute Modbus CRC-16 (CRC-16-IBM, polynomial 0x8005)
 * L3: Mathematical structure — cyclic redundancy check
 *
 * Generator polynomial: G(x) = x^16 + x^15 + x^2 + 1
 * Reflected polynomial: 0xA001 (used in table-driven algorithm)
 * Initial value: 0xFFFF. Result transmitted LSB first in RTU frames.
 * Reference: ANSI CRC-16-IBM. Complexity: O(n).
 */
uint16_t modbus_crc16(const uint8_t *data, size_t length);

/**
 * @brief Compute LRC for Modbus ASCII
 * L3: LRC = -(sum of all bytes) mod 256 (two''s complement of byte sum)
 * Complexity: O(n).
 */
uint8_t modbus_lrc(const uint8_t *data, size_t length);

/* =========================================================================
 * L4: Fundamental Laws — Bus Timing and Throughput
 * ========================================================================= */

/**
 * @brief Calculate Modbus RTU inter-frame timing
 * L4: Shannon capacity applied to serial bus frame delimiting.
 *
 * t1.5: Inter-character timeout (gap > t1.5 = incomplete frame)
 * t3.5: Inter-frame timeout (silence >= t3.5 = frame boundary)
 *
 * @param baud_rate Serial baud rate
 * @param parity_en true if parity bit used
 * @param t15_us    Output: t1.5 in microseconds
 * @param t35_us    Output: t3.5 in microseconds
 */
void modbus_rtu_timing(uint32_t baud_rate, bool parity_en,
                       uint32_t *t15_us, uint32_t *t35_us);

/**
 * @brief Estimate Modbus RTU maximum throughput
 * L4: Channel capacity analysis — data bits / total frame time
 */
double modbus_throughput_estimate(uint32_t baud_rate, uint16_t avg_data_bytes, bool parity_en);

/* =========================================================================
 * L5: Algorithms — PDU Construction, Parsing, Serialization
 * ========================================================================= */

void modbus_pdu_init(modbus_pdu_t *pdu);

int modbus_pdu_build_request(modbus_pdu_t *pdu, uint8_t func_code,
                             const uint8_t *data, uint16_t data_len);

int modbus_pdu_parse(const uint8_t *raw_bytes, size_t length, modbus_pdu_t *pdu);

int modbus_pdu_build_exception(modbus_pdu_t *pdu, uint8_t func_code,
                               modbus_exception_code_t exc_code);

int modbus_pdu_serialize(const modbus_pdu_t *pdu, uint8_t *buffer, size_t bufsize);

/* =========================================================================
 * L6: Canonical Problems — Function Code Handlers
 * ========================================================================= */

int modbus_process_request(modbus_slave_t *slave,
                           const modbus_pdu_t *request,
                           modbus_pdu_t *response);

int modbus_read_holding_registers(modbus_slave_t *slave,
                                  uint16_t start_addr, uint16_t num_regs,
                                  uint16_t *values);

int modbus_write_single_coil(modbus_slave_t *slave, uint16_t addr, bool value);

int modbus_write_multiple_registers(modbus_slave_t *slave,
                                    uint16_t start_addr, uint16_t num_regs,
                                    const uint16_t *values);

int modbus_write_single_register(modbus_slave_t *slave, uint16_t addr, uint16_t value);

int modbus_read_coils(const modbus_slave_t *slave,
                      uint16_t start_addr, uint16_t num_coils,
                      bool *values);

int modbus_mask_write_register(modbus_slave_t *slave, uint16_t addr,
                               uint16_t and_mask, uint16_t or_mask);

/* =========================================================================
 * L7: Applications — Device Profiles
 * ========================================================================= */

void modbus_sensor_profile_temperature(modbus_slave_t *slave,
                                       double temperature_c,
                                       bool fault, bool alarm);

/* =========================================================================
 * L2: Utility Functions — Definition Mappings
 * ========================================================================= */

int modbus_slave_init(modbus_slave_t *slave, uint8_t id,
                      uint16_t n_coils, uint16_t n_di,
                      uint16_t n_hr, uint16_t n_ir);

void modbus_slave_deinit(modbus_slave_t *slave);

void modbus_slave_reset_counters(modbus_slave_t *slave);

const char *modbus_fc_name(uint8_t function_code);

const char *modbus_exc_name(uint8_t exception_code);

bool modbus_addr_valid(modbus_table_t table, uint16_t addr, uint16_t count,
                       uint16_t num_coils, uint16_t num_di,
                       uint16_t num_hr, uint16_t num_ir);

#endif /* MODBUS_CORE_H */
