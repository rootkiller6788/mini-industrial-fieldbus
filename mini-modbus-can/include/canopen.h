/**
 * @file canopen.h
 * @brief CANopen Protocol (EN 50325-4 / CiA 301) Implementation
 *
 * CANopen is a higher-layer protocol based on CAN, widely used in:
 *   - Industrial automation (CiA 401 I/O modules)
 *   - Motion control (CiA 402 drives)
 *   - Medical devices (CiA 425)
 *   - Automotive (CANopen-Lift, CANopen-Truck)
 *
 * Reference: CiA 301 V4.2.0, CiA 401 V3.0.1
 *
 * Knowledge Coverage:
 *   L1: Object Dictionary, SDO, PDO, NMT, SYNC, EMCY, Heartbeat
 *   L2: NMT state machine, communication models (producer-consumer)
 *   L3: PDO mapping mathematics (object dictionary indexing)
 *   L5: SDO segmented transfer, PDO COB-ID calculation
 *   L6: NMT boot-up sequence, SDO expedited upload/download
 *   L7: Industrial drive profile (CiA 402), I/O device profile
 */

#ifndef CANOPEN_H
#define CANOPEN_H

#include "can_core.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* =========================================================================
 * L1: Definitions — CANopen Communication Objects
 * ========================================================================= */

/** CANopen COB-ID ranges (predefined connection set, CiA 301 §7.2) */
#define CO_COB_ID_NMT        0x000  /**< Network Management */
#define CO_COB_ID_SYNC       0x080  /**< Synchronization message */
#define CO_COB_ID_EMCY_BASE  0x080  /**< Emergency: 0x080 + Node-ID (7-bit) */
#define CO_COB_ID_TIME       0x100  /**< Time stamp */
#define CO_COB_ID_PDO1_TX    0x180  /**< PDO1 Transmit: 0x180 + Node-ID */
#define CO_COB_ID_PDO1_RX    0x200  /**< PDO1 Receive:  0x200 + Node-ID */
#define CO_COB_ID_PDO2_TX    0x280  /**< PDO2 Transmit: 0x280 + Node-ID */
#define CO_COB_ID_PDO2_RX    0x300  /**< PDO2 Receive:  0x300 + Node-ID */
#define CO_COB_ID_PDO3_TX    0x380  /**< PDO3 Transmit: 0x380 + Node-ID */
#define CO_COB_ID_PDO3_RX    0x400  /**< PDO3 Receive:  0x400 + Node-ID */
#define CO_COB_ID_PDO4_TX    0x480  /**< PDO4 Transmit: 0x480 + Node-ID */
#define CO_COB_ID_PDO4_RX    0x500  /**< PDO4 Receive:  0x500 + Node-ID */
#define CO_COB_ID_SDO_TX     0x580  /**< SDO Transmit: 0x580 + Node-ID (server→client) */
#define CO_COB_ID_SDO_RX     0x600  /**< SDO Receive:  0x600 + Node-ID (client→server) */
#define CO_COB_ID_HEARTBEAT  0x700  /**< Heartbeat: 0x700 + Node-ID */
#define CO_COB_ID_LSS        0x7E4  /**< Layer Setting Services */
#define CO_COB_ID_MAX_NODE   127

/* =========================================================================
 * L1: Definitions — NMT (Network Management) States
 * ========================================================================= */

/**
 * @brief NMT slave state machine (CiA 301 §7.3.2)
 * L1: The NMT state machine is the fundamental lifecycle of a CANopen device.
 *
 * Initialization → Pre-operational → Operational → Stopped
 *
 * Transitions are triggered by NMT command messages or locally.
 */
typedef enum {
    CO_NMT_INITIALISING   = 0,   /**< Power-on: self-test, object dictionary init */
    CO_NMT_PRE_OPERATIONAL = 1,  /**< SDO + NMT active, PDOs disabled */
    CO_NMT_OPERATIONAL     = 2,  /**< All communication active (PDOs + SDOs + NMT) */
    CO_NMT_STOPPED         = 3   /**< Only NMT active, no SDO/PDO */
} co_nmt_state_t;

/** NMT command specifier (sent by NMT master) */
typedef enum {
    CO_NMT_CMD_START_REMOTE_NODE     = 0x01,
    CO_NMT_CMD_STOP_REMOTE_NODE      = 0x02,
    CO_NMT_CMD_ENTER_PRE_OPERATIONAL = 0x80,
    CO_NMT_CMD_RESET_NODE            = 0x81,
    CO_NMT_CMD_RESET_COMMUNICATION   = 0x82
} co_nmt_command_t;

/* =========================================================================
 * L1: Definitions — Object Dictionary (OD)
 * CiA 301 defines the OD as the core data structure of every CANopen device.
 * Index 16-bit, Sub-index 8-bit. Standard ranges:
 *   0x0000-0x0FFF: Data type definitions
 *   0x1000-0x1FFF: Communication profile area
 *   0x2000-0x5FFF: Manufacturer-specific
 *   0x6000-0x9FFF: Standardized device profile
 *   0xA000-0xFFFF: Reserved
 * ========================================================================= */

#define CO_OD_INDEX_DEVICE_TYPE          0x1000
#define CO_OD_INDEX_ERROR_REGISTER       0x1001
#define CO_OD_INDEX_HEARTBEAT_PRODUCER   0x1017
#define CO_OD_INDEX_IDENTITY_OBJECT      0x1018
#define CO_OD_INDEX_SDO_SERVER_PARAM     0x1200
#define CO_OD_INDEX_PDO_COMM_PARAM_BASE  0x1400
#define CO_OD_INDEX_PDO_MAPPING_BASE     0x1600
#define CO_OD_INDEX_MANUFACTURER_DEVICE  0x1008
#define CO_OD_INDEX_MANUFACTURER_VERSION 0x100A

/** Object dictionary data types (CiA 301) */
typedef enum {
    CO_TYPE_BOOLEAN          = 0x0001,
    CO_TYPE_INTEGER8         = 0x0002,
    CO_TYPE_INTEGER16        = 0x0003,
    CO_TYPE_INTEGER32        = 0x0004,
    CO_TYPE_UNSIGNED8        = 0x0005,
    CO_TYPE_UNSIGNED16       = 0x0006,
    CO_TYPE_UNSIGNED32       = 0x0007,
    CO_TYPE_REAL32           = 0x0008,
    CO_TYPE_VISIBLE_STRING   = 0x0009,
    CO_TYPE_OCTET_STRING     = 0x000A,
    CO_TYPE_UNICODE_STRING   = 0x000B,
    CO_TYPE_DOMAIN           = 0x000F
} co_data_type_t;

/** Single entry in the Object Dictionary */
typedef struct {
    uint16_t index;          /**< 16-bit object index */
    uint8_t  sub_index;      /**< 8-bit sub-index (0xFF = no sub-index) */
    co_data_type_t data_type;/**< Data type per CiA 301 */
    uint32_t  value;         /**< Stored value (generalized to 32-bit) */
    bool      read_only;     /**< true if entry is read-only */
    bool      exists;        /**< true if this entry is defined */
    const char *name;        /**< Human-readable name */
} co_od_entry_t;

/* =========================================================================
 * L1: Definitions — SDO (Service Data Object)
 * ========================================================================= */

/** SDO command specifier (CCS/SCS byte in SDO frame) */
typedef enum {
    CO_SDO_DOWNLOAD_SEGMENT        = 0x00,
    CO_SDO_INIT_DOWNLOAD           = 0x20,  /* Client→Server: initiate download */
    CO_SDO_INIT_UPLOAD             = 0x40,  /* Client→Server: initiate upload */
    CO_SDO_UPLOAD_SEGMENT          = 0x60,
    CO_SDO_ABORT_TRANSFER          = 0x80,
    CO_SDO_DOWNLOAD_RESPONSE       = 0x60,  /* Server→Client: response to download */
    CO_SDO_UPLOAD_RESPONSE         = 0x40   /* Server→Client: response to upload */
} co_sdo_command_t;

/** SDO abort codes (selected, CiA 301 §7.2.4.3.8) */
typedef enum {
    CO_SDO_ABORT_NONE              = 0x00000000,
    CO_SDO_ABORT_TOGGLE_BIT        = 0x05030000,
    CO_SDO_ABORT_SDO_TIMEOUT       = 0x05040000,
    CO_SDO_ABORT_UNKNOWN_CMD       = 0x05040001,
    CO_SDO_ABORT_INVALID_BLOCK     = 0x05040002,
    CO_SDO_ABORT_OUT_OF_MEMORY     = 0x05040005,
    CO_SDO_ABORT_UNSUPPORTED_ACCESS= 0x06010000,
    CO_SDO_ABORT_WRITE_ONLY        = 0x06010001,
    CO_SDO_ABORT_READ_ONLY         = 0x06010002,
    CO_SDO_ABORT_OBJECT_NOT_EXIST  = 0x06020000,
    CO_SDO_ABORT_OBJECT_CANT_MAP   = 0x06040041,
    CO_SDO_ABORT_DATA_TYPE_MISMATCH= 0x06070010,
    CO_SDO_ABORT_VALUE_TOO_HIGH    = 0x06090030,
    CO_SDO_ABORT_VALUE_TOO_LOW     = 0x06090031,
    CO_SDO_ABORT_GENERAL_ERROR     = 0x08000000
} co_sdo_abort_code_t;

/**
 * @brief SDO message structure
 * L1: SDO client/server protocol for accessing Object Dictionary.
 */
typedef struct {
    uint8_t  command;      /**< SDO command specifier byte */
    uint16_t index;        /**< Object dictionary index */
    uint8_t  sub_index;    /**< Object dictionary sub-index */
    uint32_t data;         /**< Expedited transfer data (up to 4 bytes) */
    bool     expedited;    /**< true = expedited (data in this frame), false = segmented */
    bool     size_indicated;/**< true if n (number of valid data bytes) is present */
    uint8_t  n;            /**< Number of valid data bytes (only if size_indicated) */
} co_sdo_message_t;

/* =========================================================================
 * L1: Definitions — PDO (Process Data Object)
 * ========================================================================= */

/** PDO communication parameter record (CiA 301) */
typedef struct {
    uint32_t cob_id;        /**< COB-ID for this PDO (bit 31=valid, bit 30=RTR, bits 0-28=COB-ID) */
    uint8_t  transmission_type; /**< 0=acyclic sync, 1-240=cyclic sync, 254=event-driven, 255=event-driven+profile */
    uint16_t inhibit_time;  /**< Minimum time (100us units) between PDO transmissions */
    uint8_t  event_timer;   /**< Event timer (ms) for transmission without change */
    uint8_t  sync_start;    /**< SYNC counter start value */
} co_pdo_comm_param_t;

/** PDO mapping entry (one mapped object) */
typedef struct {
    uint16_t index;         /**< Object dictionary index */
    uint8_t  sub_index;     /**< Object dictionary sub-index */
    uint8_t  bit_length;    /**< Number of bits mapped (8, 16, 32) */
} co_pdo_mapping_entry_t;

/** PDO mapping record (CiA 301) */
typedef struct {
    uint8_t             num_entries;    /**< Number of mapped objects (0-8) */
    co_pdo_mapping_entry_t entries[8];  /**< Mapped objects, each contributing bits */
    uint16_t            total_bits;     /**< Total mapped data bits (max 64 = 8 bytes) */
} co_pdo_mapping_t;

/* =========================================================================
 * L1: Definitions — EMCY (Emergency Object)
 * ========================================================================= */

/** Emergency error codes (CiA 301 §7.2.7.3.1) */
typedef enum {
    CO_EMCY_ERROR_RESET             = 0x0000,
    CO_EMCY_GENERIC_ERROR           = 0x1000,
    CO_EMCY_CURRENT                 = 0x2000,
    CO_EMCY_VOLTAGE                 = 0x3000,
    CO_EMCY_TEMPERATURE             = 0x4000,
    CO_EMCY_COMMUNICATION           = 0x5000, /**< Obsolete (use heartbeat) */
    CO_EMCY_DEVICE_PROFILE          = 0x6000,
    CO_EMCY_MANUFACTURER_SPECIFIC   = 0xFF00
} co_emcy_code_t;

typedef struct {
    uint16_t error_code;     /**< EMCY error code */
    uint8_t  error_register; /**< Error register (object 0x1001) */
    uint8_t  maufacturer_field[5]; /**< Manufacturer-specific error info */
} co_emcy_message_t;

/* =========================================================================
 * L2: Core Concepts — CANopen Node Context
 * ========================================================================= */

/** CANopen Node (slave device) context */
typedef struct {
    uint8_t       node_id;           /**< CANopen Node-ID (1-127) */
    co_nmt_state_t nmt_state;        /**< Current NMT state */
    can_node_t    can_dev;           /**< Underlying CAN controller context */
    bool          heartbeat_enabled; /**< Heartbeat producer active */
    uint16_t      heartbeat_period_ms; /**< Heartbeat producer period */
    uint32_t      heartbeat_counter; /**< Heartbeat messages sent */
    uint32_t      uptime_ms;         /**< Device uptime counter */

    /* Object Dictionary — simple fixed-size array for simulation */
    co_od_entry_t od_entries[128];   /**< Pre-allocated OD (up to 128 entries) */
    uint16_t      od_count;          /**< Number of used OD entries */

    /* PDO configuration */
    co_pdo_comm_param_t pdo_tx_param[4]; /**< PDO 1-4 transmit params */
    co_pdo_comm_param_t pdo_rx_param[4]; /**< PDO 1-4 receive params */
    co_pdo_mapping_t    pdo_tx_map[4];   /**< PDO 1-4 transmit mapping */
    co_pdo_mapping_t    pdo_rx_map[4];   /**< PDO 1-4 receive mapping */

    /* Emergency state */
    bool            emcy_active;
    co_emcy_message_t last_emcy;
    uint32_t        emcy_count;
} co_node_t;

/* =========================================================================
 * L3: Math Structures — COB-ID / Node-ID Relationships
 * ========================================================================= */

/**
 * @brief Compute COB-ID from function code and Node-ID
 * L3: CANopen pre-defined connection set addressing:
 *     COB-ID = FunctionCode (4 bits) + Node-ID (7 bits)
 *
 * Example: PDO1_TX COB-ID = 0x180 + Node-ID
 *
 * @param function_code 4-bit function code
 * @param node_id      7-bit Node-ID (0-127)
 * @return 11-bit COB-ID
 */
uint16_t co_cob_id_compute(uint8_t function_code, uint8_t node_id);

/**
 * @brief Extract Node-ID from a COB-ID
 * L3: Inverse of cob_id_compute
 */
uint8_t co_cob_id_to_node_id(uint16_t cob_id);

/* =========================================================================
 * L5: Algorithms — Object Dictionary Operations
 * ========================================================================= */

void co_node_init(co_node_t *node, uint8_t node_id, uint32_t clock_hz,
                  uint32_t can_bit_rate);

/** Add an entry to the Object Dictionary. Returns 0 on success. */
int co_od_add_entry(co_node_t *node, uint16_t index, uint8_t sub_index,
                    co_data_type_t type, uint32_t initial_value,
                    bool read_only, const char *name);

/** Find an OD entry by index+subindex. Returns NULL if not found. */
co_od_entry_t *co_od_find_entry(co_node_t *node, uint16_t index, uint8_t sub_index);

/** Read a value from the Object Dictionary. Returns 0 on success. */
int co_od_read(const co_node_t *node, uint16_t index, uint8_t sub_index,
               uint32_t *value);

/** Write a value to the Object Dictionary. Returns 0 on success. */
int co_od_write(co_node_t *node, uint16_t index, uint8_t sub_index,
                uint32_t value);

/* =========================================================================
 * L5: Algorithms — SDO Operations
 * ========================================================================= */

/**
 * @brief Process an SDO upload request (client reads OD from server)
 * L5: Algorithm — expedited SDO upload protocol
 *
 * @param node     CANopen node (server)
 * @param request  Incoming SDO request
 * @param response Output SDO response (or abort)
 * @return 0 on success (upload response), abort code on failure
 */
co_sdo_abort_code_t co_sdo_upload_expedited(co_node_t *node,
                                            const co_sdo_message_t *request,
                                            co_sdo_message_t *response);

/**
 * @brief Process an SDO download request (client writes OD to server)
 * L5: Algorithm — expedited SDO download protocol
 */
co_sdo_abort_code_t co_sdo_download_expedited(co_node_t *node,
                                              const co_sdo_message_t *request,
                                              co_sdo_message_t *response);

/* =========================================================================
 * L6: Canonical Problems — NMT Boot-up
 * ========================================================================= */

/**
 * @brief Execute NMT boot-up sequence
 * L6: Canonical problem — CANopen device initialization per CiA 301
 *
 * Sequence: Initialising → (auto) Pre-Operational → (NMT Start) Operational
 *
 * Transmits boot-up message (COB-ID 0x700 + Node-ID, data=0x00).
 */
int co_nmt_bootup(co_node_t *node);

/**
 * @brief Process an NMT command
 * L6: NMT state transitions
 */
int co_nmt_process_command(co_node_t *node, co_nmt_command_t cmd, uint8_t target_node);

/**
 * @brief Generate heartbeat message
 * L6: Periodic heartbeat per CiA 301 §7.2.5.3
 */
int co_heartbeat_generate(co_node_t *node, can_message_t *msg);

/* =========================================================================
 * L7: Applications — CiA 401 I/O Device Profile
 * ========================================================================= */

/**
 * @brief Configure CANopen node as CiA 401 digital I/O device
 * L7 Application: Industrial automation I/O module
 *
 * Sets up standard CiA 401 object dictionary entries for:
 *   - 0x6000: Digital input 8-bit
 *   - 0x6200: Digital output 8-bit
 *   - 0x6401: Analog input 16-bit
 *   - 0x6411: Analog output 16-bit
 */
int co_profile_cia401_io_device(co_node_t *node, bool has_analog_io);

/* =========================================================================
 * L7: Applications — CiA 402 Drive Profile
 * ========================================================================= */

/** CiA 402 statusword bits */
#define CO_CIA402_SW_READY_TO_SWITCH_ON   (1 << 0)
#define CO_CIA402_SW_SWITCHED_ON          (1 << 1)
#define CO_CIA402_SW_OPERATION_ENABLED    (1 << 2)
#define CO_CIA402_SW_FAULT                (1 << 3)
#define CO_CIA402_SW_VOLTAGE_ENABLED      (1 << 4)
#define CO_CIA402_SW_QUICK_STOP           (1 << 5)
#define CO_CIA402_SW_SWITCH_ON_DISABLED   (1 << 6)
#define CO_CIA402_SW_TARGET_REACHED       (1 << 10)

/** CiA 402 controlword bits */
#define CO_CIA402_CW_SWITCH_ON            (1 << 0)
#define CO_CIA402_CW_ENABLE_VOLTAGE       (1 << 1)
#define CO_CIA402_CW_QUICK_STOP           (1 << 2)
#define CO_CIA402_CW_ENABLE_OPERATION     (1 << 3)
#define CO_CIA402_CW_FAULT_RESET          (1 << 7)

/**
 * @brief Set up CiA 402 drive profile (motion control)
 * L7 Application: Servo drive / VFD control per IEC 61800-7
 *
 * Object dictionary entries:
 *   0x6040: Controlword
 *   0x6041: Statusword
 *   0x6060: Modes of operation
 *   0x607A: Target position
 *   0x606C: Actual velocity
 */
int co_profile_cia402_drive(co_node_t *node);

#endif /* CANOPEN_H */
