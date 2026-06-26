/**
 * @file fbg_frame.h
 * @brief Frame Format Definitions for Industrial Fieldbus Protocols (L1/L2)
 *
 * Defines the frame structures for major industrial protocols:
 *   - Modbus RTU/ASCII/TCP (IEC 61158)
 *   - CAN 2.0A/2.0B (ISO 11898)
 *   - PROFIBUS DP/PA (IEC 61158 Type 3)
 *   - EtherCAT datagram (IEC 61158 Type 12)
 *   - PROFINET IO frame
 *
 * L1: Frame format definitions (PDU structure, addressing fields, CRC placement)
 * L2: Frame parsing concepts (delimiter detection, length validation, CRC verification)
 *
 * Reference: Kurose & Ross, Computer Networking, Ch.5 — Link Layer
 */

#ifndef FBG_FRAME_H
#define FBG_FRAME_H

#include "fbg_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Modbus Frame Definitions (L1: IEC 61158)
 *===========================================================================*/

/** Modbus RTU frame: [Addr(1)] [FC(1)] [Data(0-252)] [CRC16 LE(2)]
 *  Minimum frame: 4 bytes (addr + FC + CRC)
 *  Maximum frame: 256 bytes (addr + FC + 252 data + CRC)
 *  Inter-frame gap: >= 3.5 character times */
#define MODBUS_RTU_MIN_FRAME    4
#define MODBUS_RTU_MAX_FRAME    256
#define MODBUS_RTU_ADDR_OFF     0
#define MODBUS_RTU_FC_OFF       1
#define MODBUS_RTU_DATA_OFF     2
#define MODBUS_RTU_CRC_LEN      2

/** Modbus TCP frame (MBAP header + PDU):
 *  MBAP: [TransactionID(2)] [ProtocolID(2)] [Length(2)] [UnitID(1)] = 7 bytes
 *  PDU:  [FC(1)] [Data(0-252)]
 *  Total max: 260 bytes */
#define MODBUS_TCP_MBAP_LEN     7
#define MODBUS_TCP_MAX_FRAME    260

/** Modbus function codes (L1: subset of commonly used codes) */
typedef enum {
    MB_FC_READ_COILS              = 0x01,
    MB_FC_READ_DISCRETE_INPUTS    = 0x02,
    MB_FC_READ_HOLDING_REGISTERS  = 0x03,
    MB_FC_READ_INPUT_REGISTERS    = 0x04,
    MB_FC_WRITE_SINGLE_COIL       = 0x05,
    MB_FC_WRITE_SINGLE_REGISTER   = 0x06,
    MB_FC_READ_EXCEPTION_STATUS   = 0x07,
    MB_FC_WRITE_MULTIPLE_COILS    = 0x0F,
    MB_FC_WRITE_MULTIPLE_REGISTERS= 0x10,
    MB_FC_REPORT_SLAVE_ID         = 0x11,
    MB_FC_READ_WRITE_MULTI_REGS   = 0x17,
    MB_FC_ERROR_MASK              = 0x80
} modbus_fc_t;

/** Modbus exception codes (L1: error responses) */
typedef enum {
    MB_EX_NONE              = 0x00,
    MB_EX_ILLEGAL_FUNCTION  = 0x01,
    MB_EX_ILLEGAL_DATA_ADDR = 0x02,
    MB_EX_ILLEGAL_DATA_VAL  = 0x03,
    MB_EX_SLAVE_DEVICE_FAIL = 0x04,
    MB_EX_ACKNOWLEDGE       = 0x05,
    MB_EX_SLAVE_BUSY        = 0x06,
    MB_EX_MEMORY_PARITY_ERR = 0x08,
    MB_EX_GATEWAY_PATH_UNAVAIL = 0x0A,
    MB_EX_GATEWAY_NO_RESP   = 0x0B
} modbus_exception_t;

/** Parsed Modbus RTU frame structure */
typedef struct {
    uint8_t         address;
    uint8_t         function_code;
    uint8_t         data[252];
    uint8_t         data_len;
    uint16_t        crc_received;
    uint16_t        crc_computed;
    bool            crc_valid;
    modbus_exception_t exception;
} modbus_rtu_frame_t;

/** Parsed Modbus TCP frame structure */
typedef struct {
    uint16_t        transaction_id;
    uint16_t        protocol_id;
    uint16_t        length;
    uint8_t         unit_id;
    uint8_t         function_code;
    uint8_t         data[252];
    uint8_t         data_len;
    modbus_exception_t exception;
} modbus_tcp_frame_t;

/*===========================================================================
 * CAN Frame Definitions (L1: ISO 11898)
 *===========================================================================*/

/** CAN 2.0A Standard Frame (11-bit ID): max 8 bytes data
 *  CAN 2.0B Extended Frame (29-bit ID): max 8 bytes data
 *  Bit stuffing: after 5 consecutive same bits, insert opposite bit
 *  Worst-case frame length: 135 bits (standard) / 160 bits (extended) */
#define CAN_MAX_DATA_LEN        8
#define CAN_STD_ID_MASK         0x7FF
#define CAN_EXT_ID_MASK         0x1FFFFFFF

/** CAN frame types */
typedef enum {
    CAN_FRAME_DATA     = 0,
    CAN_FRAME_REMOTE   = 1,
    CAN_FRAME_ERROR    = 2,
    CAN_FRAME_OVERLOAD = 3
} can_frame_type_t;

/** CAN error states (L1: bus-off management) */
typedef enum {
    CAN_ERR_ACTIVE     = 0,
    CAN_ERR_PASSIVE    = 1,
    CAN_ERR_BUS_OFF    = 2
} can_error_state_t;

/** Parsed CAN frame */
typedef struct {
    uint32_t        identifier;
    bool            is_extended;
    can_frame_type_t type;
    uint8_t         data_len;
    uint8_t         data[CAN_MAX_DATA_LEN];
    uint16_t        crc_received;
    uint16_t        crc_computed;
    bool            crc_valid;
} can_frame_t;

/** CANopen object dictionary entry types (L1: CiA 301) */
typedef enum {
    COB_TYPE_SDO_TX    = 0,   /**< Service Data Object (transmit) */
    COB_TYPE_SDO_RX    = 1,   /**< Service Data Object (receive) */
    COB_TYPE_PDO1_TX   = 2,   /**< Process Data Object 1 (transmit) */
    COB_TYPE_PDO1_RX   = 3,   /**< Process Data Object 1 (receive) */
    COB_TYPE_PDO2_TX   = 4,
    COB_TYPE_PDO2_RX   = 5,
    COB_TYPE_PDO3_TX   = 6,
    COB_TYPE_PDO3_RX   = 7,
    COB_TYPE_PDO4_TX   = 8,
    COB_TYPE_PDO4_RX   = 9,
    COB_TYPE_NMT       = 10,  /**< Network Management */
    COB_TYPE_SYNC      = 11,  /**< Synchronization */
    COB_TYPE_EMCY      = 12,  /**< Emergency */
    COB_TYPE_HEARTBEAT = 13   /**< Heartbeat / Node Guarding */
} canopen_cob_type_t;

/*===========================================================================
 * PROFIBUS DP Frame Definitions (L1: IEC 61158 Type 3)
 *===========================================================================*/

/** PROFIBUS DP frame structure:
 *  SD1 (fixed length, no data): [SD1(1)] [DA(1)] [SA(1)] [FC(1)] [FCS(1)] [ED(1)] = 6 bytes
 *  SD2 (variable data): [SD2(1)] [LE(1)] [LEr(1)] [SD2(1)] [DA(1)] [SA(1)] [FC(1)]
 *                       [DU(0-246)] [FCS(1)] [ED(1)]
 *  SD3 (fixed length + data): [SD3(1)] [DA(1)] [SA(1)] [FC(1)] [DU(8)] [FCS(1)] [ED(1)] = 14 bytes
 *  SD4 (token): [SD4(1)] [DA(1)] [SA(1)] = 3 bytes */
#define PROFIBUS_SD1            0x10
#define PROFIBUS_SD2            0x68
#define PROFIBUS_SD3            0xA2
#define PROFIBUS_SD4            0xDC
#define PROFIBUS_ED             0x16
#define PROFIBUS_MAX_DATA_LEN   246

/** PROFIBUS DP parsed frame */
typedef struct {
    uint8_t         start_delim;
    uint8_t         dest_addr;
    uint8_t         src_addr;
    uint8_t         function_code;
    uint8_t         data[PROFIBUS_MAX_DATA_LEN];
    uint8_t         data_len;
    uint8_t         fcs_received;
    uint8_t         fcs_computed;
    bool            fcs_valid;
} profibus_frame_t;

/*===========================================================================
 * EtherCAT Datagram (L1: IEC 61158 Type 12)
 *===========================================================================*/

/** EtherCAT datagram header: 10 bytes
 *  [Cmd(1)] [Idx(1)] [Addr(4)] [Len(2)] [R(1)] [M(1)] [IRQ(2)] = 12 bytes? No:
 *  Standard header: Cmd(1) + Idx(1) + Addr(4) + Len(2) + Rsvd(2) = 10 bytes
 *  Working counter: 2 bytes at end of each datagram
 *  Multiple datagrams per Ethernet frame: "processing on the fly" */
#define ETHERCAT_HEADER_LEN     10
#define ETHERCAT_WKC_LEN        2
#define ETHERCAT_MAX_DATA       1486

/** EtherCAT commands */
typedef enum {
    EC_CMD_NOP       = 0x00,
    EC_CMD_APRD      = 0x01,  /**< Auto-Increment Physical Read */
    EC_CMD_APWR      = 0x02,  /**< Auto-Increment Physical Write */
    EC_CMD_APRW      = 0x03,  /**< Auto-Increment Physical ReadWrite */
    EC_CMD_FPRD      = 0x04,  /**< Configured Address Physical Read */
    EC_CMD_FPWR      = 0x05,  /**< Configured Address Physical Write */
    EC_CMD_FPRW      = 0x06,  /**< Configured Address Physical ReadWrite */
    EC_CMD_BRD       = 0x07,  /**< Broadcast Read */
    EC_CMD_BWR       = 0x08,  /**< Broadcast Write */
    EC_CMD_LRD       = 0x0A,  /**< Logical Read */
    EC_CMD_LWR       = 0x0B,  /**< Logical Write */
    EC_CMD_LRW       = 0x0C,  /**< Logical ReadWrite */
    EC_CMD_ARMW      = 0x0D,  /**< Auto-Increment Physical Read Multiple Write */
    EC_CMD_FRMW      = 0x0E   /**< Configured Address Physical Read Multiple Write */
} ethercat_cmd_t;

/** EtherCAT datagram */
typedef struct {
    ethercat_cmd_t  command;
    uint8_t         index;
    uint32_t        address;
    uint16_t        length;
    uint16_t        working_counter;
    uint8_t         data[ETHERCAT_MAX_DATA];
} ethercat_datagram_t;

/*===========================================================================
 * Universal Internal Frame Representation (L2: abstraction layer)
 *===========================================================================*/

/** Abstract frame type — universal internal representation
 *  Used within the gateway for protocol-agnostic processing.
 *  This is a key L2 concept: protocol abstraction for heterogeneous bridging. */
typedef struct {
    fbg_bus_type_t  src_bus;        /**< Source protocol type */
    fbg_bus_type_t  dst_bus;        /**< Destination protocol type (after routing) */
    fbg_timestamp_t rx_timestamp;   /**< Reception timestamp */
    fbg_timestamp_t tx_timestamp;   /**< Transmission timestamp */
    uint8_t         raw_data[FBG_MAX_FRAME_SIZE]; /**< Raw frame bytes */
    uint16_t        raw_len;        /**< Length of raw frame in bytes */
    uint8_t         payload[FBG_MAX_FRAME_SIZE];  /**< Extracted payload data */
    uint16_t        payload_len;    /**< Length of payload in bytes */
    uint8_t         src_addr;       /**< Source address (normalized) */
    uint8_t         dst_addr;       /**< Destination address (normalized) */
    uint8_t         function_code;  /**< Protocol function code (normalized) */
    bool            is_request;     /**< true if request, false if response */
    bool            is_broadcast;   /**< true if broadcast/multicast */
    fbg_error_t     validation_err; /**< Frame validation error (FBG_OK if valid) */
} fbg_universal_frame_t;

/*===========================================================================
 * Frame Utility API
 *===========================================================================*/

/** Get minimum frame size for a bus type. O(1) */
uint16_t fbg_min_frame_size(fbg_bus_type_t bus);

/** Get maximum frame size for a bus type. O(1) */
uint16_t fbg_max_frame_size(fbg_bus_type_t bus);

/** Compute Modbus RTU CRC-16 over buffer. Ref: MODBUS over Serial Line V1.02. O(n) */
uint16_t fbg_modbus_rtu_crc16(const uint8_t *data, uint16_t len);

/** Compute PROFIBUS FCS (Frame Check Sequence = arithmetic sum mod 256). O(n) */
uint8_t fbg_profibus_fcs(const uint8_t *data, uint16_t len);

/** Compute CAN CRC-15 over buffer. Ref: ISO 11898-1. O(n) */
uint16_t fbg_can_crc15(const uint8_t *data, uint16_t len);

/** Parse bytes into modbus_rtu_frame_t. Returns error code. */
fbg_error_t fbg_parse_modbus_rtu(const uint8_t *data, uint16_t len,
                                  modbus_rtu_frame_t *frame);

/** Parse bytes into can_frame_t. Returns error code. */
fbg_error_t fbg_parse_can(const uint8_t *data, uint16_t len,
                           can_frame_t *frame);

/** Parse bytes into profibus_frame_t. Returns error code. */
fbg_error_t fbg_parse_profibus(const uint8_t *data, uint16_t len,
                                profibus_frame_t *frame);

/** Auto-detect bus type from raw frame bytes using heuristics. O(1) */
fbg_bus_type_t fbg_detect_bus_type(const uint8_t *data, uint16_t len);

/** Serialize universal frame to output buffer for target bus. Returns bytes written. */
uint16_t fbg_serialize_frame(const fbg_universal_frame_t *uframe,
                              uint8_t *output, uint16_t max_len);

/** Parse raw bytes into universal frame. Auto-detects bus type. */
fbg_error_t fbg_parse_universal(const uint8_t *data, uint16_t len,
                                 fbg_universal_frame_t *uframe);

/** Validate frame integrity (CRC, length, addressing) for given bus type. */
fbg_error_t fbg_validate_frame(const uint8_t *data, uint16_t len,
                                fbg_bus_type_t bus);

/** Convert Modbus exception to gateway error code. */
fbg_error_t fbg_modbus_exception_to_error(modbus_exception_t ex);

/** Check if Modbus function code is valid (L1: protocol semantics). */
bool fbg_modbus_fc_valid(uint8_t fc);

#ifdef __cplusplus
}
#endif

#endif /* FBG_FRAME_H */
