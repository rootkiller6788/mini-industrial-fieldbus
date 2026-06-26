/**
 * @file fbg_gateway.h
 * @brief Gateway Routing, Conversion, and Bridging Logic (L4/L5/L6)
 *
 * Implements the core gateway engine:
 *   L4 (Fundamental Laws):  Little''s Law for queue dimensioning
 *   L5 (Algorithms):        Routing table lookup (hash-based), protocol conversion
 *   L6 (Canonical Problems): Modbus RTU↔TCP bridging, CAN↔Ethernet gateway
 *
 * Gateway types implemented:
 *   1. Store-and-Forward: buffer full frame → validate → convert → forward
 *   2. Cut-Through: begin forward after header decode (reduced latency)
 *   3. Protocol Conversion: full decode → semantic map → re-encode
 *   4. Routing Only: address translation without protocol change
 *
 * Reference: Tanenbaum & Wetherall, Computer Networks, Ch.5 — Network Layer
 */

#ifndef FBG_GATEWAY_H
#define FBG_GATEWAY_H

#include "fbg_core.h"
#include "fbg_frame.h"
#include "fbg_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Routing Table (L5: hash-based routing algorithm)
 *===========================================================================*/

/** Routing table entry — maps source to destination */
typedef struct {
    uint8_t         route_id;       /**< Route identifier */
    fbg_bus_type_t  src_bus;        /**< Source bus type */
    fbg_bus_type_t  dst_bus;        /**< Destination bus type */
    uint8_t         src_port;       /**< Source physical port */
    uint8_t         dst_port;       /**< Destination physical port */
    uint8_t         src_addr_start; /**< Source address range start */
    uint8_t         src_addr_end;   /**< Source address range end */
    uint8_t         dst_addr_base;  /**< Base address for destination */
    bool            bidirectional;  /**< If true, reverse route also valid */
    bool            enabled;        /**< Route enable/disable */
    fbg_endian_t    endian_conv;    /**< Endianness conversion applied */
    uint8_t         proto_map_id;   /**< Associated protocol mapping ID */
    double          priority;       /**< Route priority (lower = higher priority) */
} fbg_route_entry_t;

/** Full routing table */
typedef struct {
    fbg_route_entry_t entries[FBG_MAX_ROUTES];
    uint8_t           count;
    uint8_t           hash_table[256]; /**< Simple hash: src_addr → route_index */
} fbg_routing_table_t;

/*===========================================================================
 * Gateway Instance (L6: canonical bridge implementation)
 *===========================================================================*/

/** Per-port buffer for store-and-forward operation */
typedef struct {
    uint8_t         port_id;
    uint8_t         buffer[FBG_MAX_FRAME_SIZE];
    uint16_t        buffer_len;
    bool            busy;
    fbg_timestamp_t arrival_time;
    fbg_timestamp_t deadline;       /**< Hard real-time deadline for this frame */
} fbg_port_buffer_t;

/** Gateway instance — the complete gateway state */
typedef struct {
    fbg_config_t         config;
    fbg_port_desc_t      ports[FBG_MAX_PORT_COUNT];
    fbg_routing_table_t  routes;
    fbg_proto_mapping_t  proto_maps[FBG_MAX_PROTO_MAPS];
    uint8_t              proto_map_count;
    fbg_port_buffer_t    rx_buffers[FBG_MAX_PORT_COUNT];
    fbg_port_buffer_t    tx_buffers[FBG_MAX_PORT_COUNT];
    fbg_qos_metrics_t    global_stats;
    fbg_state_t          state;
    bool                 initialized;
} fbg_gateway_t;

/*===========================================================================
 * Routing API (L5: algorithms)
 *===========================================================================*/

/**
 * Initialize routing table to empty state. O(n) where n = FBG_MAX_ROUTES.
 */
void fbg_routing_table_init(fbg_routing_table_t *table);

/**
 * Add a route to the routing table. Returns error if table full.
 * Updates hash table for O(1) lookup by source address.
 * Complexity: O(1) amortized.
 */
fbg_error_t fbg_route_add(fbg_routing_table_t *table,
                           const fbg_route_entry_t *route);

/**
 * Remove a route by route_id. O(n) where n = count.
 */
fbg_error_t fbg_route_remove(fbg_routing_table_t *table, uint8_t route_id);

/**
 * Look up destination port for a given source bus, port, and address.
 * Uses hash table for O(1) average case.
 * Returns FBG_ERR_ROUTE_NOT_FOUND if no match.
 *
 * This implements the core routing algorithm (L5):
 *   1. Hash source address to candidate route index
 *   2. Linear probe up to 3 entries for collision resolution
 *   3. Verify bus type, port, and address range match
 *   4. Return destination port, address, and conversion parameters
 */
fbg_error_t fbg_route_lookup(const fbg_routing_table_t *table,
                              fbg_bus_type_t src_bus, uint8_t src_port,
                              uint8_t src_addr,
                              uint8_t *dst_port, uint8_t *dst_addr,
                              fbg_endian_t *endian_conv,
                              uint8_t *proto_map_id);

/**
 * Clear all routes from the table. O(1).
 */
void fbg_routing_table_clear(fbg_routing_table_t *table);

/*===========================================================================
 * Gateway API (L6: canonical bridge operations)
 *===========================================================================*/

/**
 * Initialize gateway instance.
 * Allocates and initializes all ports, routes, buffers, and protocol maps.
 * Complexity: O(P + R + M) where P=ports, R=routes, M=protocol maps.
 */
fbg_error_t fbg_gateway_init(fbg_gateway_t *gw, const fbg_config_t *config);

/**
 * Add a port to the gateway.
 * Complexity: O(1).
 */
fbg_error_t fbg_gateway_add_port(fbg_gateway_t *gw,
                                  const fbg_port_desc_t *port);

/**
 * Remove a port from the gateway. Clears all routes referencing this port.
 * Complexity: O(R) where R=route count.
 */
fbg_error_t fbg_gateway_remove_port(fbg_gateway_t *gw, uint8_t port_id);

/**
 * Process a frame through the gateway — the main gateway operation (L6).
 *
 * This implements the full store-and-forward/protocol-conversion pipeline:
 *   1. Receive: copy frame into rx_buffer[port]
 *   2. Validate: CRC check, length check, address verification
 *   3. Route:   lookup destination port and protocol mapping
 *   4. Convert: apply protocol conversion if src ≠ dst bus
 *   5. Queue:   place in tx_buffer[dst_port]
 *   6. Forward: transmit from tx_buffer when port is ready
 *
 * Returns FBG_OK if frame was processed (routed, converted, queued).
 *
 * Complexity: O(F + C) where F=frame size, C=conversion overhead.
 * Reference: Little''s Law — queue depth dimensioned for λ * W ≤ max_queue_depth
 */
fbg_error_t fbg_gateway_process_frame(fbg_gateway_t *gw, uint8_t src_port,
                                       const uint8_t *frame_data,
                                       uint16_t frame_len,
                                       fbg_qos_metrics_t *per_frame_stats);

/**
 * Periodic gateway tick — must be called regularly for real-time operation.
 * Handles: timeout detection, buffer flushing, statistics update.
 * Complexity: O(P) where P=port count.
 */
void fbg_gateway_tick(fbg_gateway_t *gw, uint32_t elapsed_us);

/**
 * Get aggregated QoS statistics across all ports.
 * Complexity: O(P).
 */
void fbg_gateway_get_qos(const fbg_gateway_t *gw, fbg_qos_metrics_t *stats);

/**
 * Reset all gateway state (ports, routes, buffers, stats) to initial.
 * Complexity: O(1) — just resets pointers/counters.
 */
void fbg_gateway_reset(fbg_gateway_t *gw);

/*===========================================================================
 * Protocol Conversion Engine (L5: conversion algorithms)
 *===========================================================================*/

/**
 * Convert a Modbus RTU frame to Modbus TCP frame.
 *
 * Key conversion steps (L5 algorithm):
 *   1. Strip Modbus RTU CRC (2 trailing bytes)
 *   2. Prepend MBAP header: copy Transaction ID, Protocol ID=0, compute Length
 *   3. Set Unit ID from RTU slave address
 *   4. PDU (FC + data) is identical — no change
 *
 * @param rtu_data   Input Modbus RTU frame bytes
 * @param rtu_len    Length of RTU frame
 * @param tcp_out    Output buffer for Modbus TCP frame
 * @param tcp_max    Max output buffer size
 * @param tcp_len    [out] Actual TCP frame length
 * @return           FBG_OK on success
 *
 * Complexity: O(n) where n=rtu_len
 * Reference: MODBUS Messaging on TCP/IP Implementation Guide V1.0b
 */
fbg_error_t fbg_convert_modbus_rtu_to_tcp(const uint8_t *rtu_data,
                                           uint16_t rtu_len,
                                           uint8_t *tcp_out, uint16_t tcp_max,
                                           uint16_t *tcp_len);

/**
 * Convert a Modbus TCP frame to Modbus RTU frame.
 * Inverse of above: strip MBAP header, append CRC16.
 * Complexity: O(n)
 */
fbg_error_t fbg_convert_modbus_tcp_to_rtu(const uint8_t *tcp_data,
                                           uint16_t tcp_len,
                                           uint8_t *rtu_out, uint16_t rtu_max,
                                           uint16_t *rtu_len);

/**
 * Extract Modbus register values from RTU frame response (L5: data extraction).
 *
 * Reads register values from a Modbus RTU response frame (FC 0x03, 0x04).
 * Handles endianness: Modbus RTU register data is big-endian.
 *
 * @param frame      Parsed Modbus RTU frame
 * @param registers  Output array for register values (16-bit each)
 * @param max_regs   Maximum number of registers to read
 * @param reg_count  [out] Actual number of registers read
 * @return           FBG_OK on success
 *
 * Complexity: O(n) where n=data_len
 */
fbg_error_t fbg_extract_modbus_registers(const modbus_rtu_frame_t *frame,
                                          uint16_t *registers,
                                          uint16_t max_regs,
                                          uint16_t *reg_count);

/**
 * Build CAN frame from universal frame (L5: protocol-specific serialization).
 *
 * Maps normalized function codes and addresses to CAN identifiers
 * using CANopen pre-defined connection set.
 *
 * Complexity: O(1) for PDO mapping, O(n) for SDO segmented.
 */
fbg_error_t fbg_build_can_from_universal(const fbg_universal_frame_t *uframe,
                                          can_frame_t *can_out);

/**
 * Apply protocol mapping to convert data between protocols (L5).
 *
 * Handles: byte order swap, scaling (y = mx + b), bit packing/unpacking,
 *          register-to-register, coil-to-digital, register-to-analog mappings.
 *
 * Complexity: O(n) where n=payload_len
 */
fbg_error_t fbg_apply_proto_mapping(const fbg_universal_frame_t *src,
                                     const fbg_proto_mapping_t *mapping,
                                     fbg_universal_frame_t *dst);

/*===========================================================================
 * L4: Queue Dimensioning using Little''s Law
 *===========================================================================*/

/**
 * Compute required queue depth using Little''s Law: L = λ * W
 *
 * Where:
 *   L = average number of frames in queue (required buffer size)
 *   λ = average arrival rate (frames per second)
 *   W = average waiting time (seconds per frame in queue)
 *
 * For an M/M/1 queue (Poisson arrivals, exponential service):
 *   L = ρ / (1 - ρ) where ρ = λ / μ (utilization)
 *   W = 1 / (μ - λ)
 *
 * @param arrival_rate_fps  λ: average frame arrival rate (frames/sec)
 * @param service_rate_fps  μ: average service rate (frames/sec)
 * @param queue_depth       [out] Required queue depth (frames)
 * @param avg_wait_ms       [out] Average waiting time (milliseconds)
 * @return                  FBG_OK on success, error if λ ≥ μ (unstable)
 *
 * Complexity: O(1)
 * Reference: Kleinrock, Queueing Systems, Vol.1 — Little''s Law
 */
fbg_error_t fbg_queue_dimension_littles_law(double arrival_rate_fps,
                                             double service_rate_fps,
                                             uint32_t *queue_depth,
                                             double *avg_wait_ms);

/**
 * Compute gateway throughput bound (L4: Shannon-Hartley applied to fieldbus).
 *
 * Theoretical max throughput: C = B * log2(1 + SNR)
 * Where B = bandwidth (baud rate), SNR = signal-to-noise ratio (linear)
 *
 * For industrial environments, typical SNR = 20-40 dB (voltage levels well above noise).
 * Profibus RS-485 at 12 Mbps: SNR ≈ 30 dB → C ≈ 12e6 * log2(1+1000) ≈ 120 Mbps theoretical.
 * Practical throughput is 60-80% of theoretical due to protocol overhead.
 *
 * @param baud_rate   Physical layer symbol rate (symbols/sec)
 * @param snr_db      Signal-to-noise ratio (dB)
 * @param max_tput    [out] Theoretical max throughput (bits/sec)
 * @return            FBG_OK
 *
 * Complexity: O(1)
 * Reference: Shannon, "A Mathematical Theory of Communication", 1948
 */
fbg_error_t fbg_shannon_throughput_bound(uint32_t baud_rate, double snr_db,
                                          double *max_tput);

/**
 * Compute worst-case latency in a token-passing network (PROFIBUS DP).
 *
 * Formula: T_wc = T_token * (N - 1) + T_msg + T_ack
 * Where T_token = token pass time, N = number of stations,
 *       T_msg = message transmission time, T_ack = acknowledgment time
 *
 * @param token_hold_time_us  Token hold time per station (μs)
 * @param num_stations        Number of stations in token ring
 * @param msg_time_us         Message transmission time (μs)
 * @return                    Worst-case latency (μs)
 *
 * Complexity: O(1)
 * Reference: PROFIBUS DP specification, IEC 61158 Type 3
 */
double fbg_token_ring_worst_case_latency(double token_hold_time_us,
                                          uint32_t num_stations,
                                          double msg_time_us);

#ifdef __cplusplus
}
#endif

#endif /* FBG_GATEWAY_H */
