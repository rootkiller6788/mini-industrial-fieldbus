/**
 * ie_frame.c -- Industrial Ethernet Frame Implementation
 * Implements frame construction, parsing, serialization, CRC verification,
 * forwarding latency models, network calculus, and bandwidth analysis.
 * L1: Frame structure, L2: Forwarding latency, L3: CRC/Network Calculus
 * L4: Shannon-Hartley, Nyquist, Metcalfe's Law
 */
#include "ie_frame.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

const uint32_t ie_crc32_table[256] = {
    0x00000000u,0x77073096u,0xEE0E612Cu,0x990951BAu,0x076DC419u,0x706AF48Fu,0xE963A535u,0x9E6495A3u,
    0x0EDB8832u,0x79DCB8A4u,0xE0D5E91Eu,0x97D2D988u,0x09B64C2Bu,0x7EB17CBDu,0xE7B82D07u,0x90BF1D91u,
    0x1DB71064u,0x6AB020F2u,0xF3B97148u,0x84BE41DEu,0x1ADAD47Du,0x6DDDE4EBu,0xF4D4B551u,0x83D385C7u,
    0x136C9856u,0x646BA8C0u,0xFD62F97Au,0x8A65C9ECu,0x14015C4Fu,0x63066CD9u,0xFA0F3D63u,0x8D080DF5u,
    0x3B6E20C8u,0x4C69105Eu,0xD56041E4u,0xA2677172u,0x3C03E4D1u,0x4B04D447u,0xD20D85FDu,0xA50AB56Bu,
    0x35B5A8FAu,0x42B2986Cu,0xDBBBC9D6u,0xACBCF940u,0x32D86CE3u,0x45DF5C75u,0xDCD60DCFu,0xABD13D59u,
    0x26D930ACu,0x51DE003Au,0xC8D75180u,0xBFD06116u,0x21B4F4B5u,0x56B3C423u,0xCFBA9599u,0xB8BDA50Fu,
    0x2802B89Eu,0x5F058808u,0xC60CD9B2u,0xB10BE924u,0x2F6F7C87u,0x58684C11u,0xC1611DABu,0xB6662D3Du,
    0x76DC4190u,0x01DB7106u,0x98D220BCu,0xEFD5102Au,0x71B18589u,0x06B6B51Fu,0x9FBFE4A5u,0xE8B8D433u,
    0x7807C9A2u,0x0F00F934u,0x9609A88Eu,0xE10E9818u,0x7F6A0DBBu,0x086D3D2Du,0x91646C97u,0xE6635C01u,
    0x6B6B51F4u,0x1C6C6162u,0x856530D8u,0xF262004Eu,0x6C0695EDu,0x1B01A57Bu,0x8208F4C1u,0xF50FC457u,
    0x65B0D9C6u,0x12B7E950u,0x8BBEB8EAu,0xFCB9887Cu,0x62DD1DDFu,0x15DA2D49u,0x8CD37CF3u,0xFBD44C65u,
    0x4DB26158u,0x3AB551CEu,0xA3BC0074u,0xD4BB30E2u,0x4ADFA541u,0x3DD895D7u,0xA4D1C46Du,0xD3D6F4FBu,
    0x4369E96Au,0x346ED9FCu,0xAD678846u,0xDA60B8D0u,0x44042D73u,0x33031DE5u,0xAA0A4C5Fu,0xDD0D7CC9u,
    0x5005713Cu,0x270241AAu,0xBE0B1010u,0xC90C2086u,0x5768B525u,0x206F85B3u,0xB966D409u,0xCE61E49Fu,
    0x5EDEF90Eu,0x29D9C998u,0xB0D09822u,0xC7D7A8B4u,0x59B33D17u,0x2EB40D81u,0xB7BD5C3Bu,0xC0BA6CADu,
    0xEDB88320u,0x9ABFB3B6u,0x03B6E20Cu,0x74B1D29Au,0xEAD54739u,0x9DD277AFu,0x04DB2615u,0x73DC1683u,
    0xE3630B12u,0x94643B84u,0x0D6D6A3Eu,0x7A6A5AA8u,0xE40ECF0Bu,0x9309FF9Du,0x0A00AE27u,0x7D079EB1u,
    0xF00F9344u,0x8708A3D2u,0x1E01F268u,0x6906C2FEu,0xF762575Du,0x806567CBu,0x196C3671u,0x6E6B06E7u,
    0xFED41B76u,0x89D32BE0u,0x10DA7A5Au,0x67DD4ACCu,0xF9B9DF6Fu,0x8EBEEFF9u,0x17B7BE43u,0x60B08ED5u,
    0xD6D6A3E8u,0xA1D1937Eu,0x38D8C2C4u,0x4FDFF252u,0xD1BB67F1u,0xA6BC5767u,0x3FB506DDu,0x48B2364Bu,
    0xD80D2BDAu,0xAF0A1B4Cu,0x36034AF6u,0x41047A60u,0xDF60EFC3u,0xA867DF55u,0x316E8EEFu,0x4669BE79u,
    0xCB61B38Cu,0xBC66831Au,0x256FD2A0u,0x5268E236u,0xCC0C7795u,0xBB0B4703u,0x220216B9u,0x5505262Fu,
    0xC5BA3BBEu,0xB2BD0B28u,0x2BB45A92u,0x5CB30A04u,0xC2D7FFA7u,0xB5D0CF31u,0x2CD99E8Bu,0x5BDEAE1Du,
    0x9B64C2B0u,0xEC63F226u,0x756AA39Cu,0x026D930Au,0x9C0906A9u,0xEB0E363Fu,0x72076785u,0x05005713u,
    0x95BF4A82u,0xE2B87A14u,0x7BB12BAEu,0x0CB61B38u,0x92D28E9Bu,0xE5D5BE0Du,0x7CDCEFB7u,0x0BDBDF21u,
    0x86D3D2D4u,0xF1D4E242u,0x68DDB3F8u,0x1FDA836Eu,0x81BE16CDu,0xF6B9265Bu,0x6FB077E1u,0x18B74777u,
    0x88085AE6u,0xFF0F6A70u,0x66063BCAu,0x11010B5Cu,0x8F659EFFu,0xF862AE69u,0x616BFFD3u,0x166CCF45u,
    0xA00AE278u,0xD70DD2EEu,0x4E048354u,0x3903B3C2u,0xA7672661u,0xD06016F7u,0x4969474Du,0x3E6E77DBu,
    0xAED16A4Au,0xD9D65ADCu,0x40BF0B66u,0x37B83BF0u,0xA9BCAE53u,0xDEBB9EC5u,0x47B2CF7Fu,0x30B5FFE9u,
    0xBDBDF21Cu,0xCABAC28Au,0x53B39330u,0x24B4A3A6u,0xBAD03605u,0xCDD70693u,0x54DE5729u,0x23D967BFu,
    0xB3667A2Eu,0xC4614AB8u,0x5D681B02u,0x2A6F2B94u,0xB40BBE37u,0xC30C8EA1u,0x5A05DF1Bu,0x2D02EF8Du
};

uint32_t ie_crc32_compute(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    if (!data) return 0;
    for (size_t i = 0; i < len; i++)
        crc = (crc >> 8) ^ ie_crc32_table[(crc ^ data[i]) & 0xFF];
    return crc ^ 0xFFFFFFFFu;
}

int ie_frame_verify_fcs(const ie_frame_t *frame) {
    if (!frame) return 0;
    uint8_t hdr[18]; int hi = 0;
    memcpy(&hdr[hi], frame->dst.octet, 6); hi += 6;
    memcpy(&hdr[hi], frame->src.octet, 6); hi += 6;
    if (frame->has_vlan) {
        hdr[hi++] = (uint8_t)(frame->vlan_tag.tpid >> 8);
        hdr[hi++] = (uint8_t)(frame->vlan_tag.tpid & 0xFF);
        uint16_t tci = (uint16_t)((frame->vlan_tag.pcp << 13) | (frame->vlan_tag.dei << 12) | (frame->vlan_tag.vid & 0xFFF));
        hdr[hi++] = (uint8_t)(tci >> 8); hdr[hi++] = (uint8_t)(tci & 0xFF);
    }
    hdr[hi++] = (uint8_t)(frame->ethertype >> 8);
    hdr[hi++] = (uint8_t)(frame->ethertype & 0xFF);
    uint32_t crc = 0xFFFFFFFFu;
    for (int i = 0; i < hi; i++)
        crc = (crc >> 8) ^ ie_crc32_table[(crc ^ hdr[i]) & 0xFF];
    for (uint16_t i = 0; i < frame->payload_len; i++)
        crc = (crc >> 8) ^ ie_crc32_table[(crc ^ frame->payload[i]) & 0xFF];
    return ((crc ^ 0xFFFFFFFFu) == frame->fcs) ? 1 : 0;
}

void ie_frame_init(ie_frame_t *frame, const ie_mac_addr_t *dst,
                   const ie_mac_addr_t *src, uint16_t ethertype) {
    if (!frame || !dst || !src) return;
    memcpy(&frame->dst, dst, sizeof(ie_mac_addr_t));
    memcpy(&frame->src, src, sizeof(ie_mac_addr_t));
    frame->ethertype = ethertype;
    frame->payload_len = 0; frame->fcs = 0; frame->has_vlan = 0;
    memset(&frame->vlan_tag, 0, sizeof(ie_vlan_tci_t));
    memset(frame->payload, 0, sizeof(frame->payload));
}

int ie_frame_append_payload(ie_frame_t *frame, const uint8_t *data, size_t len) {
    if (!frame || !data) return -1;
    if (len == 0) return 0;
    if (frame->payload_len + len > IE_FRAME_MAX_JUMBO) return -1;
    memcpy(&frame->payload[frame->payload_len], data, len);
    frame->payload_len += (uint16_t)len;
    return 0;
}

int ie_frame_insert_vlan(ie_frame_t *frame, uint8_t pcp, uint8_t dei, uint16_t vid) {
    if (!frame || frame->has_vlan || pcp > 7 || vid > 4094) return -1;
    frame->vlan_tag.tpid = IE_ETHERTYPE_VLAN;
    frame->vlan_tag.pcp = pcp; frame->vlan_tag.dei = dei;
    frame->vlan_tag.vid = vid; frame->has_vlan = 1;
    return 0;
}

void ie_frame_finalize(ie_frame_t *frame) {
    if (!frame) return;
    uint8_t hdr[18]; int hi = 0;
    memcpy(&hdr[hi], frame->dst.octet, 6); hi += 6;
    memcpy(&hdr[hi], frame->src.octet, 6); hi += 6;
    if (frame->has_vlan) {
        hdr[hi++] = (uint8_t)(frame->vlan_tag.tpid >> 8);
        hdr[hi++] = (uint8_t)(frame->vlan_tag.tpid & 0xFF);
        uint16_t tci = (uint16_t)((frame->vlan_tag.pcp << 13) | (frame->vlan_tag.dei << 12) | (frame->vlan_tag.vid & 0xFFF));
        hdr[hi++] = (uint8_t)(tci >> 8); hdr[hi++] = (uint8_t)(tci & 0xFF);
    }
    hdr[hi++] = (uint8_t)(frame->ethertype >> 8);
    hdr[hi++] = (uint8_t)(frame->ethertype & 0xFF);
    uint32_t crc = 0xFFFFFFFFu;
    for (int i = 0; i < hi; i++)
        crc = (crc >> 8) ^ ie_crc32_table[(crc ^ hdr[i]) & 0xFF];
    for (uint16_t i = 0; i < frame->payload_len; i++)
        crc = (crc >> 8) ^ ie_crc32_table[(crc ^ frame->payload[i]) & 0xFF];
    frame->fcs = crc ^ 0xFFFFFFFFu;
}

size_t ie_frame_serialize(const ie_frame_t *frame, uint8_t *buf, size_t buf_size) {
    if (!frame || !buf) return 0;
    size_t idx = 0;
    for (int i = 0; i < 7; i++) { if (idx >= buf_size) return 0; buf[idx++] = 0x55; }
    if (idx >= buf_size) return 0;
    buf[idx++] = 0xD5;
    if (idx + 6 > buf_size) return 0;
    memcpy(&buf[idx], frame->dst.octet, 6); idx += 6;
    if (idx + 6 > buf_size) return 0;
    memcpy(&buf[idx], frame->src.octet, 6); idx += 6;
    if (frame->has_vlan) {
        if (idx + 4 > buf_size) return 0;
        buf[idx++] = (uint8_t)(frame->vlan_tag.tpid >> 8);
        buf[idx++] = (uint8_t)(frame->vlan_tag.tpid & 0xFF);
        uint16_t tci = (uint16_t)((frame->vlan_tag.pcp << 13) | (frame->vlan_tag.dei << 12) | (frame->vlan_tag.vid & 0xFFF));
        buf[idx++] = (uint8_t)(tci >> 8); buf[idx++] = (uint8_t)(tci & 0xFF);
    }
    if (idx + 2 > buf_size) return 0;
    buf[idx++] = (uint8_t)(frame->ethertype >> 8);
    buf[idx++] = (uint8_t)(frame->ethertype & 0xFF);
    size_t pwpad = frame->payload_len;
    if (pwpad < IE_FRAME_MIN_PAYLOAD) pwpad = IE_FRAME_MIN_PAYLOAD;
    if (idx + pwpad + IE_FRAME_CRC_LEN > buf_size) return 0;
    if (frame->payload_len > 0) {
        memcpy(&buf[idx], frame->payload, frame->payload_len);
        idx += frame->payload_len;
    }
    for (size_t i = frame->payload_len; i < IE_FRAME_MIN_PAYLOAD; i++)
        buf[idx++] = 0x00;
    buf[idx++] = (uint8_t)(frame->fcs >> 24);
    buf[idx++] = (uint8_t)((frame->fcs >> 16) & 0xFF);
    buf[idx++] = (uint8_t)((frame->fcs >> 8) & 0xFF);
    buf[idx++] = (uint8_t)(frame->fcs & 0xFF);
    return idx;
}

int ie_frame_parse(const uint8_t *buf, size_t buf_len, ie_frame_t *frame) {
    if (!buf || !frame || buf_len < 64) return -1;
    size_t idx = 0;
    if (buf_len >= 8 && buf[0] == 0x55 && buf[1] == 0x55 && buf[7] == 0xD5)
        idx = 8;
    if (buf_len - idx < 18) return -1;
    memcpy(frame->dst.octet, &buf[idx], 6); idx += 6;
    memcpy(frame->src.octet, &buf[idx], 6); idx += 6;
    if (buf_len - idx >= 2 && buf[idx] == 0x81 && buf[idx+1] == 0x00) {
        frame->has_vlan = 1; frame->vlan_tag.tpid = 0x8100; idx += 2;
        if (buf_len - idx < 2) return -1;
        uint16_t tci = ((uint16_t)buf[idx] << 8) | buf[idx+1];
        frame->vlan_tag.pcp = (uint8_t)((tci >> 13) & 0x7);
        frame->vlan_tag.dei = (uint8_t)((tci >> 12) & 0x1);
        frame->vlan_tag.vid = tci & 0xFFF; idx += 2;
    } else { frame->has_vlan = 0; memset(&frame->vlan_tag, 0, sizeof(ie_vlan_tci_t)); }
    if (buf_len - idx < 2) return -1;
    frame->ethertype = ((uint16_t)buf[idx] << 8) | buf[idx+1]; idx += 2;
    if (buf_len - idx < 4) return -1;
    size_t plen = buf_len - idx - 4;
    if (plen > IE_FRAME_MAX_JUMBO) return -1;
    frame->payload_len = (uint16_t)plen;
    if (plen > 0) memcpy(frame->payload, &buf[idx], plen);
    idx += plen;
    frame->fcs = ((uint32_t)buf[idx] << 24) | ((uint32_t)buf[idx+1] << 16)
               | ((uint32_t)buf[idx+2] << 8) | (uint32_t)buf[idx+3];
    size_t cov = (buf_len >= 8 && buf[0] == 0x55) ? 8 : 0;
    size_t cover_len = buf_len - cov - 4;
    if (ie_crc32_compute(buf + cov, cover_len) != frame->fcs) return -1;
    return 0;
}

double ie_forwarding_latency_ns(size_t frame_len, double line_rate_bps,
    ie_forwarding_mode_t mode, double lookup_ns, int queue_depth) {
    if (line_rate_bps <= 0.0) return INFINITY;
    if (frame_len == 0) return 0.0;
    if (queue_depth < 0) queue_depth = 0;
    double ser = (double)frame_len * 8.0 / line_rate_bps * 1e9;
    double dec_bytes = (mode == IE_FWD_CUT_THROUGH) ? 6.0 :
                       (mode == IE_FWD_FRAGMENT_FREE) ? 64.0 : (double)frame_len;
    return dec_bytes * 8.0 / line_rate_bps * 1e9 + lookup_ns + queue_depth * ser;
}

int ie_max_frames_per_cycle(double cycle_time_us, size_t frame_len,
                            double line_rate_bps) {
    if (line_rate_bps <= 0.0 || cycle_time_us <= 0.0) return 0;
    double overhead = (double)(IE_FRAME_IFG_MIN + IE_FRAME_PREAMBLE_LEN);
    double ft_us = (double)(frame_len + overhead) * 8.0 / line_rate_bps * 1e6;
    if (ft_us <= 0.0) return 0;
    return (int)(cycle_time_us / ft_us);
}

double ie_bandwidth_utilization(int fpc, size_t frame_len,
                                double cycle_time_us, double line_rate_bps) {
    if (line_rate_bps <= 0.0 || cycle_time_us <= 0.0) return 0.0;
    double u = (double)fpc * (double)frame_len * 8.0 / (line_rate_bps * cycle_time_us * 1e-6);
    if (u < 0.0) u = 0.0;
    if (u > 1.0) u = 1.0;
    return u;
}

double ie_worst_case_delay_ns(const ie_arrival_curve_t *arrival,
                              const ie_service_curve_t *service) {
    if (!arrival || !service || service->guaranteed_bps <= 0.0) return INFINITY;
    return service->latency_ns + arrival->burst_bits / service->guaranteed_bps * 1e9;
}

double ie_required_buffer_bits(const ie_arrival_curve_t *arrival,
                               const ie_service_curve_t *service) {
    if (!arrival || !service) return INFINITY;
    return arrival->burst_bits + arrival->sustained_bps * service->latency_ns * 1e-9;
}

int ie_flow_is_sustainable(const ie_arrival_curve_t *arrival,
                           const ie_service_curve_t *service) {
    if (!arrival || !service) return 0;
    return (arrival->sustained_bps <= service->guaranteed_bps) ? 1 : 0;
}

int ie_max_cascade_switches(double budget_ns, size_t frame_len,
                            double line_rate_bps, double lookup_ns) {
    if (line_rate_bps <= 0.0) return 0;
    double fser = (double)frame_len * 8.0 / line_rate_bps * 1e9;
    double f6ser = 6.0 * 8.0 / line_rate_bps * 1e9;
    double denom = lookup_ns + f6ser;
    if (denom <= 0.0) return 0;
    double N = (budget_ns - fser + f6ser) / denom;
    return (N < 0.0) ? 0 : (int)N;
}

double ie_cascade_latency_ns(int n, size_t frame_len,
                             double line_rate_bps, double lookup_ns) {
    if (n <= 0 || line_rate_bps <= 0.0) return 0.0;
    double fser = (double)frame_len * 8.0 / line_rate_bps * 1e9;
    double f6ser = 6.0 * 8.0 / line_rate_bps * 1e9;
    return fser + (double)n * lookup_ns + (double)(n - 1) * f6ser;
}

int ie_mac_from_string(const char *str, ie_mac_addr_t *addr) {
    if (!str || !addr) return -1;
    unsigned int o[6];
    if (sscanf(str, "%x:%x:%x:%x:%x:%x", &o[0],&o[1],&o[2],&o[3],&o[4],&o[5]) != 6) return -1;
    for (int i = 0; i < 6; i++) { if (o[i] > 0xFF) return -1; addr->octet[i] = (uint8_t)o[i]; }
    return 0;
}

void ie_mac_to_string(const ie_mac_addr_t *addr, char *buf, size_t buf_size) {
    if (!addr || !buf || buf_size == 0) return;
    snprintf(buf, buf_size, "%02x:%02x:%02x:%02x:%02x:%02x",
             addr->octet[0],addr->octet[1],addr->octet[2],addr->octet[3],addr->octet[4],addr->octet[5]);
}

void ie_mac_from_profinet_name(const char *device_name, ie_mac_addr_t *addr) {
    if (!addr) return;
    addr->octet[0] = 0x00; addr->octet[1] = 0x0E; addr->octet[2] = 0x8C;
    uint32_t hash = 5381;
    if (device_name) for (const char *p = device_name; *p; p++)
        hash = ((hash << 5) + hash) + (unsigned char)(*p);
    addr->octet[3] = (uint8_t)((hash >> 16) & 0xFE);
    addr->octet[4] = (uint8_t)((hash >> 8) & 0xFF);
    addr->octet[5] = (uint8_t)(hash & 0xFF);
}

double ie_shannon_min_snr(double bandwidth_hz, double target_bps) {
    if (bandwidth_hz <= 0.0) return INFINITY;
    if (target_bps <= 0.0) return 0.0;
    return pow(2.0, target_bps / bandwidth_hz) - 1.0;
}

int ie_nyquist_check(double bandwidth_hz, double symbol_rate_baud) {
    if (bandwidth_hz <= 0.0) return 0;
    return (symbol_rate_baud <= 2.0 * bandwidth_hz) ? 1 : 0;
}

double ie_metcalfe_value(int n_nodes, int baseline_nodes) {
    if (n_nodes <= 0 || baseline_nodes <= 0) return 0.0;
    return (double)(n_nodes * n_nodes) / (double)(baseline_nodes * baseline_nodes);
}


/* Calculate the IEEE 802.3 frame padding amount needed.
 * If payload is less than 46 bytes, padding bytes are needed.
 * Returns number of padding bytes required (0 to IE_FRAME_MIN_PAYLOAD). */
int ie_frame_padding_needed(const ie_frame_t *frame) {
    if (!frame) return 0;
    if (frame->payload_len >= IE_FRAME_MIN_PAYLOAD) return 0;
    return IE_FRAME_MIN_PAYLOAD - (int)frame->payload_len;
}

/* Calculate total frame size on wire including all overhead.
 * preamble(8) + DA(6) + SA(6) + [VLAN(4)] + EtherType(2) + payload(min 46) +
 * FCS(4) + IFG(12). */
size_t ie_frame_wire_size(const ie_frame_t *frame) {
    if (!frame) return 0;
    size_t sz = IE_FRAME_PREAMBLE_LEN + IE_FRAME_HDR_BASE
              + (frame->has_vlan ? 4 : 0)
              + (frame->payload_len >= IE_FRAME_MIN_PAYLOAD ? frame->payload_len : IE_FRAME_MIN_PAYLOAD)
              + IE_FRAME_CRC_LEN + IE_FRAME_IFG_MIN;
    return sz;
}

/* Check if a MAC address is multicast (bit 0 of octet 0 = 1).
 * Multicast addresses are used for publisher/subscriber patterns
 * in PROFINET RT and EtherNet/IP implicit messaging. */
int ie_mac_is_multicast(const ie_mac_addr_t *addr) {
    if (!addr) return 0;
    return (addr->octet[0] & 0x01) ? 1 : 0;
}

/* Check if a MAC address is the broadcast address (FF:FF:FF:FF:FF:FF). */
int ie_mac_is_broadcast(const ie_mac_addr_t *addr) {
    if (!addr) return 0;
    for (int i = 0; i < 6; i++)
        if (addr->octet[i] != 0xFF) return 0;
    return 1;
}
