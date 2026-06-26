/**
 * @file fbg_protocol.h
 * @brief Protocol-Specific Definitions — Modbus, CANopen, PROFIBUS (L1/L2/L3)
 *
 * L1: Protocol data objects — coils, registers, PDO, SDO, object dictionary
 * L2: Service primitives — read, write, subscribe, event
 * L3: Finite state machines for each protocol layer
 *
 * Reference: IEC 61158, CiA 301, Modbus Application Protocol V1.1b3
 */

#ifndef FBG_PROTOCOL_H
#define FBG_PROTOCOL_H

#include "fbg_core.h"
#include "fbg_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Modbus Data Model (L1: IEC 61158)
 *===========================================================================*/

/** Modbus data tables — the core data model (L1 definition) */
typedef enum {
    MB_TABLE_COILS            = 0,  /**< Discrete outputs, read-write, 1-bit */
    MB_TABLE_DISCRETE_INPUTS  = 1,  /**< Discrete inputs, read-only, 1-bit */
    MB_TABLE_HOLDING_REGS     = 2,  /**< Holding registers, read-write, 16-bit */
    MB_TABLE_INPUT_REGS       = 3   /**< Input registers, read-only, 16-bit */
} modbus_table_t;

/** Address range for each Modbus data table (L1: address space) */
#define MB_MAX_COILS            65536
#define MB_MAX_DISCRETE_INPUTS  65536
#define MB_MAX_HOLDING_REGS     65536
#define MB_MAX_INPUT_REGS       65536

/** Modbus coil state (L1: boolean data point) */
typedef struct {
    uint16_t address;
    bool     value;
} modbus_coil_t;

/** Modbus register (L1: 16-bit data point, endianness-critical) */
typedef struct {
    uint16_t address;
    uint16_t value;
} modbus_register_t;

/** Modbus request descriptor (L2: service primitive) */
typedef struct {
    uint8_t         slave_addr;
    uint8_t         function_code;
    uint16_t        start_address;
    uint16_t        quantity;
    uint8_t         data[252];
    uint16_t        data_len;
} modbus_request_t;

/** Modbus response descriptor (L2: service response) */
typedef struct {
    uint8_t         slave_addr;
    uint8_t         function_code;
    uint8_t         byte_count;
    uint8_t         data[252];
    uint16_t        data_len;
    modbus_exception_t exception;
} modbus_response_t;

/*===========================================================================
 * CANopen Object Dictionary (L1: CiA 301)
 *===========================================================================*/

/** CANopen Object Dictionary — index ranges (L1: address space) */
#define CO_OD_COMMUNICATION     0x1000  /**< Communication profile area */
#define CO_OD_MANUFACTURER      0x2000  /**< Manufacturer-specific area */
#define CO_OD_DEVICE_PROFILE    0x6000  /**< Standardized device profile area */

/** CANopen SDO protocol (L2: service data object for configuration) */
typedef struct {
    uint16_t index;         /**< Object dictionary index */
    uint8_t  subindex;      /**< Object dictionary sub-index */
    uint32_t data;          /**< 32-bit data value */
    uint8_t  size;          /**< Data size in bytes (1, 2, or 4) */
    bool     is_upload;     /**< true=upload(read), false=download(write) */
    bool     is_expedited;  /**< Expedited transfer: data in CAN frame itself */
    bool     is_segmented;  /**< Segmented transfer for data > 4 bytes */
} canopen_sdo_t;

/** CANopen PDO mapping entry (L2: process data object) */
typedef struct {
    uint16_t index;         /**< Mapped object index */
    uint8_t  subindex;      /**< Mapped object sub-index */
    uint8_t  bit_length;    /**< Bit length of mapped object */
} canopen_pdo_mapping_t;

/** CANopen PDO configuration */
typedef struct {
    uint16_t               cob_id;     /**< COB-ID for this PDO */
    uint8_t                mapping_count; /**< Number of mapped objects (0-8) */
    canopen_pdo_mapping_t  mappings[8];
    uint8_t                data[8];    /**< PDO data buffer */
    uint8_t                data_len;
    bool                   is_tx;       /**< true=TPDO, false=RPDO */
    uint16_t               inhibit_time; /**< Minimum interval between PDOs (100us units) */
    uint16_t               event_timer;  /**< Event timer for asynchronous PDO (ms) */
} canopen_pdo_t;

/** CANopen NMT states (L3: finite state machine) */
typedef enum {
    CO_NMT_INITIALISING = 0,
    CO_NMT_PRE_OPERATIONAL = 1,
    CO_NMT_OPERATIONAL   = 2,
    CO_NMT_STOPPED       = 3
} canopen_nmt_state_t;

/** CANopen NMT commands */
typedef enum {
    CO_NMT_CMD_START_REMOTE    = 0x01,
    CO_NMT_CMD_STOP_REMOTE     = 0x02,
    CO_NMT_CMD_ENTER_PRE_OP    = 0x80,
    CO_NMT_CMD_RESET_NODE      = 0x81,
    CO_NMT_CMD_RESET_COMM      = 0x82
} canopen_nmt_cmd_t;

/*===========================================================================
 * PROFIBUS DP Service Access Points (L1: IEC 61158 Type 3)
 *===========================================================================*/

/** PROFIBUS DP SAPs (Service Access Points, L1: service layer addressing) */
typedef enum {
    PROFIBUS_SAP_DEFAULT      = 0x00,
    PROFIBUS_SAP_DATA_EXCHANGE= 0x36,  /**< Default SAP: cyclic data exchange (Data_Exchange) */
    PROFIBUS_SAP_RD_INPUT     = 0x38,  /**< Read Input Data SAP */
    PROFIBUS_SAP_RD_OUTPUT    = 0x39,  /**< Read Output Data SAP */
    PROFIBUS_SAP_DIAGNOSIS    = 0x3C,  /**< Diagnosis SAP (Slave_Diag) */
    PROFIBUS_SAP_SET_PRM      = 0x3D,  /**< Set Parameters SAP */
    PROFIBUS_SAP_CHK_CFG      = 0x3E,  /**< Check Configuration SAP */
    PROFIBUS_SAP_GET_CFG      = 0x3B,  /**< Get Configuration SAP */
    PROFIBUS_SAP_GLOBAL_CTRL  = 0x37,  /**< Global Control SAP */
    PROFIBUS_SAP_SET_SLAVE_ADD= 0x37   /**< Set Slave Address (optional) */
} profibus_sap_t;

/** PROFIBUS DP master state machine states (L3: FSM) */
typedef enum {
    PROFIBUS_MST_OFFLINE      = 0,
    PROFIBUS_MST_STOP         = 1,
    PROFIBUS_MST_CLEAR        = 2,
    PROFIBUS_MST_OPERATE      = 3
} profibus_mst_state_t;

/** PROFIBUS DP slave state machine states (L3: FSM) */
typedef enum {
    PROFIBUS_SLV_WAIT_PRM     = 0,
    PROFIBUS_SLV_WAIT_CFG     = 1,
    PROFIBUS_SLV_DATA_EXCH    = 2,
    PROFIBUS_SLV_NOT_READY    = 3
} profibus_slv_state_t;

/** PROFIBUS diagnostic data */
typedef struct {
    uint8_t  station_status_1;
    uint8_t  station_status_2;
    uint8_t  station_status_3;
    uint8_t  master_address;
    uint16_t ident_number;
    uint8_t  ext_diag_data[238];
    uint8_t  ext_diag_len;
} profibus_diag_t;

/*===========================================================================
 * Protocol Conversion Tables (L2: semantic mapping)
 *===========================================================================*/

/**
 * Modbus ↔ CANopen data type mapping (L2: protocol conversion semantics)
 *
 * Modbus Coil (1-bit)       → CANopen Digital Input/Output (0x6000/0x6200)
 * Modbus Holding Register    → CANopen Analog Input/Output (0x6401/0x6411)
 * Modbus Discrete Input      → CANopen Digital Input (0x6000)
 * Modbus Input Register      → CANopen Analog Input (0x6401)
 *
 * Modbus Function Code 0x03 → CANopen SDO Upload or mapped PDO
 * Modbus Function Code 0x06 → CANopen SDO Download (expedited)
 * Modbus Function Code 0x10 → CANopen SDO Download (block transfer)
 *
 * Modbus ↔ PROFIBUS DP mapping:
 * Modbus Coils               → PROFIBUS DP output/input data bytes (bit-packed)
 * Modbus Holding Registers    → PROFIBUS DP data exchange (byte-sequential)
 *
 * Endianness conversion (L2):
 *   Modbus RTU → Big-endian for multi-register values (word-swapped 32-bit)
 *   CANopen    → Little-endian (CAN byte order)
 *   PROFIBUS   → Big-endian (Motorola format)
 */

/** Protocol mapping rule — defines one conversion path */
typedef struct {
    uint8_t         mapping_id;
    fbg_bus_type_t  src_bus;
    fbg_bus_type_t  dst_bus;
    modbus_table_t  src_table;      /**< Modbus source table (if Modbus) */
    uint16_t        src_addr_start; /**< Source address range start */
    uint16_t        src_addr_end;   /**< Source address range end */
    uint16_t        dst_index;      /**< CANopen OD index / PROFIBUS slot */
    uint8_t         dst_subindex;   /**< CANopen OD sub-index */
    fbg_endian_t    byte_order;     /**< Byte order for multi-byte values */
    double          scale_factor;   /**< Linear scaling: dst = src * scale + offset */
    double          offset;
    bool            enabled;
} fbg_proto_mapping_t;

/*===========================================================================
 * Protocol Service API
 *===========================================================================*/

/** Validate Modbus request semantics (L2: protocol sanity checks). O(1) */
fbg_error_t fbg_modbus_validate_request(const modbus_request_t *req);

/** Build Modbus response from data. Writes to buffer, returns bytes written. */
uint16_t fbg_modbus_build_response(const modbus_request_t *req,
                                    const uint8_t *data, uint16_t data_len,
                                    uint8_t *buffer, uint16_t buf_len);

/** Build Modbus exception response. */
uint16_t fbg_modbus_build_exception(const modbus_request_t *req,
                                     modbus_exception_t ex,
                                     uint8_t *buffer, uint16_t buf_len);

/** Check if a PROFIBUS SAP is valid for the given master state. */
bool fbg_profibus_sap_valid(profibus_sap_t sap, profibus_mst_state_t state);

/** Get CANopen NMT next state given current state and command. */
canopen_nmt_state_t fbg_canopen_nmt_next(canopen_nmt_state_t current,
                                          canopen_nmt_cmd_t command);

/** Check if a CANopen NMT transition is valid. */
bool fbg_canopen_nmt_valid(canopen_nmt_state_t from, canopen_nmt_state_t to);

/** Get protocol mapping rule default settings for a bus pair. O(1) */
fbg_error_t fbg_proto_mapping_default(fbg_bus_type_t src, fbg_bus_type_t dst,
                                       fbg_proto_mapping_t *mapping);

/** Apply scaling to a value per mapping rule. Returns scaled value. */
uint32_t fbg_apply_scaling(uint32_t raw_val, double scale, double offset);

/** Convert endianness of a 16-bit value. O(1) */
uint16_t fbg_swap16(uint16_t val);

/** Convert endianness of a 32-bit value. O(1) */
uint32_t fbg_swap32(uint32_t val);

/** Read a 16-bit big-endian value from byte buffer. O(1) */
uint16_t fbg_read_be16(const uint8_t *buf);

/** Write a 16-bit big-endian value to byte buffer. O(1) */
void fbg_write_be16(uint8_t *buf, uint16_t val);

/** Read a 16-bit little-endian value from byte buffer. O(1) */
uint16_t fbg_read_le16(const uint8_t *buf);

/** Write a 16-bit little-endian value to byte buffer. O(1) */
void fbg_write_le16(uint8_t *buf, uint16_t val);

#ifdef __cplusplus
}
#endif

#endif /* FBG_PROTOCOL_H */
