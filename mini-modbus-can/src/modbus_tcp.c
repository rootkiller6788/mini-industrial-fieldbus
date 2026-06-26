/**
 * @file modbus_tcp.c
 * @brief Modbus TCP/IP Protocol Implementation
 *
 * Reference: MODBUS Messaging on TCP/IP Implementation Guide V1.0b
 *
 * Course Alignment:
 *   Stanford EE359 — TCP/IP performance analysis for industrial networks
 *   MIT 6.003 — Signal integrity at Ethernet physical layer
 *   TU Munich — Industrial Ethernet and IIoT protocols
 */

#include "modbus_tcp.h"
#include <string.h>
#include <math.h>

/* =========================================================================
 * L4: Fundamental Laws — TCP Throughput Analysis
 * ========================================================================= */

/**
 * Modbus TCP throughput estimation (L4: Shannon capacity applied to TCP/IP).
 *
 * Overhead per Modbus TCP transaction over Ethernet:
 *   Ethernet header:           14 bytes
 *   IP header (min):           20 bytes
 *   TCP header (min):          20 bytes
 *   MBAP header:               7 bytes
 *   TCP ACK (reverse, min):    54 bytes
 *   Total per-transaction overhead: ~115 bytes
 *
 * Effective data: PDU payload only.
 * Efficiency = (PDU_data) / (PDU_data + 115) at best.
 */
double modbus_tcp_throughput(double link_speed_mbps, uint16_t avg_pdu_bytes,
                             uint8_t max_concurrent)
{
    if (link_speed_mbps <= 0.0) return 0.0;
    if (max_concurrent == 0) max_concurrent = 1;

    /* Per-frame overhead (Ethernet 14 + IP 20 + TCP 20 + MBAP 7 = 61) */
    const double frame_overhead = 61.0;
    /* TCP ACK overhead (Ethernet 14 + IP 20 + TCP 20 = 54) */
    const double ack_overhead = 54.0;

    double total_bits_per_transaction = ((double)avg_pdu_bytes + frame_overhead + ack_overhead) * 8.0;
    double data_bits = (double)(avg_pdu_bytes * 8);

    /* Effective throughput with packing: multiple concurrent transactions
     * fill the TCP window, reducing ACK overhead proportionally */
    double transactions_per_second = (link_speed_mbps * 1.0e6) / total_bits_per_transaction;
    double effective_bps = transactions_per_second * data_bits * (double)max_concurrent;

    return effective_bps / 1000.0;  /* Return in kbps */
}

/**
 * Nagle algorithm interaction (L4: TCP_NODELAY analysis).
 *
 * Nagle's algorithm: TCP delays small packets to combine them.
 *   - If previous ACK not received, buffer up to MSS
 *   - Modbus TCP requests are typically <100 bytes (well below 1460 MSS)
 *   - Nagle can add 200ms delay to Modbus transactions
 *
 * Recommendation: disable Nagle (set TCP_NODELAY) for Modbus TCP
 * when avg PDU < MSS/2, which covers virtually all Modbus use cases.
 */
bool modbus_tcp_nagle_recommendation(uint16_t avg_pdu_bytes)
{
    /* MSS typically 1460 bytes. If PDU < 730, Nagle will cause unwanted delays. */
    (void)avg_pdu_bytes;
    return true;  /* Modbus PDUs are always small → always recommend NODELAY */
}

/* =========================================================================
 * L5: Algorithms — Client Operations
 * ========================================================================= */

void modbus_tcp_client_init(modbus_tcp_client_t *client,
                            uint32_t server_ip, uint16_t server_port)
{
    if (!client) return;
    memset(client, 0, sizeof(modbus_tcp_client_t));
    client->state = MODBUS_TCP_DISCONNECTED;
    client->server_ip = server_ip;
    client->server_port = (server_port == 0) ? MODBUS_TCP_DEFAULT_PORT : server_port;
    client->connect_timeout_ms = MODBUS_TCP_DEFAULT_TIMEOUT;
    client->response_timeout_ms = MODBUS_TCP_DEFAULT_TIMEOUT;
    client->retry_count = MODBUS_TCP_MAX_RETRIES;
    client->next_transaction_id = 1;
}

int modbus_tcp_build_mbap(modbus_tcp_client_t *client,
                          modbus_mbap_header_t *mbap,
                          uint8_t unit_id, uint16_t pdu_length)
{
    if (!client || !mbap) return -1;

    /* MBAP header format (7 bytes):
     *   Bytes 0-1: Transaction Identifier (echoed by server)
     *   Bytes 2-3: Protocol Identifier (always 0x0000 for Modbus)
     *   Bytes 4-5: Length = UID (1) + PDU length in bytes
     *   Byte 6:    Unit Identifier (slave address)
     */
    mbap->transaction_id = client->next_transaction_id++;
    mbap->protocol_id = MODBUS_TCP_PROTOCOL_ID;
    mbap->length = (uint16_t)(1 + pdu_length);  /* UID + PDU */
    mbap->unit_id = unit_id;

    return 0;
}

int modbus_tcp_build_adu(modbus_tcp_client_t *client,
                         modbus_tcp_adu_t *adu,
                         uint8_t unit_id, const modbus_pdu_t *pdu)
{
    if (!client || !adu || !pdu) return -1;

    uint16_t pdu_len = pdu->data_length + 1;  /* FC + data */
    if (modbus_tcp_build_mbap(client, &adu->mbap, unit_id, pdu_len) != 0)
        return -1;

    memcpy(&adu->pdu, pdu, sizeof(modbus_pdu_t));
    return 0;
}

int modbus_tcp_parse_adu(const uint8_t *raw_bytes, size_t length,
                         modbus_tcp_adu_t *adu)
{
    if (!raw_bytes || !adu || length < MODBUS_TCP_MBAP_SIZE + 1)
        return -1;

    /* Parse MBAP header (7 bytes) */
    adu->mbap.transaction_id = (uint16_t)((raw_bytes[0] << 8) | raw_bytes[1]);
    adu->mbap.protocol_id    = (uint16_t)((raw_bytes[2] << 8) | raw_bytes[3]);
    adu->mbap.length         = (uint16_t)((raw_bytes[4] << 8) | raw_bytes[5]);
    adu->mbap.unit_id        = raw_bytes[6];

    /* Validate MBAP */
    if (!modbus_tcp_validate_mbap(&adu->mbap))
        return -1;

    /* Parse PDU from remaining bytes */
    size_t pdu_len = length - MODBUS_TCP_MBAP_SIZE;
    if (modbus_pdu_parse(raw_bytes + MODBUS_TCP_MBAP_SIZE, pdu_len, &adu->pdu) != 0)
        return -1;

    return 0;
}

int modbus_tcp_serialize_adu(const modbus_tcp_adu_t *adu,
                             uint8_t *buffer, size_t bufsize)
{
    if (!adu || !buffer) return -1;

    size_t total_len = (size_t)(MODBUS_TCP_MBAP_SIZE + 1 + adu->pdu.data_length);
    if (total_len > bufsize) return -1;

    /* MBAP header */
    buffer[0] = (uint8_t)(adu->mbap.transaction_id >> 8);
    buffer[1] = (uint8_t)(adu->mbap.transaction_id & 0xFF);
    buffer[2] = (uint8_t)(adu->mbap.protocol_id >> 8);
    buffer[3] = (uint8_t)(adu->mbap.protocol_id & 0xFF);
    buffer[4] = (uint8_t)(adu->mbap.length >> 8);
    buffer[5] = (uint8_t)(adu->mbap.length & 0xFF);
    buffer[6] = adu->mbap.unit_id;

    /* PDU */
    buffer[7] = adu->pdu.function_code;
    if (adu->pdu.data_length > 0) {
        memcpy(buffer + 8, adu->pdu.data, adu->pdu.data_length);
    }

    return (int)total_len;
}

bool modbus_tcp_validate_mbap(const modbus_mbap_header_t *mbap)
{
    if (!mbap) return false;
    /* Protocol ID must be 0x0000 for Modbus */
    if (mbap->protocol_id != 0x0000) return false;
    /* Length must be >= 1 (at minimum UID byte) */
    if (mbap->length < 1) return false;
    return true;
}

/* =========================================================================
 * L6: Canonical Problems — TCP Transactions
 * ========================================================================= */

int modbus_tcp_read_holding_regs(modbus_tcp_client_t *client,
                                 uint8_t unit_id,
                                 uint16_t start_addr, uint16_t num_regs,
                                 modbus_slave_t *slave,
                                 uint16_t *values)
{
    (void)unit_id;  /* Used in real TCP: included in MBAP header */
    if (!client || !slave || !values) return -1;
    if (num_regs < 1 || num_regs > MODBUS_MAX_READ_HOLDING_REGISTERS) return -1;

    /* Build request PDU */
    modbus_pdu_t req_pdu;
    modbus_pdu_init(&req_pdu);
    uint8_t req_data[4];
    req_data[0] = (uint8_t)(start_addr >> 8);
    req_data[1] = (uint8_t)(start_addr & 0xFF);
    req_data[2] = (uint8_t)(num_regs >> 8);
    req_data[3] = (uint8_t)(num_regs & 0xFF);
    modbus_pdu_build_request(&req_pdu, MODBUS_FC_READ_HOLDING_REGISTERS, req_data, 4);

    /* Process through slave */
    modbus_pdu_t resp_pdu;
    int result = modbus_process_request(slave, &req_pdu, &resp_pdu);

    client->transactions_completed++;
    client->total_bytes_sent += 7 + 5;  /* MBAP + PDU */
    client->total_bytes_received += 7 + 2 + num_regs * 2;

    if (result != 0) {
        client->transactions_failed++;
        return result;
    }

    /* Extract register values from response */
    if (resp_pdu.data_length >= 2) {
        uint8_t byte_count = resp_pdu.data[0];
        for (uint16_t i = 0; i < num_regs && i * 2 < byte_count; i++) {
            values[i] = (uint16_t)((resp_pdu.data[1 + i * 2] << 8) |
                                    resp_pdu.data[1 + i * 2 + 1]);
        }
    }

    return 0;
}

int modbus_tcp_write_multiple_regs(modbus_tcp_client_t *client,
                                   uint8_t unit_id,
                                   uint16_t start_addr, uint16_t num_regs,
                                   const uint16_t *values,
                                   modbus_slave_t *slave)
{
    (void)unit_id;  /* Used in real TCP: included in MBAP header */
    if (!client || !slave || !values) return -1;
    if (num_regs < 1 || num_regs > MODBUS_MAX_WRITE_MULTIPLE_REGISTERS) return -1;

    /* Build request PDU for FC 0x10 */
    modbus_pdu_t req_pdu;
    modbus_pdu_init(&req_pdu);
    uint8_t req_data[5 + MODBUS_MAX_WRITE_MULTIPLE_REGISTERS * 2];
    req_data[0] = (uint8_t)(start_addr >> 8);
    req_data[1] = (uint8_t)(start_addr & 0xFF);
    req_data[2] = (uint8_t)(num_regs >> 8);
    req_data[3] = (uint8_t)(num_regs & 0xFF);
    req_data[4] = (uint8_t)(num_regs * 2);
    for (uint16_t i = 0; i < num_regs; i++) {
        req_data[5 + i * 2]     = (uint8_t)(values[i] >> 8);
        req_data[5 + i * 2 + 1] = (uint8_t)(values[i] & 0xFF);
    }
    modbus_pdu_build_request(&req_pdu, MODBUS_FC_WRITE_MULTIPLE_REGISTERS,
                             req_data, (uint16_t)(5 + num_regs * 2));

    modbus_pdu_t resp_pdu;
    int result = modbus_process_request(slave, &req_pdu, &resp_pdu);

    client->transactions_completed++;
    if (result != 0) client->transactions_failed++;
    return result;
}

/* =========================================================================
 * L7: Applications — BACnet to Modbus Mapping (Building Automation)
 *
 * ISO 16484-5 (BACnet) defines standard object types for building automation.
 * Common mappings:
 *   BACnet AnalogInput (AI) → Modbus Input Register
 *   BACnet AnalogOutput (AO) → Modbus Holding Register
 *   BACnet BinaryInput (BI) → Modbus Discrete Input
 *   BACnet BinaryOutput (BO) → Modbus Coil
 *
 * Temperature sensor example:
 *   BACnet instance 0 → Modbus IR 0x0000, °F to °C conversion
 *   BACnet instance 1 → Modbus IR 0x0002, humidity 0-100%
 * ========================================================================= */

void modbus_tcp_bacnet_temp_map(uint16_t bacnet_instance,
                                uint16_t *modbus_reg_addr,
                                double *scale_factor, double *offset)
{
    if (!modbus_reg_addr || !scale_factor || !offset) return;

    /* Simple linear mapping: each BACnet instance → 2 Modbus registers apart */
    *modbus_reg_addr = (uint16_t)(bacnet_instance * 2);

    /* Temperature conversion: BACnet uses °F, Modbus map uses °C
     * °C = (°F - 32) * 5/9
     * Modbus_value = BACnet_value * scale + offset */
    *scale_factor = 5.0 / 9.0;
    *offset = -32.0 * 5.0 / 9.0;
}
