/**
 * @file modbus_can_gateway.h
 * @brief Modbus-to-CAN (CANopen) Protocol Gateway
 *
 * This module implements protocol conversion between Modbus RTU/TCP and
 * CANopen, enabling interoperability between legacy Modbus field devices
 * and modern CANopen-based industrial networks.
 *
 * Knowledge Coverage:
 *   L1: Gateway architecture, data mapping tables
 *   L2: Protocol conversion concepts, routing
 *   L3: Address translation mathematics (Modbus register ↔ CANopen OD)
 *   L5: Gateway engine algorithm (request dispatch + conversion)
 *   L6: Gateway bridging (Modbus read → CAN SDO upload)
 *   L7: Industrial automation integration (factory floor, building automation)
 *   L8: CAN FD gateway, time-triggered routing
 */

#ifndef MODBUS_CAN_GATEWAY_H
#define MODBUS_CAN_GATEWAY_H

#include "modbus_core.h"
#include "modbus_rtu.h"
#include "modbus_tcp.h"
#include "can_core.h"
#include "canopen.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* =========================================================================
 * L1: Definitions — Gateway Architecture
 * ========================================================================= */

/** Gateway direction */
typedef enum {
    GW_DIR_MODBUS_TO_CAN = 0,  /**< Modbus request → CANopen operation */
    GW_DIR_CAN_TO_MODBUS = 1   /**< CANopen data → Modbus register update */
} gw_direction_t;

/** Gateway operation status */
typedef enum {
    GW_STATUS_IDLE           = 0,
    GW_STATUS_PROCESSING     = 1,
    GW_STATUS_SUCCESS        = 2,
    GW_STATUS_ERROR_TIMEOUT  = 3,
    GW_STATUS_ERROR_PROTOCOL = 4,
    GW_STATUS_ERROR_ROUTING  = 5
} gw_status_t;

/**
 * @brief Registration mapping: Modbus register ↔ CANopen OD entry
 * L1: Core definition — the bridge between two address spaces.
 */
typedef struct {
    /* Modbus side */
    modbus_table_t     mb_table;      /**< Modbus table type */
    uint16_t           mb_addr;       /**< Modbus start address */
    uint16_t           mb_count;      /**< Number of consecutive Modbus items */

    /* CANopen side */
    uint8_t            co_node_id;    /**< Target CANopen Node-ID */
    uint16_t           co_od_index;   /**< CANopen OD index */
    uint8_t            co_od_subindex;/**< CANopen OD sub-index */

    /* Data conversion */
    double             scale;         /**< Scaling factor: CAN = Modbus * scale + offset */
    double             offset;
    bool               swap_bytes;    /**< Endianness conversion */
    uint8_t             direction;     /**< gw_direction_t: allowed direction(s) */

    char                label[32];    /**< Human-readable label for this mapping */
} gw_mapping_entry_t;

/* =========================================================================
 * L1: Definitions — Gateway Context
 * ========================================================================= */

/** Maximum number of mapping entries in gateway */
#define GW_MAX_MAPPINGS 256

/** Gateway statistics */
typedef struct {
    uint32_t modbus_to_can_count;
    uint32_t can_to_modbus_count;
    uint32_t success_count;
    uint32_t timeout_count;
    uint32_t protocol_error_count;
    uint32_t routing_error_count;
    uint32_t total_bytes_forwarded;
    uint32_t max_latency_us;
    uint32_t min_latency_us;
    double   avg_latency_us;
    uint32_t uptime_seconds;
} gw_statistics_t;

/**
 * @brief Modbus-CAN Gateway Context
 * L2: Encapsulates all state for protocol conversion.
 */
typedef struct {
    /* Sub-modules */
    modbus_rtu_master_t  mb_master;    /**< Modbus RTU master interface */
    modbus_tcp_client_t  mb_tcp_client;/**< Modbus TCP client interface (optional) */
    co_node_t            co_node;      /**< CANopen node (for CAN communication) */
    can_node_t          *can_dev;      /**< Direct CAN device (alias) */

    /* Mapping table */
    gw_mapping_entry_t   mappings[GW_MAX_MAPPINGS];
    uint16_t             mapping_count;

    /* Gateway state */
    gw_status_t          status;
    bool                 running;
    bool                 tcp_enabled;  /**< true = TCP, false = RTU */

    /* Statistics */
    gw_statistics_t      stats;

    /* Routing policy */
    uint8_t              default_co_node;  /**< Default CANopen target if not in mapping */
    uint32_t             transaction_timeout_ms;
} gw_context_t;

/* =========================================================================
 * L3: Math Structures — Address Translation
 * ========================================================================= */

/**
 * @brief Translate Modbus register address to CANopen OD index
 * L3: Mathematical structure — address space mapping
 *
 * Default mapping function:
 *   MB coil 0x0000-0xFFFF → CANopen OD 0x6000+ with sub-index encoding
 *   MB holding reg 0x0000-0xFFFF → CANopen OD 0x2000+ (manufacturer area)
 *
 * This function implements a direct linear mapping or uses the mapping table.
 *
 * @param mb_table    Modbus table type
 * @param mb_addr     Modbus address
 * @param co_index    Output: CANopen OD index
 * @param co_subindex Output: CANopen OD sub-index
 * @return 0 if mapping found, -1 if not mappable
 */
int gw_translate_mb_to_co(modbus_table_t mb_table, uint16_t mb_addr,
                          uint16_t *co_index, uint8_t *co_subindex);

/**
 * @brief Compute data conversion with scaling
 * L3: CAN_value = Modbus_value * scale + offset
 *
 * @param mb_value    Modbus register value (uint16)
 * @param scale       Multiplicative factor
 * @param offset      Additive offset
 * @return Scaled CANopen value
 */
uint32_t gw_scale_value(uint16_t mb_value, double scale, double offset);

/**
 * @brief Reverse scale: Modbus_value = (CAN_value - offset) / scale
 * L3: Inverse scaling for CAN→Modbus direction
 */
uint16_t gw_unscale_value(uint32_t co_value, double scale, double offset);

/* =========================================================================
 * L5: Algorithms — Gateway Engine
 * ========================================================================= */

void gw_init(gw_context_t *gw);

/** Add a mapping entry. Returns 0 on success. */
int gw_add_mapping(gw_context_t *gw, const gw_mapping_entry_t *entry);

/** Find mapping entry for given Modbus table + address. Returns index or -1. */
int gw_find_mapping(const gw_context_t *gw, modbus_table_t table, uint16_t addr);

/** Remove a mapping entry. Returns 0 on success. */
int gw_remove_mapping(gw_context_t *gw, uint16_t mapping_idx);

/* =========================================================================
 * L6: Canonical Problems — Gateway Transactions
 * ========================================================================= */

/**
 * @brief Execute Modbus-to-CANopen bridge: read Modbus register → write CANopen OD
 * L6: Canonical problem — the fundamental gateway operation
 *
 * Sequence:
 *   1. Look up mapping for (mb_table, mb_addr)
 *   2. Read value from Modbus slave
 *   3. Scale value per mapping
 *   4. Write scaled value to CANopen object dictionary via SDO
 *   5. Return status
 *
 * @param gw        Gateway context
 * @param entry_idx Mapping entry index to execute
 * @return gw_status_t result
 */
gw_status_t gw_mb_to_co_bridge(gw_context_t *gw, uint16_t entry_idx,
                               modbus_slave_t *mb_slave);

/**
 * @brief Execute CANopen-to-Modbus bridge: read CANopen OD → write Modbus register
 * L6: Reverse direction for sensor data flowing into Modbus SCADA
 */
gw_status_t gw_co_to_mb_bridge(gw_context_t *gw, uint16_t entry_idx,
                               modbus_slave_t *mb_slave);

/**
 * @brief Execute all mapped Modbus→CANopen bridges in batch
 * L6: Bulk conversion — typical for periodic SCADA polling
 */
int gw_poll_all_mb_to_co(gw_context_t *gw, modbus_slave_t *mb_slave);

/**
 * @brief Gateway diagnostic: verify all mapped CANopen nodes are alive
 * L6: Uses heartbeat to check CANopen node reachability
 */
int gw_diagnostic_heartbeat_check(gw_context_t *gw, uint8_t *dead_nodes,
                                  uint8_t *dead_count);

/* =========================================================================
 * L7: Applications — Industrial Integration Scenarios
 * ========================================================================= */

/**
 * @brief Configure gateway for factory floor integration
 * L7 Application: PLC (Modbus) ↔ Servo Drive (CANopen CiA 402)
 *
 * Pre-configures mappings for typical factory automation:
 *   - Modbus HR 0x0000 → CANopen Controlword (0x6040)
 *   - Modbus HR 0x0001 → CANopen Target Position (0x607A)
 *   - Modbus IR 0x0000 ← CANopen Statusword (0x6041)
 *   - Modbus IR 0x0001 ← CANopen Actual Velocity (0x606C)
 */
int gw_profile_factory_floor(gw_context_t *gw);

/**
 * @brief Configure gateway for building automation integration
 * L7 Application: BACnet/Modbus HVAC controller ↔ CANopen sensors
 *
 * Maps temperature/humidity sensors on CANopen to Modbus registers
 * for building management system (BMS) SCADA integration.
 *
 * Typical Modbus register layout for HVAC:
 *   HR 0x0000: Room temperature setpoint (BACnet AV 0)
 *   IR 0x0000: Actual room temperature (CANopen analog input)
 *   IR 0x0001: Actual humidity (CANopen analog input)
 *   HR 0x0002: Fan speed command
 */
int gw_profile_building_automation(gw_context_t *gw);

/* =========================================================================
 * L8: Advanced Topics — CAN FD Gateway
 * ========================================================================= */

/**
 * @brief Estimate CAN FD (Flexible Data Rate) throughput improvement for gateway
 * L8: Advanced Topic — CAN FD supports up to 64 bytes payload at up to 8 Mbps.
 *
 * CAN FD can carry 8 Modbus registers (16 bytes) in a single frame,
 * vs. classic CAN which needs 2 frames (8 bytes each).
 *
 * @param mb_regs_per_transaction Average Modbus registers per transaction
 * @return Throughput improvement factor (CAN FD vs classic CAN)
 */
double gw_canfd_improvement_factor(uint16_t mb_regs_per_transaction);

/**
 * @brief Check if CAN FD would be beneficial for given gateway mapping table
 * L8: Advanced Topic — heuristic analysis
 *
 * @param gw Gateway context with populated mappings
 * @return true if CAN FD is recommended
 */
bool gw_recommends_canfd(const gw_context_t *gw);

/* =========================================================================
 * Utility Functions
 * ========================================================================= */

const char *gw_status_name(gw_status_t status);

void gw_stats_reset(gw_statistics_t *stats);

/** Print gateway statistics summary (L6: diagnostic output) */
void gw_stats_print(const gw_statistics_t *stats);

#endif /* MODBUS_CAN_GATEWAY_H */
