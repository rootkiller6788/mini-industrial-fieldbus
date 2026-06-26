/**
 * @file fbg_core.h
 * @brief Mini Fieldbus Gateway -- Core Data Structures and Definitions
 *
 * Knowledge Coverage:
 *   L1 (Definitions):  Baud rate, latency, jitter, cycle time, PDU/APDU,
 *                      master/slave, client/server, determinism classes
 *   L2 (Core Concepts): Store-and-forward vs cut-through, endianness,
 *                      protocol state machines, bus arbitration
 *   L3 (Math Structures): Finite state machines, graph theory (topology)
 *   L4 (Fundamental Laws): Little''s Law, Nyquist sampling bounds
 *
 * Course: MIT 6.450, Stanford EE359, ETH 227-0436, Tsinghua 通信原理
 */

#ifndef FBG_CORE_H
#define FBG_CORE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * L1: Core Definitions -- Bus Types, Error Codes, Timing
 *===========================================================================*/

/** Industrial fieldbus protocol types (L1: protocol taxonomy) */
typedef enum {
    FBG_BUS_MODBUS_RTU       = 0,
    FBG_BUS_MODBUS_TCP       = 1,
    FBG_BUS_MODBUS_ASCII     = 2,
    FBG_BUS_CAN_20A          = 3,
    FBG_BUS_CAN_20B          = 4,
    FBG_BUS_CANOPEN          = 5,
    FBG_BUS_PROFIBUS_DP      = 6,
    FBG_BUS_PROFIBUS_PA      = 7,
    FBG_BUS_PROFINET         = 8,
    FBG_BUS_ETHERCAT         = 9,
    FBG_BUS_ETHERNET_IP      = 10,
    FBG_BUS_DEVICENET        = 11,
    FBG_BUS_CC_LINK          = 12,
    FBG_BUS_CC_LINK_IE       = 13,
    FBG_BUS_POWERLINK        = 14,
    FBG_BUS_SERCOS_III       = 15,
    FBG_BUS_HART             = 16,
    FBG_BUS_FOUNDATION_FB    = 17,
    FBG_BUS_AS_INTERFACE     = 18,
    FBG_BUS_IO_LINK          = 19,
    FBG_BUS_MQTT_SPARKPLUG   = 20,
    FBG_BUS_OPC_UA           = 21,
    FBG_BUS_DDS              = 22,
    FBG_BUS_BACNET           = 23,
    FBG_BUS_LONWORKS         = 24,
    FBG_BUS_COUNT            = 25
} fbg_bus_type_t;

extern const char *fbg_bus_type_names[FBG_BUS_COUNT];

/** Data endianness (L2: byte ordering in multi-protocol conversion) */
typedef enum {
    FBG_ENDIAN_BIG       = 0,
    FBG_ENDIAN_LITTLE    = 1,
    FBG_ENDIAN_MIXED     = 2
} fbg_endian_t;

/** Gateway operation mode (L2: store-and-forward vs cut-through) */
typedef enum {
    FBG_MODE_STORE_FORWARD   = 0,
    FBG_MODE_CUT_THROUGH     = 1,
    FBG_MODE_PROTOCOL_CONV   = 2,
    FBG_MODE_ROUTING_ONLY    = 3
} fbg_gateway_mode_t;

/** Real-time determinism class (L1: IEC 61784-2 / IEEE 802.1Q) */
typedef enum {
    FBG_RT_NONE         = 0,
    FBG_RT_SOFT         = 1,
    FBG_RT_HARD         = 2,
    FBG_RT_ISOCHRONOUS  = 3
} fbg_rt_class_t;

/** Node role (L1: master/slave, client/server, producer/consumer) */
typedef enum {
    FBG_ROLE_MASTER     = 0,
    FBG_ROLE_SLAVE      = 1,
    FBG_ROLE_CLIENT     = 2,
    FBG_ROLE_SERVER     = 3,
    FBG_ROLE_PRODUCER   = 4,
    FBG_ROLE_CONSUMER   = 5,
    FBG_ROLE_BRIDGE     = 6
} fbg_node_role_t;

/** Error codes (L1: error taxonomy) */
typedef enum {
    FBG_OK                    = 0,
    FBG_ERR_FRAME_TOO_SHORT   = -1,
    FBG_ERR_FRAME_TOO_LONG    = -2,
    FBG_ERR_CRC_MISMATCH      = -3,
    FBG_ERR_UNKNOWN_PROTOCOL  = -4,
    FBG_ERR_UNSUPPORTED_FC    = -5,
    FBG_ERR_ADDR_OUT_OF_RANGE = -6,
    FBG_ERR_BUFFER_OVERFLOW   = -7,
    FBG_ERR_TIMEOUT           = -8,
    FBG_ERR_PARAM_INVALID     = -9,
    FBG_ERR_ROUTE_NOT_FOUND   = -10,
    FBG_ERR_CONVERSION_FAILED = -11,
    FBG_ERR_ENDIAN_MISMATCH   = -12,
    FBG_ERR_BUS_OFF           = -13,
    FBG_ERR_GATEWAY_OVERLOAD  = -14,
    FBG_ERR_CHECK_FAILED      = -15
} fbg_error_t;

extern const char *fbg_error_names[];

/*===========================================================================
 * L1: Timing and Performance Parameters
 *===========================================================================*/

/** Timestamp for determinism tracking */
typedef struct {
    uint32_t seconds;
    uint32_t microseconds;
} fbg_timestamp_t;

/** Gateway QoS metrics (L1: performance indicators) */
typedef struct {
    double    avg_latency_us;
    double    max_latency_us;
    double    min_latency_us;
    double    jitter_us;
    double    throughput_fps;
    double    packet_loss_rate;
    double    bit_error_rate;
    uint64_t  frames_forwarded;
    uint64_t  frames_dropped;
    uint64_t  bytes_forwarded;
    uint32_t  crc_errors;
    uint32_t  timeout_errors;
    uint32_t  queue_overflow_cnt;
} fbg_qos_metrics_t;

/*===========================================================================
 * L1: Node and Topology
 *===========================================================================*/

#define FBG_MAX_NODE_ADDRESS    255

typedef struct {
    uint8_t  station_address;
    uint8_t  subnet_id;
    uint16_t vendor_id;
    uint32_t serial_number;
} fbg_node_id_t;

/** Network topology types (L3: graph theory applied to fieldbus) */
typedef enum {
    FBG_TOPOLOGY_BUS         = 0,
    FBG_TOPOLOGY_STAR        = 1,
    FBG_TOPOLOGY_RING        = 2,
    FBG_TOPOLOGY_TREE        = 3,
    FBG_TOPOLOGY_MESH        = 4,
    FBG_TOPOLOGY_DAISYCHAIN  = 5
} fbg_topology_t;

/*===========================================================================
 * L2: Gateway Configuration
 *===========================================================================*/

#define FBG_MAX_ROUTES      64
#define FBG_MAX_PROTO_MAPS  16
#define FBG_MAX_FRAME_SIZE  1536
#define FBG_MAX_NAME_LEN    64
#define FBG_MAX_PORT_COUNT  8

typedef struct {
    char               gateway_name[FBG_MAX_NAME_LEN];
    fbg_gateway_mode_t mode;
    fbg_rt_class_t     rt_class;
    fbg_topology_t     topology;
    uint32_t           max_throughput;
    uint32_t           response_timeout_us;
    uint32_t           max_queue_depth;
    uint8_t            port_count;
    bool               enable_diagnostics;
    bool               enable_redundancy;
    bool               enable_time_sync;
} fbg_config_t;

typedef struct {
    uint8_t            port_id;
    fbg_bus_type_t     bus_type;
    uint32_t           baud_rate;
    fbg_endian_t       endianness;
    fbg_node_role_t    role;
    uint8_t            station_address;
    bool               enabled;
    fbg_qos_metrics_t  stats;
} fbg_port_desc_t;

/*===========================================================================
 * L3: Protocol State Machine (Finite State Automata)
 *===========================================================================*/

typedef enum {
    FBG_STATE_IDLE           = 0,
    FBG_STATE_RECEIVING      = 1,
    FBG_STATE_VALIDATING     = 2,
    FBG_STATE_ROUTING        = 3,
    FBG_STATE_CONVERTING     = 4,
    FBG_STATE_QUEUED         = 5,
    FBG_STATE_TRANSMITTING   = 6,
    FBG_STATE_WAITING_ACK    = 7,
    FBG_STATE_DONE           = 8,
    FBG_STATE_ERROR          = 9
} fbg_state_t;

typedef struct {
    fbg_state_t from_state;
    fbg_state_t to_state;
    int         event_id;
    const char *description;
} fbg_state_transition_t;

/*===========================================================================
 * Bus Arbitration Summary (L2: documented)
 *
 * CSMA/CR (CAN):         Non-destructive bitwise, lower ID wins
 * Token Passing (PROFIBUS): Deterministic cycle T = T_token*N + T_data
 * TDMA (EtherCAT):       Fixed time slots, isochronous
 * Master-Slave (Modbus): Sequential polling
 * CSMA/CD (Ethernet):    Non-deterministic, overcome by switches
 *===========================================================================*/

/*===========================================================================
 * API: Core Functions
 *===========================================================================*/

/** Init gateway config to safe defaults. O(1) */
fbg_error_t fbg_config_init(fbg_config_t *config);

/** Init port descriptor. O(1) */
fbg_error_t fbg_port_init(fbg_port_desc_t *port, fbg_bus_type_t bus,
                           uint32_t baud, fbg_node_role_t role);

/** Get max PDU payload size for bus type. Ref: IEC 61158. O(1) */
uint16_t fbg_max_payload(fbg_bus_type_t bus);

/** Get default CRC width in bits for bus type. O(1) */
uint8_t fbg_default_crc_bits(fbg_bus_type_t bus);

/** Human-readable bus type string */
const char *fbg_bus_type_str(fbg_bus_type_t bus);

/** Human-readable error string */
const char *fbg_error_str(fbg_error_t err);

/** Human-readable state name */
const char *fbg_state_str(fbg_state_t state);

/** Default baud for bus type */
uint32_t fbg_default_baud(fbg_bus_type_t bus);

/** Transmission delay: T_tx = bits / baud (microseconds). O(1) */
double fbg_transmission_delay_us(uint32_t frame_bits, uint32_t baud_rate);

/** Propagation delay: T_prop = dist / (vf * c). O(1) */
double fbg_propagation_delay_us(double distance_m, double velocity_factor);

/** Reset QoS metrics. O(1) */
void fbg_qos_reset(fbg_qos_metrics_t *metrics);

/** Update QoS after forward event (EWMA latency). O(1) */
void fbg_qos_update_forward(fbg_qos_metrics_t *metrics, double latency_us,
                            uint32_t frame_bytes);

/** Update QoS after drop event. O(1) */
void fbg_qos_update_drop(fbg_qos_metrics_t *metrics);

#ifdef __cplusplus
}
#endif

#endif /* FBG_CORE_H */
