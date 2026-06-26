/**
 * @file fbg_frame.c
 * @brief Frame parsing, validation, and serialization (L2/L5)
 *
 * L2: Protocol-agnostic frame abstraction (universal frame)
 * L5: Frame auto-detection algorithm, parsing state machines
 *
 * Reference: IEC 61158 (Fieldbus), ISO 11898 (CAN), MODBUS spec
 */

#include "fbg_frame.h"
#include <string.h>

/*===========================================================================
 * L1/L2: Frame Size Tables
 *===========================================================================*/

uint16_t fbg_min_frame_size(fbg_bus_type_t bus)
{
    switch (bus) {
    case FBG_BUS_MODBUS_RTU:   return 4;   /* addr+fc+crc16(2) */
    case FBG_BUS_MODBUS_ASCII: return 10;  /* '':''+addr(2)+fc(2)+lrc(2)+CRLF(2) */
    case FBG_BUS_MODBUS_TCP:   return 12;  /* MBAP(7)+fc(1)+data(0)+optional */
    case FBG_BUS_CAN_20A:      return 47;  /* min bits, ≈6 bytes effective */
    case FBG_BUS_CAN_20B:      return 67;  /* min bits, ≈9 bytes effective */
    case FBG_BUS_PROFIBUS_DP:  return 6;   /* SD1: shortest frame */
    case FBG_BUS_ETHERCAT:     return 64;  /* Min Ethernet frame with datagram */
    case FBG_BUS_PROFINET:     return 64;  /* Min Ethernet frame */
    case FBG_BUS_ETHERNET_IP:  return 64;
    default: return 0;
    }
}

uint16_t fbg_max_frame_size(fbg_bus_type_t bus)
{
    switch (bus) {
    case FBG_BUS_MODBUS_RTU:    return MODBUS_RTU_MAX_FRAME;
    case FBG_BUS_MODBUS_TCP:    return MODBUS_TCP_MAX_FRAME;
    case FBG_BUS_MODBUS_ASCII:  return 513;  /* 256*2 + start + LRC + CRLF ≈ 516 */
    case FBG_BUS_CAN_20A:
    case FBG_BUS_CAN_20B:
    case FBG_BUS_DEVICENET:
    case FBG_BUS_CANOPEN:       return 13;    /* ~108 bits + stuff ≈ 13 bytes */
    case FBG_BUS_PROFIBUS_DP:   return 255;
    case FBG_BUS_PROFIBUS_PA:   return 255;
    case FBG_BUS_PROFINET:      return 1536;
    case FBG_BUS_ETHERCAT:      return 1536;
    case FBG_BUS_ETHERNET_IP:   return 1536;
    case FBG_BUS_CC_LINK:       return 918;
    default: return FBG_MAX_FRAME_SIZE;
    }
}

/*===========================================================================
 * CRC Computation Wrappers (delegated to fbg_crc.c for full implementations)
 * These are protocol-specific convenience wrappers.
 *===========================================================================*/

/* Forward declaration — actual CRC implementations are in fbg_crc.c */
extern uint16_t fbg_crc16_modbus(const uint8_t *data, uint32_t data_len);
extern uint16_t fbg_crc15_can(const uint8_t *data, uint32_t data_len);
extern uint8_t  fbg_checksum_profibus(const uint8_t *data, uint32_t data_len);

uint16_t fbg_modbus_rtu_crc16(const uint8_t *data, uint16_t len)
{
    return fbg_crc16_modbus(data, (uint32_t)len);
}

uint8_t fbg_profibus_fcs(const uint8_t *data, uint16_t len)
{
    return fbg_checksum_profibus(data, (uint32_t)len);
}

uint16_t fbg_can_crc15(const uint8_t *data, uint16_t len)
{
    return fbg_crc15_can(data, (uint32_t)len);
}

/*===========================================================================
 * L5: Modbus RTU Frame Parser
 *
 * MODBUS over Serial Line V1.02 specification:
 *   Frame: [SlaveAddr(1)] [FC(1)] [Data(0-252)] [CRC16 LE(2)]
 *   Valid slave addresses: 1-247
 *   Broadcast address: 0 (no response)
 *   Inter-frame gap: ≥ 3.5 character times
 *===========================================================================*/

fbg_error_t fbg_parse_modbus_rtu(const uint8_t *data, uint16_t len,
                                  modbus_rtu_frame_t *frame)
{
    if (!data || !frame) return FBG_ERR_PARAM_INVALID;
    if (len < MODBUS_RTU_MIN_FRAME) return FBG_ERR_FRAME_TOO_SHORT;
    if (len > MODBUS_RTU_MAX_FRAME) return FBG_ERR_FRAME_TOO_LONG;

    memset(frame, 0, sizeof(*frame));

    frame->address      = data[MODBUS_RTU_ADDR_OFF];
    frame->function_code = data[MODBUS_RTU_FC_OFF];

    /* CRC is at the end, little-endian: [CRC_LO, CRC_HI] */
    uint16_t crc_offset = len - MODBUS_RTU_CRC_LEN;
    frame->crc_received = (uint16_t)data[crc_offset] |
                          ((uint16_t)data[crc_offset + 1] << 8);

    /* Compute CRC over everything except the CRC field itself */
    frame->crc_computed = fbg_modbus_rtu_crc16(data, crc_offset);
    frame->crc_valid    = (frame->crc_received == frame->crc_computed);

    /* Extract data (between FC and CRC) */
    if (len > MODBUS_RTU_DATA_OFF + MODBUS_RTU_CRC_LEN) {
        frame->data_len = len - MODBUS_RTU_DATA_OFF - MODBUS_RTU_CRC_LEN;
    } else {
        frame->data_len = 0;
    }

    if (frame->data_len > 0 && frame->data_len <= 252) {
        memcpy(frame->data, data + MODBUS_RTU_DATA_OFF, frame->data_len);
    }

    /* Check function code validity */
    if (frame->function_code & MB_FC_ERROR_MASK) {
        /* Error response: exception code in data[0] */
        if (frame->data_len >= 1) {
            frame->exception = (modbus_exception_t)frame->data[0];
        }
    } else {
        frame->exception = MB_EX_NONE;
    }

    /* Address validation: 0 = broadcast, 1-247 = unicast */
    if (frame->address > 247 && frame->address != 255) {
        /* Addresses 248-254 are reserved */
        return FBG_ERR_ADDR_OUT_OF_RANGE;
    }

    if (!frame->crc_valid) {
        return FBG_ERR_CRC_MISMATCH;
    }

    return FBG_OK;
}

/*===========================================================================
 * L5: CAN Frame Parser (ISO 11898-1)
 *
 * CAN frame structure (standard 11-bit ID):
 *   [SOF(1)] [ID(11)] [RTR(1)] [IDE(1)] [r0(1)] [DLC(4)] [Data(0-64bits)] [CRC(15)] [CRCdel(1)]
 *   [ACK(1)] [ACKdel(1)] [EOF(7)] [IFS(3)]
 *
 * This parser assumes the raw bits have already been destuffed and framed.
 * Input is the decoded frame content (ID, DLC, data, CRC).
 *===========================================================================*/

fbg_error_t fbg_parse_can(const uint8_t *data, uint16_t len,
                           can_frame_t *frame)
{
    if (!data || !frame) return FBG_ERR_PARAM_INVALID;

    /* Minimum CAN frame after destuffing: ID(2) + DLC/ctrl(1) + CRC(2) */
    if (len < 5) return FBG_ERR_FRAME_TOO_SHORT;

    memset(frame, 0, sizeof(*frame));

    /* Parse identifier and flags from first 2 bytes */
    uint16_t id_flags = ((uint16_t)data[0] << 8) | data[1];

    /* Check IDE bit (bit 3 of data[1] in standard 11-bit encoding) */
    frame->is_extended = (id_flags & 0x0008) ? true : false;

    if (frame->is_extended) {
        /* 29-bit identifier: upper 11 bits in id_flags[15:5], lower 18 in next bytes */
        frame->identifier = ((id_flags >> 5) & 0x07FF) << 18;
        if (len >= 4) {
            frame->identifier |= ((uint32_t)data[2] << 10) | (data[3] >> 6);
        }
    } else {
        /* 11-bit identifier */
        frame->identifier = (id_flags >> 5) & 0x07FF;
    }

    /* DLC: 4 bits, valid range 0-8 (9-15 indicate 8 bytes in CAN FD but not in classic CAN) */
    uint8_t offset = frame->is_extended ? 4 : 2;
    if (len <= offset) return FBG_ERR_FRAME_TOO_SHORT;

    uint8_t dlc = data[offset] & 0x0F;
    if (dlc > CAN_MAX_DATA_LEN) {
        /* For classic CAN, DLC > 8 is invalid */
        return FBG_ERR_PARAM_INVALID;
    }
    frame->data_len = dlc;

    /* Copy data bytes */
    if (frame->data_len > 0) {
        if (len < offset + 1 + frame->data_len) {
            return FBG_ERR_FRAME_TOO_SHORT;
        }
        memcpy(frame->data, data + offset + 1, frame->data_len);
    }

    /* CRC is after data */
    uint16_t crc_offset = offset + 1 + frame->data_len;
    if (len >= crc_offset + 2) {
        frame->crc_received = ((uint16_t)data[crc_offset] << 8) | data[crc_offset + 1];
        /* Compute CRC over ID + control + data */
        frame->crc_computed = fbg_crc15_can(data, crc_offset);
        frame->crc_valid = (frame->crc_received == frame->crc_computed);
    }

    return frame->crc_valid ? FBG_OK : FBG_ERR_CRC_MISMATCH;
}

/*===========================================================================
 * L5: PROFIBUS Frame Parser (IEC 61158 Type 3)
 *===========================================================================*/

fbg_error_t fbg_parse_profibus(const uint8_t *data, uint16_t len,
                                profibus_frame_t *frame)
{
    if (!data || !frame) return FBG_ERR_PARAM_INVALID;
    if (len < 6) return FBG_ERR_FRAME_TOO_SHORT;

    memset(frame, 0, sizeof(*frame));

    frame->start_delim = data[0];

    switch (frame->start_delim) {
    case PROFIBUS_SD1:
        /* Fixed length: SD1 DA SA FC FCS ED = 6 bytes */
        if (len < 6) return FBG_ERR_FRAME_TOO_SHORT;
        frame->dest_addr    = data[1];
        frame->src_addr     = data[2];
        frame->function_code = data[3];
        frame->data_len     = 0;
        frame->fcs_received = data[4];
        break;

    case PROFIBUS_SD2:
        /* Variable length: SD2 LE LEr SD2 DA SA FC DU(0-246) FCS ED */
        if (len < 9) return FBG_ERR_FRAME_TOO_SHORT;
        {
            uint8_t le = data[1];
            uint8_t ler = data[2];
            if (le != ler) return FBG_ERR_CHECK_FAILED; /* LE must match LEr */
            if (data[3] != PROFIBUS_SD2) return FBG_ERR_CHECK_FAILED;
            frame->dest_addr    = data[4];
            frame->src_addr     = data[5];
            frame->function_code = data[6];
            frame->data_len     = (le > 3) ? (le - 3) : 0;
            if (frame->data_len > PROFIBUS_MAX_DATA_LEN) {
                return FBG_ERR_FRAME_TOO_LONG;
            }
            if (frame->data_len > 0) {
                memcpy(frame->data, data + 7, frame->data_len);
            }
            frame->fcs_received = data[7 + frame->data_len];
        }
        break;

    case PROFIBUS_SD3:
        /* Fixed data: SD3 DA SA FC DU(8) FCS ED = 14 bytes */
        if (len < 14) return FBG_ERR_FRAME_TOO_SHORT;
        frame->dest_addr    = data[1];
        frame->src_addr     = data[2];
        frame->function_code = data[3];
        frame->data_len     = 8;
        memcpy(frame->data, data + 4, 8);
        frame->fcs_received = data[12];
        break;

    case PROFIBUS_SD4:
        /* Token frame: SD4 DA SA = 3 bytes */
        frame->dest_addr    = data[1];
        frame->src_addr     = data[2];
        frame->function_code = 0;
        frame->data_len     = 0;
        frame->fcs_received = 0;
        frame->fcs_valid    = true;
        return FBG_OK;

    default:
        return FBG_ERR_UNKNOWN_PROTOCOL;
    }

    /* Compute FCS: arithmetic sum over specified range mod 256 */
    if (frame->start_delim == PROFIBUS_SD1) {
        frame->fcs_computed = fbg_profibus_fcs(data + 1, 3);
    } else if (frame->start_delim == PROFIBUS_SD2) {
        frame->fcs_computed = fbg_profibus_fcs(data + 4, 3 + frame->data_len);
    } else if (frame->start_delim == PROFIBUS_SD3) {
        frame->fcs_computed = fbg_profibus_fcs(data + 1, 11);
    } else {
        frame->fcs_computed = 0;
    }

    frame->fcs_valid = (frame->fcs_received == frame->fcs_computed);
    return frame->fcs_valid ? FBG_OK : FBG_ERR_CRC_MISMATCH;
}

/*===========================================================================
 * L2/L5: Auto-Detection of Bus Type (Heuristic Classification)
 *
 * Uses discriminative features to identify protocol from raw bytes:
 *   - Leading bytes (start delimiters, protocol signatures)
 *   - Length constraints
 *   - Structural patterns (CRC positions, address ranges)
 *
 * This is a critical gateway function: the gateway must identify
 * the source protocol without explicit configuration to enable
 * plug-and-play multi-protocol bridging.
 *===========================================================================*/

fbg_bus_type_t fbg_detect_bus_type(const uint8_t *data, uint16_t len)
{
    if (!data || len < 2) return FBG_BUS_COUNT;

    /* PROFIBUS: Check start delimiter (SD1=0x10, SD2=0x68, SD3=0xA2, SD4=0xDC) */
    if (data[0] == 0x10 || data[0] == 0x68 || data[0] == 0xA2 || data[0] == 0xDC) {
        if (len >= 6 && data[len - 1] == PROFIBUS_ED) {
            return FBG_BUS_PROFIBUS_DP;
        }
    }

    /* Modbus RTU: 8-bit address (0-247), valid function code, CRC at end */
    if (len >= 4 && data[0] <= 247) {
        uint8_t fc = data[1];
        /* Valid Modbus function codes (excluding error mask) */
        if ((fc >= 0x01 && fc <= 0x06) || (fc >= 0x0F && fc <= 0x11) ||
            fc == 0x17 || (fc & MB_FC_ERROR_MASK)) {
            /* Quick CRC check */
            uint16_t crc = fbg_modbus_rtu_crc16(data, len - 2);
            uint16_t crc_field = (uint16_t)data[len - 2] | ((uint16_t)data[len - 1] << 8);
            if (crc == crc_field) {
                return FBG_BUS_MODBUS_RTU;
            }
        }
    }

    /* Modbus TCP: MBAP header, ProtocolID = 0x0000, Length matches */
    if (len >= MODBUS_TCP_MBAP_LEN) {
        uint16_t proto_id = ((uint16_t)data[2] << 8) | data[3];
        uint16_t mbap_len = ((uint16_t)data[4] << 8) | data[5];
        if (proto_id == 0x0000 && mbap_len == len - 6) {
            return FBG_BUS_MODBUS_TCP;
        }
    }

    /* CAN 2.0A: Check for 11-bit ID (upper 3 bits reflect SOF+ID start) */
    /* CAN frames after destuffing: the IDE bit in control field determines 11/29 bit */
    if (len >= 5 && len <= 13) {
        /* Heuristic: if length is 5-13 bytes, likely CAN */
        /* Check if DLC field is in valid range (0-8) */
        uint8_t ctrl_byte = data[len - 3];  /* Approximate: control field before CRC */
        uint8_t dlc = ctrl_byte & 0x0F;
        if (dlc <= 8 && (uint8_t)(len - 5) == dlc) {
            return FBG_BUS_CAN_20A;
        }
    }

    /* EtherCAT: EtherType 0x88A4 in Ethernet frame */
    if (len >= 14) {
        uint16_t ethertype = ((uint16_t)data[12] << 8) | data[13];
        if (ethertype == 0x88A4) {
            return FBG_BUS_ETHERCAT;
        }
    }

    /* PROFINET: EtherType 0x8892 */
    if (len >= 14) {
        uint16_t ethertype = ((uint16_t)data[12] << 8) | data[13];
        if (ethertype == 0x8892) {
            return FBG_BUS_PROFINET;
        }
    }

    return FBG_BUS_COUNT;  /* Unknown */
}

/*===========================================================================
 * L2: Universal Frame Serialization
 *===========================================================================*/

fbg_error_t fbg_parse_universal(const uint8_t *data, uint16_t len,
                                 fbg_universal_frame_t *uframe)
{
    if (!data || !uframe) return FBG_ERR_PARAM_INVALID;
    if (len == 0 || len > FBG_MAX_FRAME_SIZE) return FBG_ERR_FRAME_TOO_LONG;

    memset(uframe, 0, sizeof(*uframe));

    fbg_bus_type_t detected = fbg_detect_bus_type(data, len);
    if (detected == FBG_BUS_COUNT) {
        return FBG_ERR_UNKNOWN_PROTOCOL;
    }

    uframe->src_bus = detected;
    memcpy(uframe->raw_data, data, len);
    uframe->raw_len = len;

    /* Parse based on detected bus type */
    switch (detected) {
    case FBG_BUS_MODBUS_RTU: {
        modbus_rtu_frame_t mb;
        fbg_error_t err = fbg_parse_modbus_rtu(data, len, &mb);
        if (err == FBG_OK || err == FBG_ERR_CRC_MISMATCH) {
            uframe->src_addr      = mb.address;
            uframe->function_code = mb.function_code;
            uframe->is_broadcast  = (mb.address == 0);
            uframe->is_request    = !(mb.function_code & MB_FC_ERROR_MASK);
            uframe->payload_len   = mb.data_len;
            if (mb.data_len > 0) {
                memcpy(uframe->payload, mb.data, mb.data_len);
            }
            uframe->validation_err = err;
        }
        break;
    }
    case FBG_BUS_MODBUS_TCP: {
        if (len >= MODBUS_TCP_MBAP_LEN) {
            uframe->src_addr      = data[6]; /* Unit ID */
            uframe->function_code = data[7];
            uframe->payload_len   = (len > 8) ? (len - 8) : 0;
            if (uframe->payload_len > 0) {
                memcpy(uframe->payload, data + 8, uframe->payload_len);
            }
        }
        break;
    }
    case FBG_BUS_CAN_20A:
    case FBG_BUS_CAN_20B: {
        can_frame_t cf;
        fbg_error_t err = fbg_parse_can(data, len, &cf);
        if (err == FBG_OK) {
            uframe->src_addr      = (uint8_t)(cf.identifier & 0xFF);
            uframe->function_code = (uint8_t)((cf.identifier >> 8) & 0x07);
            uframe->is_request    = (cf.type == CAN_FRAME_REMOTE);
            uframe->payload_len   = cf.data_len;
            if (cf.data_len > 0) {
                memcpy(uframe->payload, cf.data, cf.data_len);
            }
        }
        break;
    }
    case FBG_BUS_PROFIBUS_DP: {
        profibus_frame_t pf;
        fbg_error_t err = fbg_parse_profibus(data, len, &pf);
        if (err == FBG_OK) {
            uframe->src_addr      = pf.src_addr;
            uframe->dst_addr      = pf.dest_addr;
            uframe->function_code = pf.function_code;
            uframe->payload_len   = pf.data_len;
            if (pf.data_len > 0) {
                memcpy(uframe->payload, pf.data, pf.data_len);
            }
        }
        break;
    }
    default:
        uframe->validation_err = FBG_ERR_UNKNOWN_PROTOCOL;
        break;
    }

    return uframe->validation_err;
}

/*===========================================================================
 * L2: Frame Validation
 *===========================================================================*/

fbg_error_t fbg_validate_frame(const uint8_t *data, uint16_t len,
                                fbg_bus_type_t bus)
{
    if (!data) return FBG_ERR_PARAM_INVALID;

    uint16_t min_sz = fbg_min_frame_size(bus);
    uint16_t max_sz = fbg_max_frame_size(bus);

    if (len < min_sz) return FBG_ERR_FRAME_TOO_SHORT;
    if (len > max_sz && max_sz > 0) return FBG_ERR_FRAME_TOO_LONG;

    /* Protocol-specific validation dispatched to parsers */
    switch (bus) {
    case FBG_BUS_MODBUS_RTU:
    case FBG_BUS_MODBUS_ASCII: {
        modbus_rtu_frame_t dummy;
        return fbg_parse_modbus_rtu(data, len, &dummy);
    }
    case FBG_BUS_CAN_20A:
    case FBG_BUS_CAN_20B: {
        can_frame_t dummy;
        return fbg_parse_can(data, len, &dummy);
    }
    case FBG_BUS_PROFIBUS_DP: {
        profibus_frame_t dummy;
        return fbg_parse_profibus(data, len, &dummy);
    }
    default:
        /* For unsupported protocols, accept if length is in range */
        return FBG_OK;
    }
}

/*===========================================================================
 * L2: Universal Frame Serialization
 *===========================================================================*/

uint16_t fbg_serialize_frame(const fbg_universal_frame_t *uframe,
                              uint8_t *output, uint16_t max_len)
{
    if (!uframe || !output || max_len == 0) return 0;

    /* Simplest case: raw data already present */
    if (uframe->raw_len > 0 && uframe->raw_len <= max_len) {
        memcpy(output, uframe->raw_data, uframe->raw_len);
        return uframe->raw_len;
    }

    /* Build frame from components based on destination bus */
    switch (uframe->dst_bus) {
    case FBG_BUS_MODBUS_RTU: {
        if (max_len < 4) return 0;
        output[0] = uframe->dst_addr;
        output[1] = uframe->function_code;
        uint16_t offset = 2;
        if (uframe->payload_len > 0 && offset + uframe->payload_len <= max_len - 2) {
            memcpy(output + offset, uframe->payload, uframe->payload_len);
            offset += uframe->payload_len;
        }
        /* Append CRC */
        uint16_t crc = fbg_modbus_rtu_crc16(output, offset);
        output[offset]     = (uint8_t)(crc & 0xFF);
        output[offset + 1] = (uint8_t)(crc >> 8);
        return offset + 2;
    }
    case FBG_BUS_MODBUS_TCP: {
        if (max_len < MODBUS_TCP_MBAP_LEN + 1) return 0;
        /* MBAP header */
        output[0] = 0; output[1] = 1;  /* Transaction ID = 1 */
        output[2] = 0; output[3] = 0;  /* Protocol ID */
        uint16_t mb_len = 1 + uframe->payload_len;  /* UnitID(1) + FC(1) + data */
        output[4] = (uint8_t)(mb_len >> 8);
        output[5] = (uint8_t)(mb_len & 0xFF);
        output[6] = uframe->dst_addr;   /* Unit ID */
        output[7] = uframe->function_code;
        if (uframe->payload_len > 0) {
            memcpy(output + 8, uframe->payload, uframe->payload_len);
        }
        return MODBUS_TCP_MBAP_LEN + 1 + uframe->payload_len;
    }
    default:
        /* For unsupported target, copy raw data */
        if (uframe->raw_len > 0 && uframe->raw_len <= max_len) {
            memcpy(output, uframe->raw_data, uframe->raw_len);
            return uframe->raw_len;
        }
        return 0;
    }
}

/*===========================================================================
 * Modbus Exception Conversion
 *===========================================================================*/

fbg_error_t fbg_modbus_exception_to_error(modbus_exception_t ex)
{
    switch (ex) {
    case MB_EX_NONE:              return FBG_OK;
    case MB_EX_ILLEGAL_FUNCTION:  return FBG_ERR_UNSUPPORTED_FC;
    case MB_EX_ILLEGAL_DATA_ADDR: return FBG_ERR_ADDR_OUT_OF_RANGE;
    case MB_EX_ILLEGAL_DATA_VAL:  return FBG_ERR_CHECK_FAILED;
    case MB_EX_SLAVE_DEVICE_FAIL: return FBG_ERR_BUS_OFF;
    case MB_EX_SLAVE_BUSY:        return FBG_ERR_GATEWAY_OVERLOAD;
    case MB_EX_GATEWAY_PATH_UNAVAIL: return FBG_ERR_ROUTE_NOT_FOUND;
    default: return FBG_ERR_CONVERSION_FAILED;
    }
}

bool fbg_modbus_fc_valid(uint8_t fc)
{
    /* Standard Modbus function codes */
    switch (fc) {
    case MB_FC_READ_COILS:
    case MB_FC_READ_DISCRETE_INPUTS:
    case MB_FC_READ_HOLDING_REGISTERS:
    case MB_FC_READ_INPUT_REGISTERS:
    case MB_FC_WRITE_SINGLE_COIL:
    case MB_FC_WRITE_SINGLE_REGISTER:
    case MB_FC_READ_EXCEPTION_STATUS:
    case MB_FC_WRITE_MULTIPLE_COILS:
    case MB_FC_WRITE_MULTIPLE_REGISTERS:
    case MB_FC_REPORT_SLAVE_ID:
    case MB_FC_READ_WRITE_MULTI_REGS:
        return true;
    default:
        /* Error responses: FC | 0x80 */
        if (fc & MB_FC_ERROR_MASK) {
            uint8_t base_fc = fc & ~MB_FC_ERROR_MASK;
            return fbg_modbus_fc_valid(base_fc);
        }
        return false;
    }
}
