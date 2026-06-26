/**
 * @file fbg_gateway.c
 * @brief Gateway routing, protocol conversion, frame processing (L4/L5/L6)
 *
 * L4: Little''s Law for queue dimensioning, Shannon-Hartley throughput bound,
 *     Token ring worst-case latency analysis
 * L5: Hash-based routing table lookup, Modbus RTU ↔ TCP conversion
 * L6: Full gateway frame processing pipeline (store-and-forward)
 *
 * Reference: Tanenbaum, Computer Networks; Kleinrock, Queueing Systems
 *            IEC 61158; MODBUS Messaging on TCP/IP V1.0b
 */

#include "fbg_gateway.h"
#include "fbg_queue.h"
#include <string.h>
#include <math.h>

/*===========================================================================
 * L5: Routing Table — Hash-Based Lookup
 *===========================================================================*/

void fbg_routing_table_init(fbg_routing_table_t *table)
{
    if (!table) return;
    memset(table, 0, sizeof(*table));
    /* Initialize hash table with sentinel value 0xFF (no route) */
    memset(table->hash_table, 0xFF, sizeof(table->hash_table));
}

fbg_error_t fbg_route_add(fbg_routing_table_t *table,
                           const fbg_route_entry_t *route)
{
    if (!table || !route) return FBG_ERR_PARAM_INVALID;
    if (table->count >= FBG_MAX_ROUTES) return FBG_ERR_BUFFER_OVERFLOW;
    if (route->src_bus >= FBG_BUS_COUNT || route->dst_bus >= FBG_BUS_COUNT) {
        return FBG_ERR_UNKNOWN_PROTOCOL;
    }

    uint8_t idx = table->count;
    table->entries[idx] = *route;
    table->entries[idx].route_id = idx;

    /* Update hash table for each address in source range
     * Hash function: h(addr) = addr % 256 (simple modulo hash)
     * Open addressing with linear probing for collision resolution */
    for (uint8_t addr = route->src_addr_start; addr <= route->src_addr_end; addr++) {
        uint8_t hash = addr;
        /* Linear probe up to 3 slots */
        for (int probe = 0; probe < 3; probe++) {
            uint8_t slot = (uint8_t)((hash + probe) & 0xFF);
            if (table->hash_table[slot] == 0xFF) {
                table->hash_table[slot] = idx;
                break;
            }
        }
    }

    table->count++;
    return FBG_OK;
}

fbg_error_t fbg_route_remove(fbg_routing_table_t *table, uint8_t route_id)
{
    if (!table) return FBG_ERR_PARAM_INVALID;
    if (route_id >= table->count) return FBG_ERR_ROUTE_NOT_FOUND;

    /* Clear hash table entries pointing to this route */
    for (int i = 0; i < 256; i++) {
        if (table->hash_table[i] == route_id) {
            table->hash_table[i] = 0xFF;
        }
    }

    /* Compact the array: shift remaining entries */
    for (uint8_t i = route_id; i < table->count - 1; i++) {
        table->entries[i] = table->entries[i + 1];
        table->entries[i].route_id = i;
    }

    table->count--;
    memset(&table->entries[table->count], 0, sizeof(fbg_route_entry_t));

    /* Rebuild hash table for shifted entries */
    for (uint8_t i = route_id; i < table->count; i++) {
        const fbg_route_entry_t *re = &table->entries[i];
        for (uint8_t addr = re->src_addr_start; addr <= re->src_addr_end; addr++) {
            for (int probe = 0; probe < 3; probe++) {
                uint8_t slot = (uint8_t)((addr + probe) & 0xFF);
                if (table->hash_table[slot] == 0xFF ||
                    table->hash_table[slot] >= i) {
                    table->hash_table[slot] = i;
                    break;
                }
            }
        }
    }

    return FBG_OK;
}

fbg_error_t fbg_route_lookup(const fbg_routing_table_t *table,
                              fbg_bus_type_t src_bus, uint8_t src_port,
                              uint8_t src_addr,
                              uint8_t *dst_port, uint8_t *dst_addr,
                              fbg_endian_t *endian_conv,
                              uint8_t *proto_map_id)
{
    if (!table || !dst_port || !dst_addr) return FBG_ERR_PARAM_INVALID;

    /* L5: Hash-based lookup with linear probing (O(1) average) */
    uint8_t hash = src_addr;
    for (int probe = 0; probe < 3; probe++) {
        uint8_t slot = (uint8_t)((hash + probe) & 0xFF);
        uint8_t idx = table->hash_table[slot];

        if (idx == 0xFF) continue;  /* Empty slot */
        if (idx >= table->count) continue;  /* Invalid index */

        const fbg_route_entry_t *route = &table->entries[idx];

        /* Verify full match: bus type, port, address range */
        if (route->src_bus == src_bus &&
            route->src_port == src_port &&
            src_addr >= route->src_addr_start &&
            src_addr <= route->src_addr_end &&
            route->enabled) {

            *dst_port     = route->dst_port;
            *dst_addr     = route->dst_addr_base + (src_addr - route->src_addr_start);
            *endian_conv  = route->endian_conv;
            *proto_map_id = route->proto_map_id;
            return FBG_OK;
        }
    }

    /* Fallback: linear search through all routes */
    for (uint8_t i = 0; i < table->count; i++) {
        const fbg_route_entry_t *route = &table->entries[i];
        if (route->src_bus == src_bus &&
            route->src_port == src_port &&
            src_addr >= route->src_addr_start &&
            src_addr <= route->src_addr_end &&
            route->enabled) {

            *dst_port     = route->dst_port;
            *dst_addr     = route->dst_addr_base + (src_addr - route->src_addr_start);
            *endian_conv  = route->endian_conv;
            *proto_map_id = route->proto_map_id;
            return FBG_OK;
        }
    }

    return FBG_ERR_ROUTE_NOT_FOUND;
}

void fbg_routing_table_clear(fbg_routing_table_t *table)
{
    if (!table) return;
    fbg_routing_table_init(table);
}

/*===========================================================================
 * L6: Gateway Instance — Initialization and Management
 *===========================================================================*/

fbg_error_t fbg_gateway_init(fbg_gateway_t *gw, const fbg_config_t *config)
{
    if (!gw || !config) return FBG_ERR_PARAM_INVALID;

    memset(gw, 0, sizeof(*gw));
    gw->config = *config;
    gw->state  = FBG_STATE_IDLE;
    gw->initialized = true;

    /* Initialize QoS */
    fbg_qos_reset(&gw->global_stats);

    /* Initialize routing table */
    fbg_routing_table_init(&gw->routes);

    return FBG_OK;
}

fbg_error_t fbg_gateway_add_port(fbg_gateway_t *gw,
                                  const fbg_port_desc_t *port)
{
    if (!gw || !port) return FBG_ERR_PARAM_INVALID;
    if (!gw->initialized) return FBG_ERR_PARAM_INVALID;
    if (port->port_id >= FBG_MAX_PORT_COUNT) return FBG_ERR_PARAM_INVALID;

    if (gw->ports[port->port_id].enabled) {
        return FBG_ERR_PARAM_INVALID;  /* Port already occupied */
    }

    gw->ports[port->port_id] = *port;
    gw->ports[port->port_id].enabled = true;

    if (port->port_id >= gw->config.port_count) {
        gw->config.port_count = port->port_id + 1;
    }

    return FBG_OK;
}

fbg_error_t fbg_gateway_remove_port(fbg_gateway_t *gw, uint8_t port_id)
{
    if (!gw) return FBG_ERR_PARAM_INVALID;
    if (port_id >= FBG_MAX_PORT_COUNT) return FBG_ERR_PARAM_INVALID;

    gw->ports[port_id].enabled = false;

    /* Remove all routes referencing this port */
    for (uint8_t i = 0; i < gw->routes.count; i++) {
        fbg_route_entry_t *route = &gw->routes.entries[i];
        if (route->src_port == port_id || route->dst_port == port_id) {
            route->enabled = false;
        }
    }

    return FBG_OK;
}

/*===========================================================================
 * L6: Modbus RTU ↔ TCP Protocol Conversion (Canonical Bridge Problem)
 *===========================================================================*/

fbg_error_t fbg_convert_modbus_rtu_to_tcp(const uint8_t *rtu_data,
                                           uint16_t rtu_len,
                                           uint8_t *tcp_out, uint16_t tcp_max,
                                           uint16_t *tcp_len)
{
    if (!rtu_data || !tcp_out || !tcp_len) return FBG_ERR_PARAM_INVALID;
    if (rtu_len < MODBUS_RTU_MIN_FRAME) return FBG_ERR_FRAME_TOO_SHORT;

    /* TCP frame = MBAP(7) + RTU_PDU_without_CRC_without_Addr
     * RTU frame: [Addr(1)] [FC(1)] [Data(n)] [CRC(2)]
     * TCP frame: [MBAP(7)] [FC(1)] [Data(n)]
     * TCP len = 7 + (rtu_len - 3) = rtu_len + 4 */
    uint16_t pdu_data_len = rtu_len - MODBUS_RTU_CRC_LEN - 1;  /* Exclude CRC and addr */
    uint16_t required = MODBUS_TCP_MBAP_LEN + pdu_data_len;

    if (tcp_max < required) return FBG_ERR_BUFFER_OVERFLOW;

    /* Build MBAP header */
    tcp_out[0] = 0x00;  /* Transaction ID HI */
    tcp_out[1] = 0x01;  /* Transaction ID LO */
    tcp_out[2] = 0x00;  /* Protocol ID HI (always 0) */
    tcp_out[3] = 0x00;  /* Protocol ID LO */
    /* MBAP Length = UnitID(1) + FC(1) + Data(n) = pdu_data_len + 1 */
    uint16_t mbap_length = pdu_data_len + 1;
    tcp_out[4] = (uint8_t)(mbap_length >> 8);
    tcp_out[5] = (uint8_t)(mbap_length & 0xFF);
    tcp_out[6] = rtu_data[0];  /* Unit ID = Slave Address */

    /* Copy PDU (FC + data) */
    memcpy(tcp_out + 7, rtu_data + 1, pdu_data_len);

    *tcp_len = required;
    return FBG_OK;
}

fbg_error_t fbg_convert_modbus_tcp_to_rtu(const uint8_t *tcp_data,
                                           uint16_t tcp_len,
                                           uint8_t *rtu_out, uint16_t rtu_max,
                                           uint16_t *rtu_len)
{
    if (!tcp_data || !rtu_out || !rtu_len) return FBG_ERR_PARAM_INVALID;
    if (tcp_len < MODBUS_TCP_MBAP_LEN + 1) return FBG_ERR_FRAME_TOO_SHORT;

    /* Extract PDU: everything after MBAP header */
    uint16_t pdu_len = tcp_len - MODBUS_TCP_MBAP_LEN;
    uint16_t required = 1 + pdu_len + MODBUS_RTU_CRC_LEN;
    /* 1 for slave addr + PDU + 2 for CRC */

    if (rtu_max < required) return FBG_ERR_BUFFER_OVERFLOW;

    /* Slave address = Unit ID from MBAP */
    rtu_out[0] = tcp_data[6];

    /* Copy PDU (FC + data) */
    memcpy(rtu_out + 1, tcp_data + MODBUS_TCP_MBAP_LEN, pdu_len);

    /* Append CRC-16 */
    uint16_t crc = fbg_modbus_rtu_crc16(rtu_out, 1 + pdu_len);
    rtu_out[1 + pdu_len]     = (uint8_t)(crc & 0xFF);
    rtu_out[1 + pdu_len + 1] = (uint8_t)(crc >> 8);

    *rtu_len = required;
    return FBG_OK;
}

/*===========================================================================
 * L5: Data Extraction and Protocol Mapping
 *===========================================================================*/

fbg_error_t fbg_extract_modbus_registers(const modbus_rtu_frame_t *frame,
                                          uint16_t *registers,
                                          uint16_t max_regs,
                                          uint16_t *reg_count)
{
    if (!frame || !registers || !reg_count) return FBG_ERR_PARAM_INVALID;

    uint16_t count = frame->data_len / 2;  /* Each register = 2 bytes */
    if (count > max_regs) count = max_regs;

    for (uint16_t i = 0; i < count; i++) {
        /* Modbus registers are big-endian in the data field */
        uint16_t offset = i * 2;
        registers[i] = fbg_read_be16(frame->data + offset);
    }

    *reg_count = count;
    return FBG_OK;
}

fbg_error_t fbg_build_can_from_universal(const fbg_universal_frame_t *uframe,
                                          can_frame_t *can_out)
{
    if (!uframe || !can_out) return FBG_ERR_PARAM_INVALID;

    memset(can_out, 0, sizeof(*can_out));
    can_out->type = CAN_FRAME_DATA;
    can_out->is_extended = false;

    /* Build CAN identifier from universal frame fields
     * CANopen pre-defined connection set:
     *   11-bit COB-ID = Function_Code(4) + Node_ID(7) */
    uint8_t node_id = uframe->dst_addr & 0x7F;
    uint8_t func_code = uframe->function_code & 0x0F;
    can_out->identifier = ((uint32_t)func_code << 7) | node_id;

    /* Copy payload (max 8 bytes per CAN frame) */
    can_out->data_len = uframe->payload_len;
    if (can_out->data_len > CAN_MAX_DATA_LEN) {
        can_out->data_len = CAN_MAX_DATA_LEN;
    }
    if (can_out->data_len > 0) {
        memcpy(can_out->data, uframe->payload, can_out->data_len);
    }

    return FBG_OK;
}

fbg_error_t fbg_apply_proto_mapping(const fbg_universal_frame_t *src,
                                     const fbg_proto_mapping_t *mapping,
                                     fbg_universal_frame_t *dst)
{
    if (!src || !mapping || !dst) return FBG_ERR_PARAM_INVALID;
    if (!mapping->enabled) return FBG_ERR_CONVERSION_FAILED;

    /* Start with a copy of the source frame */
    memcpy(dst, src, sizeof(*dst));
    dst->src_bus = mapping->src_bus;
    dst->dst_bus = mapping->dst_bus;

    /* Apply endianness conversion to each 16-bit word in payload */
    if (mapping->byte_order == FBG_ENDIAN_BIG &&
        src->src_bus == FBG_BUS_CANOPEN) {
        /* Convert LE → BE: swap each 16-bit word */
        for (uint16_t i = 0; i + 1 < dst->payload_len; i += 2) {
            uint16_t val = fbg_read_le16(dst->payload + i);
            fbg_write_be16(dst->payload + i, val);
        }
    } else if (mapping->byte_order == FBG_ENDIAN_LITTLE &&
               src->src_bus == FBG_BUS_MODBUS_RTU) {
        /* Convert BE → LE: swap each 16-bit word */
        for (uint16_t i = 0; i + 1 < dst->payload_len; i += 2) {
            uint16_t val = fbg_read_be16(dst->payload + i);
            fbg_write_le16(dst->payload + i, val);
        }
    }

    /* Apply scaling to 16-bit register values in payload */
    if (mapping->scale_factor != 1.0 || mapping->offset != 0.0) {
        for (uint16_t i = 0; i + 1 < dst->payload_len; i += 2) {
            uint16_t raw = fbg_read_be16(dst->payload + i);
            uint32_t scaled = fbg_apply_scaling(raw, mapping->scale_factor,
                                                 mapping->offset);
            uint16_t clamped = (scaled > 0xFFFF) ? 0xFFFF : (uint16_t)scaled;
            fbg_write_be16(dst->payload + i, clamped);
        }
    }

    return FBG_OK;
}

/*===========================================================================
 * L6: Main Gateway Frame Processing Pipeline (Store-and-Forward)
 *===========================================================================*/

fbg_error_t fbg_gateway_process_frame(fbg_gateway_t *gw, uint8_t src_port,
                                       const uint8_t *frame_data,
                                       uint16_t frame_len,
                                       fbg_qos_metrics_t *per_frame_stats)
{
    if (!gw || !frame_data) return FBG_ERR_PARAM_INVALID;
    if (src_port >= FBG_MAX_PORT_COUNT) return FBG_ERR_PARAM_INVALID;
    if (!gw->ports[src_port].enabled) return FBG_ERR_PARAM_INVALID;

    /* In production: capture rx_time timestamp here */
    (void)0;  /* Suppress empty statement warning */

    /* Step 1: Validate frame */
    fbg_error_t err = fbg_validate_frame(frame_data, frame_len,
                                          gw->ports[src_port].bus_type);
    if (err != FBG_OK && err != FBG_ERR_CRC_MISMATCH) {
        return err;
    }

    /* Step 2: Parse into universal frame */
    fbg_universal_frame_t uframe;
    err = fbg_parse_universal(frame_data, frame_len, &uframe);
    if (err != FBG_OK && err != FBG_ERR_CRC_MISMATCH) {
        return err;
    }

    /* Step 3: Route — determine destination */
    uint8_t dst_port, dst_addr, proto_map_id;
    fbg_endian_t endian_conv;
    err = fbg_route_lookup(&gw->routes,
                            gw->ports[src_port].bus_type,
                            src_port,
                            uframe.src_addr,
                            &dst_port, &dst_addr,
                            &endian_conv, &proto_map_id);
    if (err != FBG_OK) {
        fbg_qos_update_drop(&gw->global_stats);
        return err;
    }

    /* Step 4: Protocol conversion if needed */
    if (gw->ports[src_port].bus_type != gw->ports[dst_port].bus_type) {
        /* Apply protocol mapping */
        if (proto_map_id < gw->proto_map_count) {
            fbg_universal_frame_t converted;
            err = fbg_apply_proto_mapping(&uframe,
                                           &gw->proto_maps[proto_map_id],
                                           &converted);
            if (err != FBG_OK) return err;
            uframe = converted;
        }

        /* Convert framing (e.g., Modbus RTU → Modbus TCP) */
        if (gw->ports[src_port].bus_type == FBG_BUS_MODBUS_RTU &&
            gw->ports[dst_port].bus_type == FBG_BUS_MODBUS_TCP) {
            uint8_t tcp_buf[FBG_MAX_FRAME_SIZE];
            uint16_t tcp_len;
            err = fbg_convert_modbus_rtu_to_tcp(frame_data, frame_len,
                                                  tcp_buf, sizeof(tcp_buf),
                                                  &tcp_len);
            if (err != FBG_OK) return err;
            /* Update universal frame with TCP data */
            memcpy(uframe.raw_data, tcp_buf, tcp_len);
            uframe.raw_len = tcp_len;
            uframe.dst_bus = FBG_BUS_MODBUS_TCP;
        } else if (gw->ports[src_port].bus_type == FBG_BUS_MODBUS_TCP &&
                   gw->ports[dst_port].bus_type == FBG_BUS_MODBUS_RTU) {
            uint8_t rtu_buf[FBG_MAX_FRAME_SIZE];
            uint16_t rtu_len;
            err = fbg_convert_modbus_tcp_to_rtu(frame_data, frame_len,
                                                  rtu_buf, sizeof(rtu_buf),
                                                  &rtu_len);
            if (err != FBG_OK) return err;
            memcpy(uframe.raw_data, rtu_buf, rtu_len);
            uframe.raw_len = rtu_len;
            uframe.dst_bus = FBG_BUS_MODBUS_RTU;
        }
    }

    uframe.dst_addr = dst_addr;

    /* Step 5: Store in tx buffer for destination port (store-and-forward) */
    if (gw->tx_buffers[dst_port].busy) {
        /* Output port busy — would queue in real implementation */
        fbg_qos_update_drop(&gw->global_stats);
        return FBG_ERR_BUFFER_OVERFLOW;
    }

    gw->tx_buffers[dst_port].busy = true;
    memcpy(gw->tx_buffers[dst_port].buffer, uframe.raw_data, uframe.raw_len);
    gw->tx_buffers[dst_port].buffer_len = uframe.raw_len;

    /* Step 6: Update statistics. In a real deployment, latency_us would be
     * computed from the difference between rx timestamp and current time.
     * For this reference implementation, a static value is used. */
    double latency_us = 0.0;
    fbg_qos_update_forward(&gw->global_stats, latency_us, uframe.raw_len);
    fbg_qos_update_forward(&gw->ports[src_port].stats, latency_us, uframe.raw_len);
    fbg_qos_update_forward(&gw->ports[dst_port].stats, latency_us, uframe.raw_len);

    if (per_frame_stats) {
        fbg_qos_update_forward(per_frame_stats, latency_us, uframe.raw_len);
    }

    gw->state = FBG_STATE_DONE;
    return FBG_OK;
}

void fbg_gateway_tick(fbg_gateway_t *gw, uint32_t elapsed_us)
{
    if (!gw) return;
    (void)elapsed_us;  /* Used in production for timeout tracking */

    /* Flush tx buffers */
    for (uint8_t i = 0; i < gw->config.port_count; i++) {
        if (gw->tx_buffers[i].busy) {
            gw->tx_buffers[i].busy = false;
            gw->tx_buffers[i].buffer_len = 0;
        }
    }
}

void fbg_gateway_get_qos(const fbg_gateway_t *gw, fbg_qos_metrics_t *stats)
{
    if (!gw || !stats) return;
    *stats = gw->global_stats;
}

void fbg_gateway_reset(fbg_gateway_t *gw)
{
    if (!gw) return;
    fbg_routing_table_clear(&gw->routes);
    fbg_qos_reset(&gw->global_stats);
    memset(gw->tx_buffers, 0, sizeof(gw->tx_buffers));
    memset(gw->rx_buffers, 0, sizeof(gw->rx_buffers));
    gw->state = FBG_STATE_IDLE;
}

/*===========================================================================
 * L4: Queue Dimensioning — Little''s Law (Fundamental Law)
 *===========================================================================*/

fbg_error_t fbg_queue_dimension_littles_law(double arrival_rate_fps,
                                             double service_rate_fps,
                                             uint32_t *queue_depth,
                                             double *avg_wait_ms)
{
    if (!queue_depth || !avg_wait_ms) return FBG_ERR_PARAM_INVALID;

    /* Little''s Law: L = λ * W
     * For M/M/1: L = ρ / (1 - ρ), W = 1 / (μ - λ) */

    if (arrival_rate_fps <= 0.0 || service_rate_fps <= 0.0) {
        return FBG_ERR_PARAM_INVALID;
    }

    if (arrival_rate_fps >= service_rate_fps) {
        /* System unstable: λ ≥ μ → infinite queue growth */
        *queue_depth = UINT32_MAX;
        *avg_wait_ms = INFINITY;
        return FBG_ERR_GATEWAY_OVERLOAD;
    }

    double rho = arrival_rate_fps / service_rate_fps;  /* Utilization */
    double L = rho / (1.0 - rho);  /* Average number in system */
    double W = 1.0 / (service_rate_fps - arrival_rate_fps);  /* Avg sojourn (seconds) */

    *queue_depth = (uint32_t)ceil(L);
    *avg_wait_ms = W * 1000.0;  /* Convert to milliseconds */

    return FBG_OK;
}

/*===========================================================================
 * L4: Shannon-Hartley Throughput Bound (Fundamental Law)
 *===========================================================================*/

fbg_error_t fbg_shannon_throughput_bound(uint32_t baud_rate, double snr_db,
                                          double *max_tput)
{
    if (!max_tput) return FBG_ERR_PARAM_INVALID;
    if (baud_rate == 0) return FBG_ERR_PARAM_INVALID;

    /* Shannon-Hartley Theorem: C = B * log2(1 + SNR_linear)
     * Where:
     *   C = channel capacity (bits/sec)
     *   B = bandwidth (Hz) ≈ baud_rate for baseband; ≈ baud_rate/2 for passband
     *   SNR_linear = 10^(SNR_dB / 10) */

    double snr_linear = pow(10.0, snr_db / 10.0);
    double bandwidth = (double)baud_rate / 2.0;  /* Nyquist: B = symbol_rate/2 */

    *max_tput = bandwidth * log2(1.0 + snr_linear);

    return FBG_OK;
}

/*===========================================================================
 * L4: Token Ring Worst-Case Latency (PROFIBUS DP)
 *===========================================================================*/

double fbg_token_ring_worst_case_latency(double token_hold_time_us,
                                          uint32_t num_stations,
                                          double msg_time_us)
{
    if (num_stations == 0) return 0.0;

    /* T_wc = T_token * (N - 1) + T_msg + T_ack
     * Worst case: our station just missed the token, must wait for
     * all other (N-1) stations to transmit their data, plus our own
     * message transmission time.
     *
     * This determines the maximum cycle time for cyclic data exchange
     * in PROFIBUS DP token-passing networks. */

    double worst_case = token_hold_time_us * (double)(num_stations - 1) +
                         msg_time_us + token_hold_time_us;  /* + token hold for ack */

    return worst_case;
}
