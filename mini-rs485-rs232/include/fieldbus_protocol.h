/**
 * @file fieldbus_protocol.h
 * @brief Industrial fieldbus protocol layer (Modbus RTU/ASCII)
 *
 * Knowledge coverage: L1 protocol definitions, L2 master-slave concept,
 *   L3 CRC mathematics, L5 Modbus framing algorithm,
 *   L6 Modbus RTU master-slave problem, L7 industrial PLC application
 * Reference: Modbus Application Protocol V1.1b3; Modbus over Serial Line V1.02
 */

#ifndef FIELDBUS_PROTOCOL_H
#define FIELDBUS_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* L1 DEFINITIONS -- Modbus Constants */

#define MODBUS_BROADCAST_ADDRESS      0x00
#define MODBUS_MIN_ADDRESS            0x01
#define MODBUS_MAX_ADDRESS            0xF7
#define MODBUS_EXCEPTION_FLAG         0x80

/* Modbus Function Codes (L1: Standard definitions) */
#define MODBUS_FC_READ_COILS                0x01
#define MODBUS_FC_READ_DISCRETE_INPUTS      0x02
#define MODBUS_FC_READ_HOLDING_REGISTERS    0x03
#define MODBUS_FC_READ_INPUT_REGISTERS      0x04
#define MODBUS_FC_WRITE_SINGLE_COIL         0x05
#define MODBUS_FC_WRITE_SINGLE_REGISTER     0x06
#define MODBUS_FC_DIAGNOSTICS               0x08
#define MODBUS_FC_GET_COMM_EVENT_COUNTER    0x0B
#define MODBUS_FC_GET_COMM_EVENT_LOG        0x0C
#define MODBUS_FC_WRITE_MULTIPLE_COILS      0x0F
#define MODBUS_FC_WRITE_MULTIPLE_REGISTERS  0x10
#define MODBUS_FC_REPORT_SLAVE_ID           0x11
#define MODBUS_FC_READ_EXCEPTION_STATUS     0x07
#define MODBUS_FC_MASK_WRITE_REGISTER       0x16
#define MODBUS_FC_READ_WRITE_MULTIPLE_REGS  0x17
#define MODBUS_FC_READ_FIFO_QUEUE           0x18
#define MODBUS_FC_READ_DEVICE_IDENTIFICATION 0x2B

/* Modbus Exception Codes */
#define MODBUS_EXCEPTION_ILLEGAL_FUNCTION         0x01
#define MODBUS_EXCEPTION_ILLEGAL_DATA_ADDRESS     0x02
#define MODBUS_EXCEPTION_ILLEGAL_DATA_VALUE       0x03
#define MODBUS_EXCEPTION_SLAVE_DEVICE_FAILURE     0x04
#define MODBUS_EXCEPTION_ACKNOWLEDGE              0x05
#define MODBUS_EXCEPTION_SLAVE_DEVICE_BUSY        0x06
#define MODBUS_EXCEPTION_MEMORY_PARITY_ERROR      0x08
#define MODBUS_EXCEPTION_GATEWAY_PATH_UNAVAILABLE 0x0A
#define MODBUS_EXCEPTION_GATEWAY_TARGET_NO_RESP   0x0B

/* Modbus Frame Size Limits */
#define MODBUS_RTU_MAX_FRAME_SIZE      256
#define MODBUS_RTU_MIN_FRAME_SIZE      4
#define MODBUS_ASCII_MAX_FRAME_SIZE    513
#define MODBUS_PDU_MAX_SIZE            253

/* Modbus Timing (L1: 3.5 chars inter-frame at given baud) */
#define MODBUS_RTU_INTERFRAME_CHARS    3.5
#define MODBUS_RTU_INTERCHAR_CHARS     1.5
#define MODBUS_ASCII_FRAME_START       ':'
#define MODBUS_ASCII_FRAME_END_CR      '\r'
#define MODBUS_ASCII_FRAME_END_LF      '\n'

/* Modbus RTU CRC Polynomial: x^16 + x^15 + x^2 + 1 (0xA001 reversed) */
#define MODBUS_CRC_POLYNOMIAL          0xA001

/* Modbus Data Model Sizes */
#define MODBUS_MAX_COILS               65536
#define MODBUS_MAX_DISCRETE_INPUTS     65536
#define MODBUS_MAX_HOLDING_REGISTERS   65536
#define MODBUS_MAX_INPUT_REGISTERS     65536

/* Modbus default timeout values */
#define MODBUS_DEFAULT_RESPONSE_TIMEOUT_MS 1000
#define MODBUS_DEFAULT_TURNAROUND_DELAY_US 200
#define MODBUS_MAX_RETRIES             3

/* L1 Enumerations */

typedef enum {
    MODBUS_RTU,
    MODBUS_ASCII,
    MODBUS_TCP
} modbus_mode_t;

typedef enum {
    MODBUS_MASTER,
    MODBUS_SLAVE
} modbus_role_t;

typedef enum {
    MODBUS_COIL,
    MODBUS_DISCRETE_INPUT,
    MODBUS_HOLDING_REGISTER,
    MODBUS_INPUT_REGISTER
} modbus_data_type_t;

typedef enum {
    MODBUS_STATE_IDLE,
    MODBUS_STATE_WAITING_REPLY,
    MODBUS_STATE_PROCESSING,
    MODBUS_STATE_ERROR,
    MODBUS_STATE_TIMEOUT
} modbus_state_t;

/* L1 Data Structures */

/** Modbus Application Data Unit */
typedef struct {
    uint8_t  address;
    uint8_t  function_code;
    uint8_t  data[MODBUS_PDU_MAX_SIZE];
    uint16_t data_length;
    bool     is_exception;
    uint8_t  exception_code;
} modbus_adu_t;

/** Modbus RTU frame with timing and CRC */
typedef struct {
    uint8_t  address;
    uint8_t  function_code;
    uint8_t  data[MODBUS_RTU_MAX_FRAME_SIZE - 4];
    uint16_t data_length;
    uint16_t crc;
    bool     crc_valid;
    double   silence_before_ms;
    double   silence_after_ms;
} modbus_rtu_frame_t;

/** Modbus device configuration */
typedef struct {
    uint8_t        address;
    modbus_role_t  role;
    modbus_mode_t  mode;
    uint32_t       baud_rate;
    uint32_t       response_timeout_ms;
    uint32_t       turnaround_delay_us;
    modbus_state_t state;
    uint16_t       transaction_id;
    uint32_t       error_count;
    uint32_t       request_count;
    uint32_t       response_count;
    uint32_t       timeout_count;
} modbus_device_t;

/** Modbus data model (four data tables) */
typedef struct {
    bool     *coils;
    uint32_t  coil_count;
    bool     *discrete_inputs;
    uint32_t  discrete_input_count;
    uint16_t *holding_registers;
    uint32_t  holding_register_count;
    uint16_t *input_registers;
    uint32_t  input_register_count;
} modbus_memory_map_t;

/** Modbus master request description */
typedef struct {
    uint8_t     slave_address;
    uint8_t     function_code;
    uint16_t    start_address;
    uint16_t    quantity;
    uint8_t     data[MODBUS_PDU_MAX_SIZE];
    uint16_t    data_length;
} modbus_request_t;

/** Modbus slave response description */
typedef struct {
    uint8_t     slave_address;
    uint8_t     function_code;
    uint16_t    byte_count;
    uint8_t     data[MODBUS_PDU_MAX_SIZE];
    uint16_t    data_length;
    bool        is_exception;
    uint8_t     exception_code;
} modbus_response_t;

/** Modbus ASCII LRC (Longitudinal Redundancy Check) */
typedef struct {
    uint8_t  lrc_value;
    bool     lrc_valid;
    uint8_t  computed_sum;
} modbus_lrc_t;

/* L5/L6 API Declarations */

void modbus_device_init(modbus_device_t *dev, uint8_t addr, modbus_role_t role);
void modbus_memory_map_init(modbus_memory_map_t *map, uint32_t coil_count,
                             uint32_t discrete_count, uint32_t holding_count,
                             uint32_t input_count);
void modbus_memory_map_free(modbus_memory_map_t *map);
int  modbus_memory_read_coil(const modbus_memory_map_t *map, uint16_t addr,
                              bool *value_out);
int  modbus_memory_write_coil(modbus_memory_map_t *map, uint16_t addr,
                               bool value);
int  modbus_memory_read_register(const modbus_memory_map_t *map,
                                  modbus_data_type_t type, uint16_t addr,
                                  uint16_t *value_out);
int  modbus_memory_write_register(modbus_memory_map_t *map,
                                   modbus_data_type_t type, uint16_t addr,
                                   uint16_t value);
uint16_t modbus_crc16(const uint8_t *data, uint16_t length);
int  modbus_rtu_build_request(const modbus_request_t *req, uint8_t *buffer,
                               uint16_t buffer_size, uint16_t *frame_len_out);
int  modbus_rtu_parse_frame(const uint8_t *buffer, uint16_t length,
                             modbus_rtu_frame_t *frame_out);
int  modbus_ascii_build_request(const modbus_request_t *req, uint8_t *buffer,
                                 uint16_t buffer_size, uint16_t *frame_len_out);
uint8_t modbus_lrc_compute(const uint8_t *data, uint16_t length);
int  modbus_rtu_interframe_delay_us(uint32_t baud_rate, uint32_t *delay_us_out);
int  modbus_rtu_interchar_delay_us(uint32_t baud_rate, uint32_t *delay_us_out);
int  modbus_device_process_request(modbus_device_t *dev,
                                    const modbus_rtu_frame_t *request,
                                    const modbus_memory_map_t *map,
                                    modbus_response_t *response_out);
int  modbus_build_exception_response(uint8_t slave_addr, uint8_t function_code,
                                      uint8_t exception_code,
                                      uint8_t *buffer, uint16_t buf_size,
                                      uint16_t *frame_len_out);
const char *modbus_function_code_name(uint8_t function_code);
const char *modbus_exception_name(uint8_t exception_code);
bool modbus_function_is_read(uint8_t function_code);
bool modbus_function_is_write(uint8_t function_code);
int  modbus_validate_address_range(uint16_t start, uint16_t quantity,
                                    uint32_t max_allowed);
int  modbus_build_read_holding_regs(uint8_t slave_addr, uint16_t start_addr,
                                     uint16_t quantity, uint8_t *out_frame,
                                     uint16_t *out_len);
int  modbus_parse_read_holding_regs_response(const uint8_t *frame,
                                              uint16_t frame_len,
                                              modbus_response_t *resp_out);

#endif /* FIELDBUS_PROTOCOL_H */