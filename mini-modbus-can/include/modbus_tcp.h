/**
 * @file modbus_tcp.h
 * @brief Modbus TCP/IP Protocol Implementation
 *
 * Reference: MODBUS Messaging on TCP/IP Implementation Guide V1.0b
 *
 * Knowledge Coverage:
 *   L1: MBAP header, TCP framing, port 502
 *   L2: Client/server model vs. master/slave
 *   L4: TCP throughput, Nagle algorithm interactions
 *   L5: MBAP header construction/parsing
 *   L6: End-to-end Modbus TCP transaction
 *   L7: Building automation (BACnet gateway), industrial IoT
 */

#ifndef MODBUS_TCP_H
#define MODBUS_TCP_H

#include "modbus_core.h"
#include <stdint.h>
#include <stddef.h>

/* L1: MBAP Header Constants */
#define MODBUS_TCP_MBAP_SIZE       7
#define MODBUS_TCP_PROTOCOL_ID     0x0000
#define MODBUS_TCP_MAX_ADU         (MODBUS_TCP_MBAP_SIZE + MODBUS_PDU_MAX_SIZE)

/* MBAP Header defined in modbus_core.h (shared with RTU) */

/* L2: TCP client connection state */
typedef enum {
    MODBUS_TCP_DISCONNECTED    = 0,
    MODBUS_TCP_CONNECTING      = 1,
    MODBUS_TCP_CONNECTED       = 2,
    MODBUS_TCP_WAITING_REPLY   = 3,
    MODBUS_TCP_ERROR           = 4
} modbus_tcp_state_t;

/* L1: Complete TCP ADU */
typedef struct {
    modbus_mbap_header_t mbap;
    modbus_pdu_t         pdu;
} modbus_tcp_adu_t;

/* L2: TCP client context */
typedef struct {
    modbus_tcp_state_t state;
    uint16_t           next_transaction_id;  /* Auto-incremented per request */
    uint32_t           server_ip;            /* IPv4 server address */
    uint16_t           server_port;          /* Default 502 */
    uint32_t           connect_timeout_ms;
    uint32_t           response_timeout_ms;
    uint8_t            retry_count;

    /* L4: Performance metrics */
    uint32_t           transactions_completed;
    uint32_t           transactions_failed;
    uint32_t           total_bytes_sent;
    uint32_t           total_bytes_received;
    double             avg_response_time_ms;
} modbus_tcp_client_t;

/* L1: Well-known port */
#define MODBUS_TCP_DEFAULT_PORT    502
#define MODBUS_TCP_MAX_RETRIES     3
#define MODBUS_TCP_DEFAULT_TIMEOUT 1000

/* ============================================================
 * L4: Fundamental Laws — TCP Throughput Analysis
 * ============================================================ */

/**
 * @brief Estimate Modbus TCP effective throughput
 * L4: Accounts for TCP/IP overhead (Ethernet 14B + IP 20B + TCP 20B = 54B)
 *     plus MBAP header (7B) and ACK overhead.
 *
 * @param link_speed_mbps   Ethernet link speed (10/100/1000)
 * @param avg_pdu_bytes     Average PDU size in bytes
 * @param max_concurrent    Max concurrent transactions
 * @return Effective Modbus data throughput in kbps
 */
double modbus_tcp_throughput(double link_speed_mbps, uint16_t avg_pdu_bytes,
                             uint8_t max_concurrent);

/**
 * @brief Nagle algorithm interaction analysis
 * L4: Nagle''s algorithm can delay small Modbus TCP packets up to 200ms.
 *     Returns recommended TCP_NODELAY setting for given PDU size.
 *
 * @param avg_pdu_bytes Average PDU size
 * @return true if TCP_NODELAY should be set (disable Nagle)
 */
bool modbus_tcp_nagle_recommendation(uint16_t avg_pdu_bytes);

/* ============================================================
 * L5: Algorithms — MBAP/TCP Frame Operations
 * ============================================================ */

void modbus_tcp_client_init(modbus_tcp_client_t *client,
                            uint32_t server_ip, uint16_t server_port);

/** Build MBAP header with auto-incremented transaction ID */
int modbus_tcp_build_mbap(modbus_tcp_client_t *client,
                          modbus_mbap_header_t *mbap,
                          uint8_t unit_id, uint16_t pdu_length);

/** Build complete TCP ADU from MBAP + PDU */
int modbus_tcp_build_adu(modbus_tcp_client_t *client,
                         modbus_tcp_adu_t *adu,
                         uint8_t unit_id, const modbus_pdu_t *pdu);

/** Parse received TCP bytes into ADU */
int modbus_tcp_parse_adu(const uint8_t *raw_bytes, size_t length,
                         modbus_tcp_adu_t *adu);

/** Serialize TCP ADU to byte buffer for transmission */
int modbus_tcp_serialize_adu(const modbus_tcp_adu_t *adu,
                             uint8_t *buffer, size_t bufsize);

/** Validate MBAP header integrity */
bool modbus_tcp_validate_mbap(const modbus_mbap_header_t *mbap);

/* ============================================================
 * L6: Canonical Problems — TCP Transactions
 * ============================================================ */

/**
 * @brief Perform Modbus TCP read holding registers transaction
 * L6: End-to-end TCP transaction simulation
 */
int modbus_tcp_read_holding_regs(modbus_tcp_client_t *client,
                                 uint8_t unit_id,
                                 uint16_t start_addr, uint16_t num_regs,
                                 modbus_slave_t *slave,
                                 uint16_t *values);

/** Modbus TCP write multiple registers transaction (L6) */
int modbus_tcp_write_multiple_regs(modbus_tcp_client_t *client,
                                   uint8_t unit_id,
                                   uint16_t start_addr, uint16_t num_regs,
                                   const uint16_t *values,
                                   modbus_slave_t *slave);

/* ============================================================
 * L7: Applications — Building Automation Device Profile
 * ============================================================ */

/**
 * @brief BACnet-to-Modbus gateway temperature sensor mapping
 * L7 Application: Building automation interoperability (ISO 16484)
 *
 * Maps BACnet AnalogInput objects to Modbus input registers.
 * BACnet Object_Identifier → Modbus register address.
 */
void modbus_tcp_bacnet_temp_map(uint16_t bacnet_instance,
                                uint16_t *modbus_reg_addr,
                                double *scale_factor, double *offset);

#endif /* MODBUS_TCP_H */
