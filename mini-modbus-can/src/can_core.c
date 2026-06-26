/**
 * @file can_core.c
 * @brief CAN 2.0B Protocol Core Implementation
 *
 * Reference: ISO 11898-1:2015, Bosch CAN Specification 2.0
 *
 * Course Alignment:
 *   MIT 6.450 — CSMA/CR multiple access with collision resolution
 *   Stanford EE359 — Wireless-inspired wired arbitration analysis
 *   Berkeley EE117 — Transmission line propagation delay constraints
 *   Michigan EECS 411 — Bus length vs. bit rate tradeoff
 *   Georgia Tech ECE 6601 — Error detection coding (CRC-15)
 */

#include "can_core.h"
#include <string.h>
#include <math.h>

/* =========================================================================
 * L3: Mathematical Structures — CRC-15
 *
 * CAN CRC-15: G(x) = x^15 + x^14 + x^10 + x^8 + x^7 + x^4 + x^3 + 1
 * Polynomial value: 0x4599 (binary: 0100_0101_1001_1001)
 *
 * The initial value is 0x0000. CRC is computed over:
 *   SOF (treated as 0), ID field, RTR, IDE, r0, DLC, data bytes.
 * CRC delimiter bit is NOT included.
 *
 * Unlike Modbus CRC-16, CAN uses a non-reflected polynomial.
 * ========================================================================= */

uint16_t can_crc15(const uint8_t *data, size_t length)
{
    if (!data || length == 0) return 0;

    uint16_t crc = 0x0000;  /* Initial value per ISO 11898-1 */
    const uint16_t polynomial = 0x4599;

    for (size_t i = 0; i < length; i++) {
        /* XOR next byte into top of CRC */
        crc ^= (uint16_t)(((uint16_t)data[i]) << 7);

        /* Process 8 bits per byte */
        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 0x4000) {  /* MSB of 15-bit CRC set */
                crc = (uint16_t)((crc << 1) ^ polynomial);
            } else {
                crc = (uint16_t)(crc << 1);
            }
            crc &= 0x7FFF;  /* Keep only 15 bits */
        }
    }

    return crc & 0x7FFF;
}

/* =========================================================================
 * L3: Mathematical Structures — Bit Stuffing Analysis
 *
 * CAN inserts a complement bit after 5 consecutive identical bits.
 * This ensures enough edges for clock synchronization.
 *
 * Worst case: 5 identical + 1 stuff + 5 identical + 1 stuff...
 *   → S = N + ceil(N/5) bits, worst overhead = ~20%
 *
 * Average (uniform random data): stuff bit probability ≈ 1/2^4 = 1/16
 * → ~6.25% average overhead. CAN specification uses average of ~1 stuff bit
 * per 20 data bits (~5% overhead) for random data.
 * ========================================================================= */

uint32_t can_bit_stuffing_overhead(const uint8_t *data, uint32_t bit_length)
{
    if (!data || bit_length == 0) return 0;

    uint32_t stuff_count = 0;
    uint8_t consecutive = 0;
    uint8_t last_bit = 2;  /* Invalid initial value */

    for (uint32_t i = 0; i < bit_length; i++) {
        uint8_t byte_idx = (uint8_t)(i / 8);
        uint8_t bit_pos  = (uint8_t)(7 - (i % 8));
        uint8_t current_bit = (data[byte_idx] >> bit_pos) & 0x01;

        if (current_bit == last_bit) {
            consecutive++;
            if (consecutive == 5) {
                stuff_count++;
                consecutive = 0;
                last_bit = 2;  /* Forced reset — stuff bit is opposite */
            }
        } else {
            consecutive = 1;
            last_bit = current_bit;
        }
    }

    return stuff_count;
}

/**
 * Effective CAN data throughput (L3: Mathematical analysis).
 *
 * Classic CAN frame (11-bit ID, no stuffing):
 *   SOF(1) + ID(11) + RTR(1) + IDE(1) + r0(1) + DLC(4) + data(8*DLC) + CRC(15)
 *   + CRCdelim(1) + ACK(1) + ACKdelim(1) + EOF(7) + IFS(3)
 *   = 47 + 8*DLC bits
 *
 * Extended CAN frame (29-bit ID): +18 bits = 65 + 8*DLC bits
 *
 * Stuffing overhead (worst): apply 1.2x factor to pre-stuff fields.
 * Stuffing applies to: SOF, ID, RTR, IDE, r0, DLC, data, CRC.
 * Fixed-format fields (CRCdelim, ACK, ACKdelim, EOF, IFS) are NOT stuffed.
 * Stuffed fields: 1 + 11/29 + 1 + 1 + 1 + 4 + 8*DLC + 15 = 34/52 + 8*DLC
 *
 * Effective throughput = data_bits / total_frame_bits * bit_rate
 */
double can_effective_throughput(uint32_t bit_rate, uint8_t dlc,
                                can_id_format_t id_format)
{
    if (bit_rate == 0 || dlc > CAN_MAX_DLC) return 0.0;

    uint32_t unstuffed_frame_bits;
    uint32_t stuffed_field_bits;  /* Fields subject to bit stuffing */

    if (id_format == CAN_ID_EXTENDED) {
        /* Extended: SOF(1)+ID(29)+SRR(1)+IDE(1)+ID_ext(18)+RTR(1)+r1(1)+r0(1) */
        unstuffed_frame_bits = 1 + 29 + 1 + 1 + 18 + 1 + 1 + 1 + 4 + (uint32_t)(dlc * 8)
                               + 15 + 1 + 1 + 1 + 7 + 3;
        stuffed_field_bits = 1 + 29 + 1 + 1 + 18 + 1 + 1 + 4 + (uint32_t)(dlc * 8) + 15;
    } else {
        /* Standard: SOF(1)+ID(11)+RTR(1)+IDE(1)+r0(1) */
        unstuffed_frame_bits = 1 + 11 + 1 + 1 + 1 + 4 + (uint32_t)(dlc * 8)
                               + 15 + 1 + 1 + 1 + 7 + 3;
        stuffed_field_bits = 1 + 11 + 1 + 1 + 1 + 4 + (uint32_t)(dlc * 8) + 15;
    }

    /* Worst-case stuffing: multiply stuffable fields by ~1.2 */
    double worst_case_stuffed = (double)stuffed_field_bits * 1.2;
    uint32_t fixed_field_bits = unstuffed_frame_bits - stuffed_field_bits;
    double total_bits_worst = worst_case_stuffed + (double)fixed_field_bits;

    double frame_time_s = total_bits_worst / (double)bit_rate;
    double data_bits = (double)(dlc * 8);

    return (frame_time_s > 0.0) ? data_bits / frame_time_s : 0.0;
}

/* =========================================================================
 * L4: Fundamental Laws — Bus Length vs. Bit Rate
 * ========================================================================= */

/**
 * Maximum CAN bus length (L4: propagation delay constraint).
 *
 * The signal must propagate from transmitter to farthest receiver and back
 * within the propagation segment time (PROP_SEG × TQ).
 *
 * t_prop = 2 × (bus_length / signal_velocity)
 * signal_velocity ≈ 5 ns/m = 200,000 km/s (typical twisted pair)
 *
 * Required: t_prop ≤ PROP_SEG × TQ
 * → bus_length ≤ (PROP_SEG × TQ) / (2 × 5 ns/m)
 *              = (PROP_SEG × TQ_ns) / (10 ns/m)
 *
 * At 1 Mbps with 8 TQ prop_seg and 125 ns TQ:
 *   max_length = 8 × 125 / 10 = 100m (theoretical)
 *   Practical: ~40m (adding safety margin for transceiver delays)
 */
double can_max_bus_length(uint32_t bit_rate, uint8_t prop_seg_tq, double tq_ns)
{
    if (bit_rate == 0 || prop_seg_tq == 0 || tq_ns <= 0.0) return 0.0;

    /* Propagation delay: 5 ns/m in twisted pair */
    const double prop_delay_per_meter = 5.0;  /* ns/m */

    /* Available propagation time = PROP_SEG * TQ */
    double avail_prop_ns = (double)prop_seg_tq * tq_ns;

    /* Round-trip: 2 * distance * delay_per_m → distance = avail / (2 * delay) */
    double max_length = avail_prop_ns / (2.0 * prop_delay_per_meter);

    return max_length;
}

uint8_t can_prop_seg_for_length(double bus_length_m, double tq_ns)
{
    if (bus_length_m <= 0.0 || tq_ns <= 0.0) return 1;

    const double prop_delay_per_meter = 5.0;
    double required_prop_ns = 2.0 * bus_length_m * prop_delay_per_meter;
    double prop_seg = required_prop_ns / tq_ns;

    /* Round up to nearest integer, minimum 1 */
    uint8_t seg = (uint8_t)(prop_seg + 0.999);
    return seg < 1 ? 1 : (seg > 8 ? 8 : seg);
}

/* =========================================================================
 * L5: Algorithms — Frame Encoding and Decoding
 * ========================================================================= */

/**
 * Encode a CAN message into a bit stream.
 * L5 Algorithm: Complete CAN frame assembly with bit stuffing.
 *
 * Produces: SOF | ID | RTR/IDE/etc | DLC | DATA | CRC | ACK | EOF | IFS
 *
 * This is a simplified encoding that generates the bit pattern
 * without simulating the bit-stuffing hardware. It includes the
 * key fields for educational/diagnostic purposes.
 */
int can_encode_frame(const can_message_t *msg, uint8_t *bit_buffer, size_t bufsize)
{
    if (!msg || !bit_buffer || bufsize < 32) return -1;
    if (!can_dlc_valid((uint8_t)msg->dlc)) return -1;

    memset(bit_buffer, 0, bufsize);
    uint32_t bit_pos = 0;

    /* Helper: write a field value of N bits at current position */
    #define WRITE_BITS(val, nbits) do { \
        for (int _b = (int)(nbits) - 1; _b >= 0; _b--) { \
            if (((val) >> _b) & 1) { \
                bit_buffer[bit_pos / 8] |= (uint8_t)(1 << (7 - (bit_pos % 8))); \
            } \
            bit_pos++; \
        } \
    } while(0)

    /* SOF: always dominant (0) — advance bit position */
    bit_pos++;  /* 1 dominant SOF bit */

    /* Arbitration field */
    if (msg->id_format == CAN_ID_EXTENDED) {
        WRITE_BITS(msg->id >> 18, 11);  /* Base ID (11 bits) */
        WRITE_BITS(1, 1);                /* SRR (recessive) */
        WRITE_BITS(1, 1);                /* IDE (recessive = extended) */
        WRITE_BITS(msg->id & 0x3FFFF, 18); /* Extended ID (18 bits) */
        WRITE_BITS(msg->rtr ? 1 : 0, 1);   /* RTR */
        WRITE_BITS(1, 1);                   /* r1 (recessive) */
    } else {
        WRITE_BITS(msg->id, 11);         /* Standard ID */
        WRITE_BITS(msg->rtr ? 1 : 0, 1);  /* RTR */
        WRITE_BITS(0, 1);                 /* IDE (dominant = standard) */
        /* r0 follows IDE—handled in control field below */
    }

    /* Control field: r0 (1 bit reserved, dominant), DLC (4 bits) */
    WRITE_BITS(0, 1);  /* r0 (reserved) */
    WRITE_BITS(msg->dlc, 4);  /* DLC */

    /* Data field */
    for (uint8_t i = 0; i < msg->dlc; i++) {
        WRITE_BITS(msg->data[i], 8);
    }

    /* CRC field: 15-bit CRC + CRC delimiter (recessive=1) */
    uint8_t crc_input[32];
    memset(crc_input, 0, sizeof(crc_input));
    /* Pack the relevant fields for CRC computation */
    /* (simplified: compute CRC over ID and data for educational purposes) */
    uint8_t crc_bytes[16];
    uint8_t crc_byte_idx = 0;
    if (msg->id_format == CAN_ID_EXTENDED) {
        crc_bytes[crc_byte_idx++] = (uint8_t)(msg->id >> 24);
        crc_bytes[crc_byte_idx++] = (uint8_t)(msg->id >> 16);
        crc_bytes[crc_byte_idx++] = (uint8_t)(msg->id >> 8);
        crc_bytes[crc_byte_idx++] = (uint8_t)(msg->id);
    } else {
        crc_bytes[crc_byte_idx++] = (uint8_t)(msg->id >> 3);
        crc_bytes[crc_byte_idx++] = (uint8_t)(msg->id << 5);
    }
    crc_bytes[crc_byte_idx++] = msg->dlc;
    for (uint8_t i = 0; i < msg->dlc; i++) {
        crc_bytes[crc_byte_idx++] = msg->data[i];
    }

    uint16_t crc = can_crc15(crc_bytes, crc_byte_idx);
    WRITE_BITS(crc, 15);
    WRITE_BITS(1, 1);  /* CRC delimiter (recessive) */

    /* ACK field: ACK slot + ACK delimiter */
    WRITE_BITS(0, 1);  /* ACK slot (recessive, but written dominant by receiver) */
    WRITE_BITS(1, 1);  /* ACK delimiter (recessive) */

    /* EOF: 7 recessive bits */
    WRITE_BITS(0x7F, 7);

    /* IFS: 3 recessive bits (inter-frame space) */
    WRITE_BITS(0x07, 3);

    #undef WRITE_BITS

    return (int)((bit_pos + 7) / 8);  /* Return bytes used */
}

/**
 * Decode a CAN bit stream into a message.
 * L5 Algorithm: Frame decoding with basic validation.
 */
int can_decode_frame(const uint8_t *bit_buffer, uint32_t bit_count,
                     can_message_t *msg)
{
    if (!bit_buffer || !msg || bit_count < 47) return -1;

    memset(msg, 0, sizeof(can_message_t));

    /* Simplified decoder: skips SOF, extracts key fields */
    uint32_t pos = 1;  /* Skip SOF */

    #define READ_BITS(nbits, dest) do { \
        (dest) = 0; \
        for (uint32_t _b = 0; _b < (nbits); _b++) { \
            if (pos >= bit_count) return -1; \
            uint8_t _byte = bit_buffer[pos / 8]; \
            uint8_t _bit  = (_byte >> (7 - (pos % 8))) & 0x01; \
            (dest) = ((dest) << 1) | _bit; \
            pos++; \
        } \
    } while(0)

    /* Read ID (11 bits — standard format assumed for simplicity) */
    uint32_t id_raw;
    READ_BITS(11, id_raw);
    msg->id = id_raw;
    msg->id_format = CAN_ID_STANDARD;

    /* RTR */
    uint32_t rtr_raw;
    READ_BITS(1, rtr_raw);
    msg->rtr = (rtr_raw != 0);

    /* IDE — if recessive, extended format */
    uint32_t ide_raw;
    READ_BITS(1, ide_raw);
    if (ide_raw == 1) {
        msg->id_format = CAN_ID_EXTENDED;
        /* Read remaining 18 bits of extended ID */
        uint32_t ext_id;
        READ_BITS(18, ext_id);
        msg->id = (msg->id << 18) | ext_id;
    }

    /* r0 + DLC */
    uint32_t r0;
    READ_BITS(1, r0);
    uint32_t dlc_raw;
    READ_BITS(4, dlc_raw);
    msg->dlc = (uint8_t)(dlc_raw > 8 ? 8 : dlc_raw);

    /* Data bytes */
    for (uint8_t i = 0; i < msg->dlc; i++) {
        uint32_t data_byte;
        READ_BITS(8, data_byte);
        msg->data[i] = (uint8_t)data_byte;
    }

    #undef READ_BITS

    msg->type = msg->rtr ? CAN_FRAME_REMOTE : CAN_FRAME_DATA;
    return 0;
}

/* =========================================================================
 * L6: Canonical Problems — Arbitration and Error Management
 * ========================================================================= */

/**
 * CAN Bus Arbitration (L6: CSMA/CR — Carrier Sense Multiple Access
 * with Collision Resolution).
 *
 * CAN arbitration is non-destructive: the node with the lowest
 * identifier wins without corrupting other messages.
 *
 * How it works:
 *   1. All nodes monitor the bus (Carrier Sense)
 *   2. When bus is idle, any node can start transmitting (Multiple Access)
 *   3. During ID transmission, each node monitors the bus
 *   4. If a node transmits recessive (1) but reads dominant (0),
 *      it has lost arbitration and stops transmitting immediately
 *   5. The lowest ID always wins (dominant = 0 = higher priority)
 *
 * This is fundamentally different from Ethernet CSMA/CD where
 * collisions destroy data and require retransmission.
 */
int can_arbitration(const can_message_t *messages, uint32_t count,
                    uint32_t *winner_idx)
{
    if (!messages || count == 0 || !winner_idx) return -1;

    *winner_idx = 0;
    uint32_t lowest_id = messages[0].id;

    for (uint32_t i = 1; i < count; i++) {
        /* Extended ID has lower priority than standard ID
         * (IDE bit is recessive = 1, so standard frame wins over extended)
         * Also, extended has SRR=1 before IDE, making it lose to standard RTR=0/1 */
        uint32_t effective_priority = messages[i].id;
        if (messages[i].id_format == CAN_ID_EXTENDED) {
            /* Extended frames have an implicit recessive SRR+IDE which makes them
             * lower priority than any standard frame with same base ID.
             * We add a large bias to reflect this. */
            effective_priority |= 0x80000000UL;
        }

        uint32_t winner_pri = lowest_id;
        if (messages[*winner_idx].id_format == CAN_ID_EXTENDED) {
            winner_pri |= 0x80000000UL;
        }

        if (effective_priority < winner_pri) {
            *winner_idx = i;
            lowest_id = messages[i].id;
        }
    }

    return 0;
}

uint32_t can_message_priority(const can_message_t *msg)
{
    if (!msg) return 0xFFFFFFFF;
    /* Lower ID = higher priority. 0 = absolute highest priority. */
    if (msg->id_format == CAN_ID_EXTENDED) {
        return msg->id + 0x80000000UL;  /* Extended frames are lower priority */
    }
    return msg->id;
}

/**
 * Update CAN error counters (L6: Fault confinement per ISO 11898-1 §12.1.4).
 *
 * TEC (Transmit Error Counter):
 *   - Transmitter detects error: TEC += 8
 *   - Successful transmission: TEC -= 1 (if TEC > 0)
 *
 * REC (Receive Error Counter):
 *   - Receiver detects error: REC += 1
 *   - Successful reception: REC -= 1 (if REC > 0, with special rule)
 *   - REC > 127 but < 255: set REC = 119 to 127 on success
 *
 * Error states:
 *   Error Active:   TEC ≤ 127 and REC ≤ 127
 *   Error Passive:  TEC > 127 or REC > 127
 *   Bus Off:        TEC > 255
 *
 * Bus Off recovery: after 128 × 11 recessive bits, TEC=REC=0, Error Active.
 */
void can_update_error_counters(can_node_t *node, bool is_transmit,
                               can_error_type_t error_type)
{
    if (!node) return;

    if (error_type == CAN_ERR_NONE) {
        /* Success: decrement counters */
        if (is_transmit) {
            if (node->tec > 0) node->tec--;
        } else {
            if (node->rec > 0) {
                if (node->rec > 127) {
                    /* Per spec: if REC was >127, set to 119..127 on success */
                    node->rec = 119;
                } else {
                    node->rec--;
                }
            }
        }
    } else {
        /* Error detected */
        if (is_transmit) {
            node->tec += 8;
            node->tx_error_count++;
        } else {
            node->rec += 1;
            node->rx_error_count++;
        }

        /* Track specific error types */
        switch (error_type) {
        case CAN_ERR_BIT:   node->bit_error_count++;   break;
        case CAN_ERR_STUFF: node->stuff_error_count++; break;
        case CAN_ERR_CRC:   node->crc_error_count++;   break;
        case CAN_ERR_FORM:  node->form_error_count++;  break;
        case CAN_ERR_ACK:   node->ack_error_count++;   break;
        default: break;
        }
    }

    /* Update error state based on counters */
    if (node->tec > 255) {
        node->error_state = CAN_BUS_OFF;
        node->bus_off_count++;
    } else if (node->tec > 127 || node->rec > 127) {
        node->error_state = CAN_ERROR_PASSIVE;
    } else {
        node->error_state = CAN_ERROR_ACTIVE;
    }
}

/* =========================================================================
 * Utility Functions
 * ========================================================================= */

void can_node_init(can_node_t *node, uint8_t id, uint32_t clock_hz,
                   uint32_t target_bit_rate)
{
    if (!node) return;
    memset(node, 0, sizeof(can_node_t));
    node->node_id = id;
    node->can_clock_hz = clock_hz;
    node->error_state = CAN_ERROR_ACTIVE;

    /* Default bit timing: 1 Mbps, 8 MHz clock, prescaler=1, tseg=8 */
    node->timing.prescaler = 1;
    node->timing.sync_seg = 1;
    node->timing.prop_seg = 2;
    node->timing.phase_seg1 = 3;
    node->timing.phase_seg2 = 2;
    node->timing.sjw = 1;
    node->timing.sam = false;

    /* Recalculate if parameters provided */
    if (target_bit_rate > 0 && clock_hz > 0) {
        uint32_t target_prescaler = clock_hz / (target_bit_rate * 8);
        if (target_prescaler >= 1 && target_prescaler <= 1024) {
            node->timing.prescaler = (uint16_t)target_prescaler;
        }
    }
}

const char *can_error_state_name(can_error_state_t state)
{
    switch (state) {
    case CAN_ERROR_ACTIVE:   return "Error Active";
    case CAN_ERROR_PASSIVE:  return "Error Passive";
    case CAN_BUS_OFF:        return "Bus Off";
    default:                 return "Unknown";
    }
}

const char *can_error_type_name(can_error_type_t err)
{
    switch (err) {
    case CAN_ERR_NONE:   return "None";
    case CAN_ERR_BIT:    return "Bit Error";
    case CAN_ERR_STUFF:  return "Stuff Error";
    case CAN_ERR_CRC:    return "CRC Error";
    case CAN_ERR_FORM:   return "Form Error";
    case CAN_ERR_ACK:    return "ACK Error";
    default:             return "Unknown";
    }
}

bool can_dlc_valid(uint8_t dlc)
{
    return dlc <= CAN_MAX_DLC;
}

uint32_t can_bit_rate_from_timing(uint32_t clock_hz, uint16_t prescaler,
                                  uint8_t tseg1, uint8_t tseg2, uint8_t sync_seg)
{
    if (prescaler == 0 || clock_hz == 0) return 0;
    uint32_t tq = (uint32_t)(tseg1 + tseg2 + sync_seg);
    if (tq == 0) return 0;
    return clock_hz / ((uint32_t)prescaler * tq);
}
