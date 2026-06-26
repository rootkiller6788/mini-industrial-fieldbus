/**
 * @file can_core.h
 * @brief CAN (Controller Area Network) 2.0B Protocol Core
 *
 * Reference: ISO 11898-1:2015, Bosch CAN Specification 2.0
 * Reference: SAE J1939 (for 29-bit identifiers)
 *
 * Knowledge Coverage:
 *   L1 Definitions: Frame types, identifier formats, error types
 *   L2 Core Concepts: CSMA/CR arbitration, bit stuffing, error confinement
 *   L3 Math Structures: CRC-15, bit timing calculation, synchronization
 *   L4 Fundamental Laws: Bus length ↔ bit rate relation, propagation delay
 *   L5 Algorithms: Frame encode/decode, bit stuffing/unstuffing, CRC
 *   L6 Canonical Problems: Data frame transmission, error detection scenarios
 */

#ifndef CAN_CORE_H
#define CAN_CORE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* =========================================================================
 * L1: Definitions — CAN Frame Types
 * ISO 11898-1 defines four frame types.
 * ========================================================================= */

typedef enum {
    CAN_FRAME_DATA    = 0,  /**< Data frame: carries 0-8 bytes of payload */
    CAN_FRAME_REMOTE  = 1,  /**< Remote frame: requests data from another node */
    CAN_FRAME_ERROR   = 2,  /**< Error frame: transmitted when error detected */
    CAN_FRAME_OVERLOAD = 3  /**< Overload frame: requests extra delay */
} can_frame_type_t;

/* =========================================================================
 * L1: Definitions — CAN Identifier Formats
 * ========================================================================= */

typedef enum {
    CAN_ID_STANDARD = 0,  /**< 11-bit identifier (CAN 2.0A), max 2048 messages */
    CAN_ID_EXTENDED = 1   /**< 29-bit identifier (CAN 2.0B), max ~537 million messages */
} can_id_format_t;

/* =========================================================================
 * L1: Definitions — CAN Error Types (5 types per ISO 11898-1)
 * ========================================================================= */

typedef enum {
    CAN_ERR_NONE      = 0,  /**< No error */
    CAN_ERR_BIT       = 1,  /**< Bit error: transmitter monitors bus, sees different bit */
    CAN_ERR_STUFF     = 2,  /**< Stuff error: 6 consecutive equal bits detected */
    CAN_ERR_CRC       = 3,  /**< CRC error: receiver CRC mismatch */
    CAN_ERR_FORM      = 4,  /**< Form error: fixed-format bit field violation */
    CAN_ERR_ACK       = 5   /**< ACK error: transmitter didn''t see dominant ACK slot */
} can_error_type_t;

/* =========================================================================
 * L1: Definitions — CAN Error States (Fault Confinement)
 * ISO 11898-1 specifies three error states based on TEC/REC counters.
 * ========================================================================= */

typedef enum {
    CAN_ERROR_ACTIVE   = 0,  /**< TEC ≤ 127 and REC ≤ 127: normal operation */
    CAN_ERROR_PASSIVE  = 1,  /**< TEC > 127 or REC > 127: restricted operation */
    CAN_BUS_OFF        = 2   /**< TEC > 255: node disconnected from bus */
} can_error_state_t;

/* =========================================================================
 * L1: Definitions — CAN Data Frame Structure
 * ========================================================================= */

#define CAN_MAX_DLC          8     /**< Maximum Data Length Code (classic CAN) */
#define CAN_STANDARD_ID_MASK 0x7FF /**< 11-bit mask */
#define CAN_EXTENDED_ID_MASK 0x1FFFFFFF /**< 29-bit mask */
#define CAN_MAX_FRAME_LENGTH 128   /**< Max bits in a CAN frame (worst case) */

/**
 * @brief CAN Message (Data/Remote Frame)
 * L1: Core definition — the fundamental CAN communication unit.
 *
 * A data frame carries: ID, control field (IDE, r0, DLC), 0-8 data bytes, CRC.
 * Priority: lowest ID value = highest priority (dominant bits win arbitration).
 */
typedef struct {
    uint32_t id;              /**< 11-bit (standard) or 29-bit (extended) identifier */
    can_id_format_t id_format;/**< Standard (11-bit) or Extended (29-bit) */
    can_frame_type_t type;    /**< DATA or REMOTE */
    uint8_t  dlc;             /**< Data Length Code: 0-8 bytes */
    uint8_t  data[CAN_MAX_DLC]; /**< Payload (0-8 bytes) */
    bool     rtr;             /**< Remote Transmission Request (1=remote frame) */
    bool     ide;             /**< Identifier Extension (1=extended format) */
} can_message_t;

/* =========================================================================
 * L1: Definitions — CAN Bit Timing
 * Reference: ISO 11898-1 §12.8
 *
 * Nominal Bit Time (NBT) = SYNC_SEG + PROP_SEG + PHASE_SEG1 + PHASE_SEG2
 * Each segment is in Time Quanta (TQ), where 1 TQ = 1 / (CAN clock freq * prescaler).
 *
 * Common bit rates: 1 Mbps, 500 kbps, 250 kbps, 125 kbps.
 * ========================================================================= */

/**
 * @brief CAN bit timing parameters
 * L1: All time segments expressed in Time Quanta (TQ).
 */
typedef struct {
    uint16_t prescaler;       /**< Baud rate prescaler (1-1024) */
    uint8_t  sync_seg;        /**< Synchronization segment: always 1 TQ */
    uint8_t  prop_seg;        /**< Propagation segment: 1-8 TQ */
    uint8_t  phase_seg1;      /**< Phase buffer segment 1: 1-8 TQ */
    uint8_t  phase_seg2;      /**< Phase buffer segment 2: 1-8 TQ */
    uint8_t  sjw;             /**< Synchronization Jump Width: 1-4 TQ */
    bool     sam;             /**< Sampling mode: 0=single, 1=triple */
} can_bit_timing_t;

/* =========================================================================
 * L2: Core Concepts — CAN Node Context
 * ========================================================================= */

/**
 * @brief CAN Node (Controller) Context
 * L2: Complete state of a CAN controller per ISO 11898-1.
 *
 * Each node maintains transmit/receive error counters for fault confinement.
 * The error state transitions are central to CAN''s robustness:
 *   Error Active → Error Passive when TEC > 127 or REC > 127
 *   Error Passive → Bus Off when TEC > 255
 *   Bus Off → Error Active after 128 occurrences of 11 recessive bits
 */
typedef struct {
    /* Node identity */
    uint8_t node_id;           /**< Logical node identifier */

    /* L2: Fault confinement counters (ISO 11898-1 §12.1.4) */
    uint16_t tec;              /**< Transmit Error Counter: 0-255 */
    uint16_t rec;              /**< Receive Error Counter: 0-255+ */
    can_error_state_t error_state; /**< Derived from TEC/REC */

    /* L5: Bit timing */
    can_bit_timing_t timing;
    uint32_t can_clock_hz;     /**< CAN peripheral clock frequency */

    /* L5: Statistics */
    uint32_t tx_frame_count;   /**< Successfully transmitted frames */
    uint32_t rx_frame_count;   /**< Successfully received frames */
    uint32_t tx_error_count;   /**< Transmit errors detected */
    uint32_t rx_error_count;   /**< Receive errors detected */
    uint32_t stuff_error_count;/**< Bit stuffing violations */
    uint32_t crc_error_count;  /**< CRC mismatches */
    uint32_t form_error_count; /**< Format violations */
    uint32_t ack_error_count;  /**< Missing ACK from any receiver */
    uint32_t bit_error_count;  /**< Transmitted bit != monitored bit */
    uint32_t bus_off_count;    /**< Times node entered bus-off state */
    uint32_t overload_count;   /**< Overload frames transmitted/received */

    /* L4: Estimated bus parameters */
    double   bus_length_m;     /**< Estimated bus length in meters */
    bool     termination_valid;/**< Whether 120Ω termination detected */
} can_node_t;

/* =========================================================================
 * L3: Math Structures — CRC-15
 * ========================================================================= */

/**
 * @brief Compute CAN CRC-15
 * L3: Mathematical structure — CAN uses CRC-15 with generator polynomial
 *     G(x) = x^15 + x^14 + x^10 + x^8 + x^7 + x^4 + x^3 + 1 (0x4599)
 *
 * The CRC covers: start-of-frame (implicit), arbitration field, control field,
 * and data field. CRC delimiter is not included.
 *
 * Reference: ISO 11898-1:2015, §10.4.2.2
 *
 * Complexity: O(n) where n is the number of data bits.
 *
 * @param data   Message bytes (including ID, control, data fields)
 * @param length Number of bytes
 * @return 15-bit CRC value
 */
uint16_t can_crc15(const uint8_t *data, size_t length);

/* =========================================================================
 * L3: Math Structures — Bit Stuffing
 * ========================================================================= */

/**
 * @brief Calculate bit stuffing overhead for a given payload
 * L3: Mathematical analysis — after 5 consecutive identical bits,
 *     a stuff bit of opposite polarity is inserted.
 *
 * Worst case: 5N/4 overhead. Average: ~N/20 overhead for random data.
 *
 * @param data      Byte buffer
 * @param bit_length Total number of original bits
 * @return Estimated number of stuff bits that will be added
 */
uint32_t can_bit_stuffing_overhead(const uint8_t *data, uint32_t bit_length);

/**
 * @brief Maximum theoretical CAN bus throughput
 * L3: Calculates effective data throughput considering framing overhead.
 *
 * Classic CAN frame overhead (no stuffing):
 *   SOF(1) + ID(11/29) + RTR(1) + IDE(1) + r0(1) + DLC(4) + data(8N) + CRC(15)
 *   + CRCdelim(1) + ACK(1) + ACKdelim(1) + EOF(7) + IFS(3) = ~47 + 8N bits
 *
 * With worst-case stuffing: ~1.2x overhead.
 *
 * @param bit_rate     Nominal bit rate (e.g., 1000000 for 1 Mbps)
 * @param dlc          Data length (0-8 bytes)
 * @param id_format    Standard (11-bit) or Extended (29-bit)
 * @return Effective data throughput in bits per second
 */
double can_effective_throughput(uint32_t bit_rate, uint8_t dlc,
                                can_id_format_t id_format);

/* =========================================================================
 * L4: Fundamental Laws — Bus Length Constraints
 * ========================================================================= */

/**
 * @brief Maximum CAN bus length at given bit rate
 * L4: Fundamental law — propagation delay constraint.
 *
 * The signal must propagate to the farthest node and back within
 * the propagation segment time. At 1 Mbps, max ~40m; at 125 kbps, max ~500m.
 *
 * Based on: t_prop ≤ PROP_SEG × TQ
 * where t_prop = 2 × (bus_length / signal_velocity)
 * signal_velocity ≈ 5 ns/m in typical twisted pair (200,000 km/s)
 *
 * @param bit_rate     Nominal bit rate in bps
 * @param prop_seg_tq  Propagation segment in time quanta
 * @param tq_ns        Time quantum in nanoseconds
 * @return Maximum bus length in meters
 */
double can_max_bus_length(uint32_t bit_rate, uint8_t prop_seg_tq, double tq_ns);

/**
 * @brief Calculate required propagation segment for given bus length
 * L4: Inverse of can_max_bus_length — given length, compute prop_seg.
 *
 * @param bus_length_m Desired bus length in meters
 * @param tq_ns        Time quantum in nanoseconds
 * @return Required PROP_SEG in TQ (rounded up)
 */
uint8_t can_prop_seg_for_length(double bus_length_m, double tq_ns);

/* =========================================================================
 * L5: Algorithms — Frame Encoding and Decoding
 * ========================================================================= */

/**
 * @brief Encode a CAN message into bit-level representation for transmission
 * L5: Algorithm — complete CAN frame encoding
 *
 * Produces the full CAN frame bit sequence including:
 * SOF, arbitration, control, data, CRC, ACK, EOF, IFS fields.
 * Applies bit stuffing per ISO 11898-1 rules.
 *
 * @param msg         CAN message to encode
 * @param bit_buffer  Output bit buffer (should be at least 256 bits = 32 bytes)
 * @param bufsize     Size of buffer in bytes
 * @return Number of bits encoded, or -1 on error
 */
int can_encode_frame(const can_message_t *msg, uint8_t *bit_buffer, size_t bufsize);

/**
 * @brief Decode a CAN bit stream into a message
 * L5: Algorithm — frame decoding with destuffing and CRC validation
 *
 * @param bit_buffer  Received bit stream
 * @param bit_count   Number of bits
 * @param msg         Output decoded message
 * @return 0 on success, error code on failure
 */
int can_decode_frame(const uint8_t *bit_buffer, uint32_t bit_count,
                     can_message_t *msg);

/* =========================================================================
 * L6: Canonical Problems — CAN Operations
 * ========================================================================= */

/**
 * @brief Perform arbitration between multiple CAN messages
 * L6: Canonical problem — CSMA/CR (Carrier Sense Multiple Access / Collision Resolution)
 *
 * In CAN, the bus is a wired-AND: dominant (0) overrides recessive (1).
 * The node with the lowest ID wins arbitration without message loss.
 *
 * @param messages   Array of CAN messages contending for bus access
 * @param count      Number of messages
 * @param winner_idx Output: index of the winning message (lowest ID)
 * @return 0 on success
 */
int can_arbitration(const can_message_t *messages, uint32_t count,
                    uint32_t *winner_idx);

/**
 * @brief Update error counters based on detected error
 * L6: Canonical problem — ISO 11898-1 fault confinement rules
 *
 * Error rules per ISO 11898-1 §12.1.4:
 *   - Transmitter detects error: TEC += 8
 *   - Receiver detects error: REC += 1
 *   - Successful transmission: TEC -= 1 (if TEC > 0)
 *   - Successful reception: REC -= 1 (if REC > 127), else REC = 119-127 → set to 119-127
 *
 * @param node        CAN node context
 * @param is_transmit true if node was transmitting
 * @param error_type  Type of error detected (NONE for success)
 */
void can_update_error_counters(can_node_t *node, bool is_transmit,
                               can_error_type_t error_type);

/**
 * @brief Determine a CAN message''s arbitration priority
 * L6: Lower numerical ID = higher priority on CAN bus.
 *
 * @param msg CAN message
 * @return Effective priority (0 = highest priority)
 */
uint32_t can_message_priority(const can_message_t *msg);

/* =========================================================================
 * Utility Functions
 * ========================================================================= */

void can_node_init(can_node_t *node, uint8_t id, uint32_t clock_hz,
                   uint32_t target_bit_rate);

const char *can_error_state_name(can_error_state_t state);

const char *can_error_type_name(can_error_type_t err);

bool can_dlc_valid(uint8_t dlc);

/** Calculate actual bit rate from timing parameters */
uint32_t can_bit_rate_from_timing(uint32_t clock_hz, uint16_t prescaler,
                                  uint8_t tseg1, uint8_t tseg2, uint8_t sync_seg);

#endif /* CAN_CORE_H */
