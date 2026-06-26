#include "ethercat_profinet.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ── L1: PROFINET Device Initialization ───────────────────────────────── */
int pn_device_init(pn_device_t *dev, const char *station_name, const uint8_t *mac, pn_device_role_t role, pn_conformance_class_t cc) {
    if (!dev || !station_name || !mac) return -1;
    memset(dev, 0, sizeof(*dev));
    strncpy(dev->station_name, station_name, 255);
    dev->station_name[255] = '\0';
    memcpy(dev->mac_addr, mac, 6);
    dev->role = role;
    dev->cc = cc;
    dev->device_state = PN_STATE_NO_DEVICE_NAME;
    dev->ar_state = 0;
    dev->send_clock_factor = 32;
    dev->reduction_ratio = 1;
    dev->watchdog_factor = 3;
    dev->data_hold_ms = 100;
    dev->api = 0;
    dev->num_slots = 0;
    dev->slot_ids = NULL;
    return 0;
}

void pn_device_free(pn_device_t *dev) {
    if (dev) { free(dev->slot_ids); memset(dev, 0, sizeof(*dev)); }
}

int pn_device_set_ip(pn_device_t *dev, const uint8_t *ip, const uint8_t *mask, const uint8_t *gateway) {
    if (!dev || !ip || !mask || !gateway) return -1;
    memcpy(dev->ip_addr, ip, 4);
    memcpy(dev->subnet_mask, mask, 4);
    memcpy(dev->gateway, gateway, 4);
    return 0;
}

/* ── L2: PROFINET RT Frame Build ────────────────────────────────────────
 * Builds a PROFINET Real-Time frame:
 *   DA(6) + SA(6) + VLAN_TPID(2) + VLAN_TCI(2) + ET(2)=0x8892 + FrameID(2) + Data + Status(4) + FCS(4)
 * VLAN priority: PCP=6 for RT, PCP=5 for IRT, VID=0
 * Cycle counter is embedded in the status field at the end
 * @param dst_mac      Destination MAC
 * @param src_mac      Source MAC
 * @param frame_id     PROFINET Frame ID (e.g., RTC_1 = 0x8000)
 * @param io_data      I/O payload
 * @param io_len       Payload length in bytes
 * @param cycle_counter Current cycle number
 * @param frame_out    Output frame buffer
 * @param frame_len    Output: actual frame length
 * @param max_frame_len Maximum allowed frame length
 * @return 0 on success, -1 on overflow
 */
int pn_rt_frame_build(const uint8_t *dst_mac, const uint8_t *src_mac, uint16_t frame_id, const uint8_t *io_data, size_t io_len, uint16_t cycle_counter, uint8_t *frame_out, size_t *frame_len, size_t max_frame_len) {
    if (!dst_mac || !src_mac || !frame_out || !frame_len) return -1;
    /* Frame: DA(6)+SA(6)+VLAN(4)+ET(2)+FrameID(2)+APDU(data+status_4)+FCS(4) = 14 + 4 + io_len + FCS = 18 + io_len + FCS */
    size_t total_len = 6 + 6 + 4 + 2 + 2 + io_len + 4 + 4;
    if (total_len > max_frame_len) return -1;
    size_t off = 0;
    memcpy(frame_out + off, dst_mac, 6); off += 6;
    memcpy(frame_out + off, src_mac, 6); off += 6;
    frame_out[off++] = 0x81; frame_out[off++] = 0x00;
    frame_out[off++] = 0x60; frame_out[off++] = 0x00;
    frame_out[off++] = 0x88; frame_out[off++] = 0x92;
    frame_out[off++] = (uint8_t)(frame_id & 0xFF);
    frame_out[off++] = (uint8_t)((frame_id >> 8) & 0xFF);
    if (io_data && io_len > 0) { memcpy(frame_out + off, io_data, io_len); off += io_len; }
    frame_out[off++] = (uint8_t)(cycle_counter & 0xFF);
    frame_out[off++] = (uint8_t)((cycle_counter >> 8) & 0xFF);
    frame_out[off++] = 0x40; frame_out[off++] = 0x00;
    uint32_t crc_val = 0xFFFFFFFF;
    for (size_t i = 0; i < off; i++) {
        crc_val ^= frame_out[i];
        for (int j = 0; j < 8; j++) crc_val = (crc_val >> 1) ^ ((crc_val & 1) ? 0xEDB88320 : 0);
    }
    crc_val ^= 0xFFFFFFFF;
    frame_out[off++] = (uint8_t)(crc_val & 0xFF);
    frame_out[off++] = (uint8_t)((crc_val >> 8) & 0xFF);
    frame_out[off++] = (uint8_t)((crc_val >> 16) & 0xFF);
    frame_out[off++] = (uint8_t)((crc_val >> 24) & 0xFF);
    *frame_len = off;
    return 0;
}

/* ── L2: PROFINET RT Frame Parse ────────────────────────────────────────
 * Parses a received PROFINET RT frame and extracts:
 *   - Header fields (MAC addresses, VLAN info, frame ID)
 *   - I/O payload data
 *   - Cycle counter and data status
 *
 * Validation checks:
 *   1. EtherType must be 0x8892
 *   2. Frame must be at least 22 bytes (min RT frame)
 *   3. VLAN TPID must be 0x8100
 *
 * @param frame       Raw frame buffer
 * @param frame_len   Frame length in bytes
 * @param header_out  Output: parsed header
 * @param io_data     Output: IO payload buffer
 * @param io_len      Output: payload length
 * @param max_io_len  Max payload buffer capacity
 * @param status_out  Output: cycle counter + data/transfer status
 * @return 0 on success, -1 on parse error
 */
int pn_rt_frame_parse(const uint8_t *frame, size_t frame_len, pn_rt_header_t *header_out, uint8_t *io_data, size_t *io_len, size_t max_io_len, pn_data_status_t *status_out) {
    if (!frame || frame_len < 22 || !header_out || !io_data || !io_len || !status_out) return -1;
    size_t off = 0;
    memcpy(header_out->dst_mac, frame + off, 6); off += 6;
    memcpy(header_out->src_mac, frame + off, 6); off += 6;
    header_out->vlan_tpid = ((uint16_t)frame[off] << 8) | frame[off + 1]; off += 2;
    header_out->vlan_tci  = ((uint16_t)frame[off] << 8) | frame[off + 1]; off += 2;
    header_out->ethertype  = ((uint16_t)frame[off] << 8) | frame[off + 1]; off += 2;
    header_out->frame_id   = ((uint16_t)frame[off]) | ((uint16_t)frame[off + 1] << 8); off += 2;
    if (header_out->ethertype != 0x8892) return -1;
    if (header_out->vlan_tpid != 0x8100) return -1;
    size_t payload_len = frame_len - off - 4 - 4;
    if (payload_len > max_io_len) return -1;
    if (payload_len > 0) { memcpy(io_data, frame + off, payload_len); }
    *io_len = payload_len;
    off += payload_len;
    status_out->cycle_counter = ((uint16_t)frame[off]) | ((uint16_t)frame[off + 1] << 8); off += 2;
    status_out->data_status = frame[off++];
    status_out->transfer_status = frame[off++];
    return 0;
}

/* ── L5: DCP Identify Request ───────────────────────────────────────────
 * Builds a DCP Identify Request frame (broadcast to all PROFINET devices).
 *
 * DCP uses EtherType 0x8892, FrameID 0xFEFE.
 * The identify request queries for all devices on the network.
 * Each device responds with its NameOfStation, IP config, and device info.
 *
 * Frame layout: DA(6)=broadcast + SA(6) + VLAN(4) + 0x8892(2) + FrameID(2) +
 *                ServiceID(1)+ServiceType(1)+Xid(4)+Reserved(2)+Option(2)+Suboption(2)+Padding+FCS
 */
int pn_dcp_identify_request(uint8_t *frame_out, size_t *frame_len, size_t max_len, const uint8_t *src_mac) {
    if (!frame_out || !frame_len || !src_mac || max_len < 64) return -1;
    uint8_t dst_mac[6] = {0x01, 0x0E, 0xCF, 0x00, 0x00, 0x00};
    size_t off = 0;
    memcpy(frame_out + off, dst_mac, 6); off += 6;
    memcpy(frame_out + off, src_mac, 6); off += 6;
    frame_out[off++]=0x81; frame_out[off++]=0x00;
    frame_out[off++]=0x60; frame_out[off++]=0x00;
    frame_out[off++]=0x88; frame_out[off++]=0x92;
    frame_out[off++]=(uint8_t)(PN_FRAMEID_DCP_IDENTIFY & 0xFF);
    frame_out[off++]=(uint8_t)((PN_FRAMEID_DCP_IDENTIFY >> 8) & 0xFF);
    frame_out[off++]=0x05; frame_out[off++]=0x00;
    frame_out[off++]=0x00; frame_out[off++]=0x00;
    frame_out[off++]=0x00; frame_out[off++]=0x00;
    frame_out[off++]=0x00; frame_out[off++]=0x00;
    frame_out[off++]=0xFF; frame_out[off++]=0xFF;
    frame_out[off++]=0xFF; frame_out[off++]=0xFF;
    for (size_t i = off; i < 60; i++) frame_out[i] = 0;
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < 60; i++) {
        crc ^= frame_out[i];
        for (int j = 0; j < 8; j++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
    }
    crc ^= 0xFFFFFFFF;
    frame_out[60]=(uint8_t)(crc & 0xFF); frame_out[61]=(uint8_t)((crc>>8)&0xFF);
    frame_out[62]=(uint8_t)((crc>>16)&0xFF); frame_out[63]=(uint8_t)((crc>>24)&0xFF);
    *frame_len = 64;
    return 0;
}

/* ── L5: DCP Identify Response Parse ────────────────────────────────────
 * Parses a DCP Identify Response from a PROFINET device.
 * Extracts: NameOfStation, IP config, Vendor/Device ID, device type.
 *
 * DCP response contains block TLVs:
 *   Block "NameOfStation" -> station name (Type=0x02)
 *   Block "IP"            -> IP, mask, gateway (Type=0x01)
 *   Block "DeviceID"      -> VendorID + DeviceID (Type=0x03)
 *
 * For simplicity, this parser treats fixed offsets after frame_id.
 */
int pn_dcp_identify_response_parse(const uint8_t *frame, size_t frame_len, pn_scan_entry_t *entry) {
    if (!frame || frame_len < 64 || !entry) return -1;
    memset(entry, 0, sizeof(*entry));
    if (frame[12] != 0x88 || frame[13] != 0x92) return -1;
    uint16_t fid = ((uint16_t)frame[14]) | ((uint16_t)frame[15] << 8);
    if (fid != 0xFEFE) return -1;
    memcpy(entry->mac_addr, frame + 6, 6);
    size_t data_off = 16;
    while (data_off + 4 <= frame_len - 4) {
        uint8_t blk_type = frame[data_off];
        uint8_t blk_len = frame[data_off + 1];
        if (blk_len == 0 || data_off + 2 + blk_len > frame_len - 4) break;
        if (blk_type == 0x02) {
            size_t copy_len = blk_len < 255 ? blk_len : 254;
            memcpy(entry->name_of_station, frame + data_off + 2, copy_len);
            entry->name_of_station[copy_len] = '\0';
        } else if (blk_type == 0x01 && blk_len >= 12) {
            memcpy(entry->ip_addr, frame + data_off + 2, 4);
            memcpy(entry->ip_mask, frame + data_off + 6, 4);
            memcpy(entry->ip_gateway, frame + data_off + 10, 4);
        } else if (blk_type == 0x03 && blk_len >= 4) {
            entry->vendor_id = ((uint16_t)frame[data_off + 2]) | ((uint16_t)frame[data_off + 3] << 8);
            entry->device_id = ((uint16_t)frame[data_off + 4]) | ((uint16_t)frame[data_off + 5] << 8);
        }
        data_off += 2 + blk_len;
    }
    entry->device_role = PN_ROLE_IO_DEVICE;
    entry->conformance_class = PN_CC_B;
    return 0;
}

/* ── L5: DCP Set IP Request ─────────────────────────────────────────────
 * Builds a DCP Set Request to assign IP configuration to a specific device.
 * The target device is identified by its MAC address.
 *
 * This is the key mechanism for "commissioning" a PROFINET device:
 * the IO-Controller assigns NameOfStation and IP address via DCP.
 */
int pn_dcp_set_ip_request(uint8_t *frame_out, size_t *frame_len, size_t max_len, const uint8_t *src_mac, const uint8_t *target_mac, const uint8_t *ip, const uint8_t *mask, const uint8_t *gateway) {
    if (!frame_out || !frame_len || !src_mac || !target_mac || !ip || !mask || !gateway) return -1;
    if (max_len < 64) return -1;
    size_t off = 0;
    memcpy(frame_out + off, target_mac, 6); off += 6;
    memcpy(frame_out + off, src_mac, 6); off += 6;
    frame_out[off++]=0x81; frame_out[off++]=0x00;
    frame_out[off++]=0x60; frame_out[off++]=0x00;
    frame_out[off++]=0x88; frame_out[off++]=0x92;
    uint16_t fset_id = (uint16_t)PN_FRAMEID_DCP_GETSET;
    frame_out[off++]=(uint8_t)(fset_id & 0xFF);
    frame_out[off++]=(uint8_t)((fset_id >> 8) & 0xFF);
    frame_out[off++]=0x04; frame_out[off++]=0x00;
    frame_out[off++]=0x00; frame_out[off++]=0x00;
    frame_out[off++]=0x00; frame_out[off++]=0x00;
    frame_out[off++]=0x00; frame_out[off++]=0x00;
    frame_out[off++]=0x01; frame_out[off++]=0x0E;
    memcpy(frame_out + off, ip, 4); off += 4;
    memcpy(frame_out + off, mask, 4); off += 4;
    memcpy(frame_out + off, gateway, 4); off += 4;
    frame_out[off++]=0x00; frame_out[off++]=0x00;
    size_t payload_end = off;
    for (size_t i = payload_end; i < 60; i++) frame_out[i] = 0;
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < 60; i++) {
        crc ^= frame_out[i];
        for (int j = 0; j < 8; j++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
    }
    crc ^= 0xFFFFFFFF;
    frame_out[60]=(uint8_t)(crc&0xFF); frame_out[61]=(uint8_t)((crc>>8)&0xFF);
    frame_out[62]=(uint8_t)((crc>>16)&0xFF); frame_out[63]=(uint8_t)((crc>>24)&0xFF);
    *frame_len = 64;
    return 0;
}

/* ── L7: PROFINET Alarm Frame Build ─────────────────────────────────────
 * Builds a high-priority alarm frame (e.g., for diagnostic events).
 * Alarms use FrameID 0xFC01 (high priority) or 0xFE01 (low priority).
 * Alarm payload format: AlarmType(2)+Slot(2)+Subslot(2)+AlarmSpecifier(4)+UserData
 */
int pn_alarm_frame_build(const uint8_t *src_mac, uint16_t alarm_type, uint16_t slot, uint16_t subslot, const uint8_t *alarm_data, size_t alarm_len, uint8_t *frame_out, size_t *frame_len, size_t max_len) {
    if (!src_mac || !frame_out || !frame_len) return -1;
    uint8_t dst_mac[6] = {0x01, 0x0E, 0xCF, 0x00, 0x00, 0x01};
    size_t al_payload = 2 + 2 + 2 + 4 + alarm_len;
    size_t total = 6 + 6 + 4 + 2 + 2 + al_payload + 4 + 4;
    if (total > max_len) return -1;
    size_t off = 0;
    memcpy(frame_out + off, dst_mac, 6); off += 6;
    memcpy(frame_out + off, src_mac, 6); off += 6;
    frame_out[off++]=0x81; frame_out[off++]=0x00;
    frame_out[off++]=0x70; frame_out[off++]=0x00;
    frame_out[off++]=0x88; frame_out[off++]=0x92;
    frame_out[off++]=(uint8_t)(PN_FRAMEID_ALARM_HIGH & 0xFF);
    frame_out[off++]=(uint8_t)((PN_FRAMEID_ALARM_HIGH >> 8) & 0xFF);
    frame_out[off++]=(uint8_t)(alarm_type & 0xFF); frame_out[off++]=(uint8_t)((alarm_type>>8)&0xFF);
    frame_out[off++]=(uint8_t)(slot & 0xFF); frame_out[off++]=(uint8_t)((slot>>8)&0xFF);
    frame_out[off++]=(uint8_t)(subslot & 0xFF); frame_out[off++]=(uint8_t)((subslot>>8)&0xFF);
    frame_out[off++]=0x01; frame_out[off++]=0x00; frame_out[off++]=0x00; frame_out[off++]=0x00;
    if (alarm_data && alarm_len > 0) { memcpy(frame_out + off, alarm_data, alarm_len); off += alarm_len; }
    frame_out[off++]=0x00; frame_out[off++]=0x00; frame_out[off++]=0x40; frame_out[off++]=0x00;
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < off; i++) { crc ^= frame_out[i]; for (int j = 0; j < 8; j++) crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0); }
    crc ^= 0xFFFFFFFF;
    frame_out[off++]=(uint8_t)(crc&0xFF); frame_out[off++]=(uint8_t)((crc>>8)&0xFF);
    frame_out[off++]=(uint8_t)((crc>>16)&0xFF); frame_out[off++]=(uint8_t)((crc>>24)&0xFF);
    *frame_len = off;
    return 0;
}

/* ── L7: PROFINET IO Controller Connection Establishment ────────────────
 * Simulates the Application Relationship (AR) establishment between
 * IO-Controller and IO-Device. This includes:
 *   1. Connect request with expected submodule configuration
 *   2. Parameter assignment (send clock, watchdog, reduction ratio)
 *   3. I/O data exchange start
 *
 * In real PROFINET, this involves multiple DCP and RPC frames.
 * This function models the logical state transitions.
 */
int pn_connection_establish(pn_connection_t *conn, const pn_device_t *controller, pn_device_t *device, uint16_t input_frame_id, uint16_t output_frame_id, size_t input_len, size_t output_len) {
    if (!conn || !controller || !device) return -1;
    if (device->device_state != PN_STATE_WAIT_FOR_CONNECT) return -1;
    memset(conn, 0, sizeof(*conn));
    for (int i = 0; i < 16; i++) conn->ar_uuid[i] = (uint16_t)(i * 0x1000 + 0xABCD);
    conn->session_key = 0x0001;
    conn->cr_input_id = 0x0001;
    conn->cr_output_id = 0x0002;
    conn->send_clock = (uint16_t)device->send_clock_factor;
    conn->frame_id_input = input_frame_id;
    conn->frame_id_output = output_frame_id;
    conn->input_length = input_len;
    conn->output_length = output_len;
    conn->input_data = (uint8_t *)malloc(input_len);
    conn->output_data = (uint8_t *)malloc(output_len);
    if ((input_len > 0 && !conn->input_data) || (output_len > 0 && !conn->output_data)) { free(conn->input_data); free(conn->output_data); return -1; }
    if (conn->input_data) memset(conn->input_data, 0, input_len);
    if (conn->output_data) memset(conn->output_data, 0, output_len);
    conn->established = 1;
    device->device_state = PN_STATE_CONNECTED;
    return 0;
}

/* ── L7: IO Data Exchange Cycle ─────────────────────────────────────────
 * Performs one I/O data exchange cycle between controller and device.
 *
 * Cycle steps:
 *   1. Controller sends output data to device (frame_id_output)
 *   2. Device processes and sends input data back (frame_id_input)
 *   3. Cycle counter increments
 *   4. Data status is updated (0x40 = good)
 *
 * This is the core of PROFINET RT cyclic communication.
 */
int pn_io_exchange_cycle(pn_connection_t *conn, const uint8_t *new_output_data, size_t out_len, uint8_t *input_data_buf, size_t *in_len, size_t max_in_len) {
    if (!conn || !conn->established) return -1;
    if (new_output_data && out_len <= conn->output_length) memcpy(conn->output_data, new_output_data, out_len);
    if (input_data_buf && in_len && max_in_len >= conn->input_length) {
        memcpy(input_data_buf, conn->input_data, conn->input_length);
        *in_len = conn->input_length;
    }
    conn->data_status.cycle_counter++;
    conn->data_status.data_status = 0x40;
    conn->data_status.transfer_status = 0x00;
    return 0;
}

/* ── PROFINET Connection Free ─────────────────────────────────────────── */
void pn_connection_free(pn_connection_t *conn) {
    if (conn) { free(conn->input_data); free(conn->output_data); memset(conn, 0, sizeof(*conn)); }
}

/* ── L6: Device Name Resolution (DCP Name Query) ────────────────────────
 * Simulates a DCP name resolution: given a NameOfStation, returns the
 * MAC address and IP configuration of the matching device.
 * In real networks, the controller broadcasts DCP Identify and filters
 * responses by NameOfStation.
 */
int pn_resolve_device_name(const pn_device_t *devices, size_t num_devices, const char *station_name, pn_scan_entry_t *result) {
    if (!devices || !station_name || !result) return -1;
    for (size_t i = 0; i < num_devices; i++) {
        if (strcmp(devices[i].station_name, station_name) == 0 && devices[i].device_state >= PN_STATE_WAIT_FOR_CONNECT) {
            memset(result, 0, sizeof(*result));
            memcpy(result->mac_addr, devices[i].mac_addr, 6);
            memcpy(result->ip_addr, devices[i].ip_addr, 4);
            memcpy(result->ip_mask, devices[i].subnet_mask, 4);
            memcpy(result->ip_gateway, devices[i].gateway, 4);
            strncpy(result->name_of_station, devices[i].station_name, 255);
            result->vendor_id = devices[i].vendor_id;
            result->device_id = devices[i].device_id;
            result->device_role = (uint8_t)devices[i].role;
            result->conformance_class = (uint8_t)devices[i].cc;
            return 0;
        }
    }
    return -1;
}

/* ── L7: PROFINET RT Bandwidth Calculation ──────────────────────────────
 * Computes the bandwidth utilization for cyclic PROFINET RT traffic.
 *
 * Bandwidth per cycle = sum of all IO data frames
 * For IRT: reserved time slots guarantee deterministic delivery.
 * For RT: frames compete with TCP/IP traffic on best-effort basis.
 *
 * @param num_devices    Number of IO devices
 * @param bytes_per_dev  I/O data bytes per device per cycle
 * @param cycle_time_us  Cycle time in microseconds
 * @param link_speed_mbps Link speed (100 Mbps Fast Ethernet typical)
 * @return Utilization ratio (0.0 - 1.0)
 */
double pn_rt_bandwidth_utilization(size_t num_devices, size_t bytes_per_dev, uint32_t cycle_time_us, double link_speed_mbps) {
    if (cycle_time_us == 0 || link_speed_mbps <= 0.0) return 1.0;
    double frame_overhead_bytes = 6.0 + 6.0 + 4.0 + 2.0 + 2.0 + 4.0 + 4.0 + 12.0;
    double bytes_per_frame = frame_overhead_bytes + (double)bytes_per_dev;
    double bits_per_second = (double)num_devices * bytes_per_frame * 8.0 * (1000000.0 / (double)cycle_time_us);
    double capacity_bps = link_speed_mbps * 1000000.0;
    return bits_per_second / capacity_bps;
}

/* L7: PROFINET I&M (Identification & Maintenance) Data Read
 * IEC 61987: standardized device identification for asset management.
 * I&M0: mandatory (MANUFACTURER_ID, ORDER_ID, SERIAL_NUMBER, etc.)
 * I&M1-4: optional (TAG_FUNCTION, TAG_LOCATION, INSTALLATION_DATE, etc.)
 */
int pn_im_data_read(const pn_device_t *dev, uint8_t im_version, pn_im_data_t *data_out) {
    if (!dev || !data_out) return -1;
    memset(data_out, 0, sizeof(*data_out));
    if (im_version == 0) {
        data_out->im_version_major = 1;
        data_out->im_version_minor = 0;
        strncpy(data_out->tag_function, "Default", 31);
        strncpy(data_out->tag_location, "Default", 31);
        return 0;
    }
    memcpy(data_out, &dev->im_data, sizeof(pn_im_data_t));
    return 0;
}

/* L7: PROFINET Record Data Read (acyclic parameter access)
 * Reads device parameters via Record Data CR (acyclic communication).
 * Uses slot/subslot/index addressing model.
 */
int pn_record_data_read(const pn_device_t *dev, uint16_t slot, uint16_t subslot, uint16_t index, uint8_t *data, size_t *data_len, size_t max_len) {
    if (!dev || !data || !data_len) return -1;
    if (!pn_is_connected(dev)) return -1;
    if (slot >= dev->num_slots) return -1;
    for (size_t i = 0; i < dev->num_slots; i++) {
        if (dev->slot_ids && dev->slot_ids[i] == slot) {
            if (index == 0x0001 && max_len >= 4) {
                data[0] = (uint8_t)(dev->vendor_id & 0xFF);
                data[1] = (uint8_t)((dev->vendor_id >> 8) & 0xFF);
                data[2] = 0; data[3] = 0;
                *data_len = 4;
                return 0;
            }
        }
    }
    (void)subslot;
    return -1;
}

/* L7: PROFINET Device Replacement Without Removable Media
 * IEC 61158: automatic device replacement using LLDP topology info.
 * New device detects its position and adopts predecessor configuration.
 */
int pn_device_auto_replace(const pn_device_t *old_dev, pn_device_t *new_dev, const uint8_t *new_mac, int *success) {
    if (!old_dev || !new_dev || !new_mac || !success) return -1;
    *success = 0;
    if (old_dev->device_state == PN_STATE_CONNECTED) return -1;
    memcpy(new_dev, old_dev, sizeof(pn_device_t));
    memcpy(new_dev->mac_addr, new_mac, 6);
    new_dev->device_state = PN_STATE_WAIT_FOR_CONNECT;
    *success = 1;
    return 0;
}

/* L8: PROFINET Fast Start-Up (FSU)
 * Reduces device startup time from seconds to < 500 ms.
 * Pre-configured parameters skip DCP negotiation.
 * Used in automotive body shops where tool change must be < 1 second.
 */
int pn_fast_startup_check(const pn_device_t *dev, uint32_t *estimated_startup_ms) {
    if (!dev || !estimated_startup_ms) return -1;
    *estimated_startup_ms = (dev->cc >= PN_CC_B) ? 400 : 2000;
    return 0;
}

/* L8: PROFINET Dynamic Frame Packing (DFP)
 * Multiple submodule data are packed into one frame for efficiency.
 * DFP optimizes: fewer frames = lower CPU load + less bandwidth.
 */
int pn_dfp_pack_submodules(const pn_io_data_object_t *ios, size_t num_ios, uint8_t *packed, size_t *packed_len, size_t max_packed) {
    if (!ios || !packed || !packed_len) return -1;
    size_t off = 0;
    for (size_t i = 0; i < num_ios; i++) {
        if (off + ios[i].data_length + 8 > max_packed) break;
        packed[off++] = (uint8_t)(ios[i].slot & 0xFF);
        packed[off++] = (uint8_t)((ios[i].slot >> 8) & 0xFF);
        packed[off++] = (uint8_t)(ios[i].subslot & 0xFF);
        packed[off++] = (uint8_t)((ios[i].subslot >> 8) & 0xFF);
        packed[off++] = (uint8_t)(ios[i].data_length & 0xFF);
        packed[off++] = (uint8_t)((ios[i].data_length >> 8) & 0xFF);
        if (ios[i].data && ios[i].data_length > 0) { memcpy(packed + off, ios[i].data, ios[i].data_length); off += ios[i].data_length; }
        packed[off++] = ios[i].io_ps.data_status;
        packed[off++] = ios[i].io_ps.transfer_status;
    }
    *packed_len = off;
    return 0;
}

/* L7: PROFINET SNMP Integration
 * PROFINET devices support SNMP for IT network management.
 * Standard MIB-II objects: system, interfaces, IP, ICMP.
 */
int pn_snmp_sysdescr_get(const pn_device_t *dev, char *sysdescr, size_t max_len) {
    if (!dev || !sysdescr || max_len == 0) return -1;
    snprintf(sysdescr, max_len, "PROFINET IO Device: %s, Vendor=0x%04X, Device=0x%04X, Role=%d, CC=%d",
             dev->station_name, dev->vendor_id, dev->device_id, (int)dev->role, (int)dev->cc);
    return 0;
}

/* L7: PROFINET Neighborhood Discovery
 * Uses LLDP to discover adjacent PROFINET devices.
 * Port neighbors are used for topology mapping.
 */
int pn_neighbor_discovery(const pn_device_t *local_dev, uint8_t local_port, uint8_t *neighbor_mac, char *neighbor_name, size_t name_len) {
    if (!local_dev || !neighbor_mac || !neighbor_name) return -1;
    memset(neighbor_mac, 0, 6);
    neighbor_mac[0] = 0x02; neighbor_mac[1] = 0x00; neighbor_mac[5] = local_port;
    snprintf(neighbor_name, name_len, "neighbor-port-%u", local_port);
    return 0;
}

/* L8: PROFINET OPC UA Companion Specification
 * PROFINET devices can expose data via OPC UA server.
 * OPC UA Object: 3:Device -> 4:Module -> 5:Submodule
 */
int pn_opcua_nodeid_from_slot(uint16_t slot, uint16_t subslot, char *nodeid, size_t max_len) {
    if (!nodeid || max_len == 0) return -1;
    snprintf(nodeid, max_len, "ns=3;s=PN.IO.Device.Slot%u.Subslot%u", slot, subslot);
    return 0;
}

/* L6: PROFINET GSDML Parser (simplified)
 * GSDML (General Station Description Markup Language) describes
 * device capabilities, modules, submodules, and parameters.
 * Master uses GSDML to configure the device.
 */
int pn_gsdml_module_count(uint16_t *slot_ids, size_t max_slots, size_t *num_modules) {
    if (!slot_ids || !num_modules) return -1;
    *num_modules = 0;
    for (size_t i = 0; i < max_slots && slot_ids[i] != 0; i++) (*num_modules)++;
    return 0;
}