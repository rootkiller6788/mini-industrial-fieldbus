#ifndef IE_PROTOCOL_H
#define IE_PROTOCOL_H
#include <stdint.h>
#include <stddef.h>
#include "ie_frame.h"

/* CIP (Common Industrial Protocol) service codes for EtherNet/IP */
typedef enum {
    CIP_GET_ATTRIBUTE_SINGLE=0x0E, CIP_SET_ATTRIBUTE_SINGLE=0x10,
    CIP_GET_ATTRIBUTE_ALL=0x01, CIP_SET_ATTRIBUTE_ALL=0x02,
    CIP_RESET=0x05, CIP_START=0x06, CIP_STOP=0x07,
    CIP_CREATE=0x08, CIP_DELETE=0x09, CIP_MULTIPLE_SERVICE=0x0A
} cip_service_code_t;

typedef enum {
    CIP_STATUS_SUCCESS=0x00, CIP_STATUS_CONNECTION_FAILURE=0x01,
    CIP_STATUS_RESOURCE_UNAVAILABLE=0x02, CIP_STATUS_INVALID_PARAMETER=0x03,
    CIP_STATUS_SERVICE_NOT_SUPPORTED=0x08, CIP_STATUS_INVALID_ATTRIBUTE=0x09,
    CIP_STATUS_CONNECTION_LOST=0x07, CIP_STATUS_OBJECT_STATE_CONFLICT=0x0C, CIP_STATUS_DEVICE_STATE_CONFLICT=0x10
} cip_status_t;

typedef enum {
    CIP_CLASS_IDENTITY=0x01, CIP_CLASS_MESSAGE_ROUTER=0x02,
    CIP_CLASS_ASSEMBLY=0x04, CIP_CLASS_CONNECTION=0x05,
    CIP_CLASS_AC_DRIVE=0x2A, CIP_CLASS_ANALOG_INPUT=0x0A,
    CIP_CLASS_DISCRETE_OUTPUT=0x09, CIP_CLASS_POSITION_SENSOR=0x23,
    CIP_CLASS_SAFETY=0x39
} cip_class_id_t;

typedef struct { uint16_t class_id; uint16_t instance_id; uint16_t attribute_id; uint8_t has_attribute; } cip_epath_t;

typedef struct {
    cip_service_code_t service; cip_epath_t path;
    uint8_t request_data[512]; uint16_t request_data_len;
} cip_request_t;

typedef struct {
    cip_status_t status; uint8_t response_data[512];
    uint16_t response_data_len; uint8_t extended_status[4];
} cip_response_t;

typedef enum { CIP_CONN_CLASS0=0, CIP_CONN_CLASS1=1, CIP_CONN_CLASS3=3 } cip_conn_class_t;

typedef struct {
    cip_conn_class_t conn_class; uint32_t o_to_t_rpi_us; uint32_t t_to_o_rpi_us;
    uint16_t o_to_t_size; uint16_t t_to_o_size;
    uint16_t o_to_t_inst; uint16_t t_to_o_inst; uint8_t connection_id[4];
} cip_conn_params_t;

/* Modbus TCP definitions */
typedef enum {
    MODBUS_FC_READ_COILS=0x01, MODBUS_FC_READ_DISCRETE_INPUTS=0x02,
    MODBUS_FC_READ_HOLDING_REGISTERS=0x03, MODBUS_FC_READ_INPUT_REGISTERS=0x04,
    MODBUS_FC_WRITE_SINGLE_COIL=0x05, MODBUS_FC_WRITE_SINGLE_REGISTER=0x06,
    MODBUS_FC_WRITE_MULTIPLE_COILS=0x0F, MODBUS_FC_WRITE_MULTIPLE_REGISTERS=0x10
} modbus_function_code_t;

typedef enum {
    MODBUS_EX_NONE=0, MODBUS_EX_ILLEGAL_FUNCTION=1, MODBUS_EX_ILLEGAL_DATA_ADDR=2,
    MODBUS_EX_ILLEGAL_DATA_VALUE=3, MODBUS_EX_SLAVE_DEVICE_FAIL=4,
    MODBUS_EX_SLAVE_DEVICE_BUSY=6, MODBUS_EX_GATEWAY_PATH_UNAVAIL=0x0A
} modbus_exception_t;

typedef struct { uint16_t transaction_id; uint16_t protocol_id; uint16_t length; uint8_t unit_id; } modbus_mbap_t;

typedef struct {
    modbus_mbap_t mbap; modbus_function_code_t function_code;
    uint8_t pdu_data[253]; uint16_t pdu_data_len;
} modbus_adu_t;

typedef struct {
    uint8_t coils[8192]; uint8_t discrete_inputs[8192];
    uint16_t holding_registers[8192]; uint16_t input_registers[8192];
} modbus_data_model_t;

/* PROFINET IO device model */
typedef enum {
    PNIO_STATE_POWER_ON=0, PNIO_STATE_WAIT_IP=1, PNIO_STATE_IP_OK=3,
    PNIO_STATE_AR=5, PNIO_STATE_CX=6, PNIO_STATE_ERROR=7
} pnio_device_state_t;

typedef enum { PNIO_AR_TYPE_IO=1, PNIO_AR_TYPE_SUPERVISOR=2, PNIO_AR_TYPE_ALARM=3 } pnio_ar_type_t;

typedef struct { uint16_t slot; uint16_t subslot; uint16_t index; uint8_t data[256]; uint16_t data_len; } pnio_record_t;

typedef struct {
    char vendor_name[64]; char device_name[64]; char device_type[32];
    uint16_t vendor_id; uint16_t device_id; char order_id[20];
    char hardware_rev[8]; char software_rev[8];
} pnio_im0_t;

typedef struct { uint16_t vendor_id; uint16_t device_id; char device_name[64]; } pnio_expected_device_t;

/* Industrial message types */
typedef enum {
    IE_MSG_EXPLICIT_REQ=0, IE_MSG_EXPLICIT_RESP=1,
    IE_MSG_IMPLICIT_IO=2, IE_MSG_ALARM=3, IE_MSG_HEARTBEAT=4
} ie_message_type_t;

typedef struct {
    ie_message_type_t type; uint32_t sequence_num; uint32_t connection_id;
    uint8_t data[1500]; uint16_t data_len;
} ie_industrial_message_t;

/* CIP connection management */
int cip_build_forward_open(const cip_conn_params_t *params, cip_request_t *req);
int cip_parse_forward_open_resp(const cip_response_t *resp, uint32_t *o_to_t_cid, uint32_t *t_to_o_cid);
int cip_send_explicit_message(const ie_mac_addr_t *server_mac, const cip_request_t *req, cip_response_t *resp);
int cip_encode_epath(const cip_epath_t *path, uint8_t *buf, size_t buf_size);

/* Modbus TCP framing */
int modbus_build_read_holding_regs(modbus_adu_t *adu, uint16_t trans_id, uint8_t unit_id, uint16_t start_addr, uint16_t count);
int modbus_build_write_multiple_regs(modbus_adu_t *adu, uint16_t trans_id, uint8_t unit_id, uint16_t start_addr, const uint16_t *values, uint16_t count);
int modbus_parse_read_regs_response(const modbus_adu_t *adu, uint16_t *values, uint16_t max_count);
modbus_exception_t modbus_check_exception(const modbus_adu_t *adu);
int modbus_serialize_adu(const modbus_adu_t *adu, uint8_t *buf, size_t buf_size);
int modbus_deserialize_adu(const uint8_t *buf, size_t buf_len, modbus_adu_t *adu);
void modbus_data_model_init(modbus_data_model_t *model);
uint16_t modbus_read_holding_register(const modbus_data_model_t *model, uint16_t address);
int modbus_write_holding_register(modbus_data_model_t *model, uint16_t address, uint16_t value);

#endif


/** CIP Connection Manager services for connection lifecycle.
 *  Forward Close tears down an established connection.
 *  Get Connection Owner queries the owner of a connection. */

/** Build a CIP Forward Close request to tear down a connection.
 *  @param connection_id  O->T connection ID to close
 *  @param req            Output CIP request
 *  @return 0 on success, -1 on error
 */
int cip_build_forward_close(uint32_t connection_id, cip_request_t *req);

/** Parse a CIP Forward Close response.
 *  @param resp  Response from target
 *  @return 0 if connection closed successfully, -1 on error
 */
int cip_parse_forward_close_resp(const cip_response_t *resp);

/** Build a CIP Get Attribute Single request.
 *  This is the most common CIP explicit message for reading device parameters.
 *  @param class_id    CIP class ID
 *  @param instance_id CIP instance ID
 *  @param attr_id     CIP attribute ID
 *  @param req         Output request
 *  @return 0 on success
 */
int cip_build_get_attribute_single(uint16_t class_id, uint16_t instance_id,
                                   uint16_t attr_id, cip_request_t *req);
