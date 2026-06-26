/**
 * ie_frame.h -- Industrial Ethernet Frame Structures
 *
 * Implements IEEE 802.3 Ethernet frame formats as used in industrial
 * automation: basic MAC frame, VLAN-tagged frame, and industrial
 * protocol encapsulation (EtherCAT, PROFINET, EtherNet/IP).
 *
 * Knowledge Coverage:
 *   L1: MAC address (48-bit), EtherType, FCS, VLAN tag, frame length bounds
 *   L2: Store-and-forward vs cut-through, full-duplex switching, CSMA/CD
 *   L3: Discrete-time serialization, CRC polynomial algebra over GF(2)
 *   L4: Shannon-Hartley, Nyquist criterion, Metcalfe's Law
 *
 * Standards: IEEE 802.3-2022, IEC 61784-2 (Real-time Ethernet profiles)
 *
 * Course Mapping:
 *   Michigan EECS 411: signal integrity, differential pairs at 100/1000BASE-T
 *   TUM High-Frequency Eng.: Ethernet PHY, eye diagrams, jitter budget
 */

#ifndef IE_FRAME_H
#define IE_FRAME_H

#include <stdint.h>
#include <stddef.h>

/* ============================================================
 * L1: Core Definitions -- MAC Address, EtherType
 * ============================================================ */

/** IEEE 802 MAC address: 48-bit. Industrial devices use unicast
 *  (bit 0 of octet 0 = 0) or multicast (bit 0 = 1) for
 *  publisher/subscriber patterns (e.g., PROFINET RT). */
typedef struct {
    uint8_t octet[6];
} ie_mac_addr_t;

/** Well-known EtherType values for industrial protocols. */
typedef enum {
    IE_ETHERTYPE_IPV4        = 0x0800,
    IE_ETHERTYPE_ARP         = 0x0806,
    IE_ETHERTYPE_VLAN        = 0x8100,
    IE_ETHERTYPE_IPV6        = 0x86DD,
    IE_ETHERTYPE_PROFINET    = 0x8892,
    IE_ETHERTYPE_ETHERCAT    = 0x88A4,
    IE_ETHERTYPE_POWERLINK   = 0x88AB,
    IE_ETHERTYPE_SERCOS_III  = 0x88CD,
    IE_ETHERTYPE_PTP         = 0x88F7,
    IE_ETHERTYPE_LLDP        = 0x88CC,
    IE_ETHERTYPE_EIP         = 0x88B5,
    IE_ETHERTYPE_MRP         = 0x88E3,
} ie_ethertype_t;

/* ============================================================
 * L1: Frame Length Bounds
 * ============================================================ */

#define IE_FRAME_MIN_PAYLOAD  46
#define IE_FRAME_MAX_STD      1518
#define IE_FRAME_MAX_VLAN     1522
#define IE_FRAME_MAX_JUMBO    9000
#define IE_FRAME_HDR_BASE     14
#define IE_FRAME_CRC_LEN      4
#define IE_FRAME_PREAMBLE_LEN 8
#define IE_FRAME_IFG_MIN      12

/* ============================================================
 * L1: IEEE 802.1Q VLAN Tag (4 bytes)
 * ============================================================ */

/** VLAN priority code point (PCP): 3-bit field in 802.1Q tag.
 *  PCP 6-7: real-time cyclic I/O (highest)
 *  PCP 4-5: alarms / safety
 *  PCP 2-3: configuration / acyclic data
 *  PCP 0-1: best-effort (IT traffic) */
typedef enum {
    IE_PCP_BEST_EFFORT   = 0,
    IE_PCP_BACKGROUND    = 1,
    IE_PCP_EXCELLENT     = 2,
    IE_PCP_CRITICAL_APP  = 3,
    IE_PCP_VIDEO         = 4,
    IE_PCP_VOICE         = 5,
    IE_PCP_INTERNETWORK  = 6,
    IE_PCP_NETWORK_CTRL  = 7,
} ie_vlan_pcp_t;

/** A single 802.1Q VLAN tag = TPID (0x8100) + TCI (2 bytes).
 *  TCI = PCP(3) | DEI(1) | VID(12). */
typedef struct {
    uint16_t tpid;
    uint8_t  pcp:3;
    uint8_t  dei:1;
    uint16_t vid:12;
} ie_vlan_tci_t;

/* ============================================================
 * L1: Full Ethernet Frame (header + payload)
 *   Max buffer: 9000 bytes (jumbo frame for industrial cameras).
 * ============================================================ */

typedef struct {
    ie_mac_addr_t dst;
    ie_mac_addr_t src;
    uint16_t      ethertype;
    uint8_t       payload[9000];
    uint16_t      payload_len;
    uint32_t      fcs;
    uint8_t       has_vlan;
    ie_vlan_tci_t vlan_tag;
} ie_frame_t;

/* ============================================================
 * L2: Store-and-Forward vs Cut-Through
 * ============================================================ */

/** Forwarding mode of an industrial Ethernet switch port.
 *
 *  Store-and-Forward: Receive entire frame, verify CRC, then forward.
 *    Latency = frame_len/line_rate + lookup + queue_delay.
 *    Used when reliability > latency (safety, interlocking).
 *
 *  Cut-Through: Start forwarding after DA (first 6 bytes) received.
 *    Latency ~ 6*8/line_rate + lookup. Can forward corrupted frames.
 *    Used for motion control (< 31.25 us cycle, PROFINET IRT).
 *
 *  Fragment-Free: Wait for 64 bytes (min frame) before forwarding.
 *    Filters runt frames (< 64 bytes from half-duplex collisions). */
typedef enum {
    IE_FWD_STORE_AND_FORWARD = 0,
    IE_FWD_CUT_THROUGH       = 1,
    IE_FWD_FRAGMENT_FREE     = 2,
} ie_forwarding_mode_t;

/* ============================================================
 * L2: Auto-Negotiation (Clause 28, IEEE 802.3)
 * ============================================================ */

typedef enum {
    IE_SPEED_10M_HD   = (1 << 0),
    IE_SPEED_10M_FD   = (1 << 1),
    IE_SPEED_100M_HD  = (1 << 2),
    IE_SPEED_100M_FD  = (1 << 3),
    IE_SPEED_1000M_FD = (1 << 4),
} ie_link_capability_t;

/** Link partner status. Half-duplex forbidden in modern industrial
 *  Ethernet because CSMA/CD introduces non-deterministic delays. */
typedef struct {
    int             link_up;
    int             speed_mbps;
    int             full_duplex;
    ie_mac_addr_t   local_mac;
    const char     *medium_type;
} ie_port_status_t;

/* ============================================================
 * L2: Cyclic vs Acyclic Data (Industrial traffic pattern)
 * ============================================================ */

typedef enum {
    IE_TRAFFIC_CYCLIC_RT     = 0,
    IE_TRAFFIC_CYCLIC_NRT    = 1,
    IE_TRAFFIC_ACYCLIC_ALARM = 2,
    IE_TRAFFIC_ACYCLIC_CONF  = 3,
    IE_TRAFFIC_BEST_EFFORT   = 4,
} ie_traffic_class_t;

/* ============================================================
 * L3: CRC-32 / IEEE 802.3 FCS
 *
 * Generator polynomial:
 *   G(x) = x^32 + x^26 + x^23 + x^22 + x^16 + x^12 + x^11
 *        + x^10 + x^8 + x^7 + x^5 + x^4 + x^2 + x + 1
 *   = 0x104C11DB7 (33-bit, MSB implied)
 *
 * FCS covers DA, SA, length/type, payload, padding.
 * NOT preamble, SFD, or FCS itself.
 * CRC transmitted MSB first, computed LSB first (bit-reversed).
 * ============================================================ */

uint32_t ie_crc32_compute(const uint8_t *data, size_t len);
int ie_frame_verify_fcs(const ie_frame_t *frame);

/* ============================================================
 * Frame Construction / Parsing API
 * ============================================================ */

void ie_frame_init(ie_frame_t *frame,
                   const ie_mac_addr_t *dst,
                   const ie_mac_addr_t *src,
                   uint16_t ethertype);

int ie_frame_append_payload(ie_frame_t *frame,
                            const uint8_t *data, size_t len);

int ie_frame_insert_vlan(ie_frame_t *frame,
                         uint8_t pcp, uint8_t dei, uint16_t vid);

void ie_frame_finalize(ie_frame_t *frame);

size_t ie_frame_serialize(const ie_frame_t *frame,
                          uint8_t *buf, size_t buf_size);

int ie_frame_parse(const uint8_t *buf, size_t buf_len,
                   ie_frame_t *frame);

double ie_forwarding_latency_ns(size_t frame_len,
                                double line_rate_bps,
                                ie_forwarding_mode_t mode,
                                double lookup_ns,
                                int queue_depth);

int ie_max_frames_per_cycle(double cycle_time_us, size_t frame_len,
                            double line_rate_bps);

double ie_bandwidth_utilization(int frames_per_cycle,
                                size_t frame_len,
                                double cycle_time_us,
                                double line_rate_bps);

/* ============================================================
 * L3: Network Calculus -- Arrival Curve & Service Curve
 *
 *  alpha(t) = min(C*t + M, r*t + b)   (leaky-bucket + peak rate)
 *  where: C = line rate, M = max frame size, r = sustained, b = burst
 *
 *  beta(t) = R * max(0, t - T)        (rate-latency server)
 *  where: R = guaranteed rate, T = service latency
 * ============================================================ */

typedef struct {
    double peak_rate_bps;
    double sustained_bps;
    double burst_bits;
    double max_frame_bits;
} ie_arrival_curve_t;

typedef struct {
    double guaranteed_bps;
    double latency_ns;
} ie_service_curve_t;

/** Worst-case delay bound: D = T + b/R */
double ie_worst_case_delay_ns(const ie_arrival_curve_t *arrival,
                              const ie_service_curve_t *service);

/** Required buffer: B = b + r * T (max backlog at server input) */
double ie_required_buffer_bits(const ie_arrival_curve_t *arrival,
                               const ie_service_curve_t *service);

/** Returns 1 if r <= R (flow sustainable), 0 otherwise */
int ie_flow_is_sustainable(const ie_arrival_curve_t *arrival,
                           const ie_service_curve_t *service);

/** Max cascaded cut-through switches given latency budget.
 *  D_total = (frame_len*8/R) + N*t_lookup + (N-1)*(6*8/R) */
int ie_max_cascade_switches(double latency_budget_ns,
                            size_t frame_len,
                            double line_rate_bps,
                            double lookup_ns);

double ie_cascade_latency_ns(int n_switches,
                             size_t frame_len,
                             double line_rate_bps,
                             double lookup_ns);

/* ============================================================
 * MAC Address Utilities
 * ============================================================ */

int ie_mac_from_string(const char *str, ie_mac_addr_t *addr);
void ie_mac_to_string(const ie_mac_addr_t *addr, char *buf, size_t buf_size);
void ie_mac_from_profinet_name(const char *device_name, ie_mac_addr_t *addr);

/* ============================================================
 * L4: Shannon-Hartley Theorem for Industrial Ethernet
 *
 *  C = B * log2(1 + SNR)
 *
 *  For 100BASE-TX (MLT-3, 125 MHz symbol rate):
 *  Minimum SNR for target BER determines link quality budget.
 * ============================================================ */

/** Minimum SNR (linear, not dB) required for target rate.
 *  SNR_min = 2^(target_bps / bandwidth_hz) - 1 */
double ie_shannon_min_snr(double bandwidth_hz, double target_bps);

/** Nyquist Criterion for ISI-free Ethernet signalling.
 *  Symbol rate Rs <= 2*B. Returns 1 if satisfied, 0 if violated. */
int ie_nyquist_check(double bandwidth_hz, double symbol_rate_baud);

/** Metcalfe's Law: V proportional to n^2.
 *  Returns normalized value = (n_nodes)^2 / (baseline_nodes)^2 */
double ie_metcalfe_value(int n_nodes, int baseline_nodes);

#endif /* IE_FRAME_H */
