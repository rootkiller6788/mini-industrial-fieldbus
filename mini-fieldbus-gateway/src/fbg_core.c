/**
 * @file fbg_core.c
 * @brief Core implementations: configuration, timing, QoS metrics
 *
 * L1: Bus type names, error names, state names — the definition catalog
 * L2: Configuration initialization with sensible defaults per protocol
 * L4: Transmission delay, propagation delay (Kurose & Ross, Paul EMC)
 */

#include "fbg_core.h"
#include <string.h>
#include <math.h>

/*===========================================================================
 * L1: String Tables — Definition Catalog
 *===========================================================================*/

const char *fbg_bus_type_names[FBG_BUS_COUNT] = {
    [FBG_BUS_MODBUS_RTU]       = "Modbus RTU",
    [FBG_BUS_MODBUS_TCP]       = "Modbus TCP",
    [FBG_BUS_MODBUS_ASCII]     = "Modbus ASCII",
    [FBG_BUS_CAN_20A]          = "CAN 2.0A",
    [FBG_BUS_CAN_20B]          = "CAN 2.0B Extended",
    [FBG_BUS_CANOPEN]          = "CANopen",
    [FBG_BUS_PROFIBUS_DP]      = "PROFIBUS DP",
    [FBG_BUS_PROFIBUS_PA]      = "PROFIBUS PA",
    [FBG_BUS_PROFINET]         = "PROFINET IO",
    [FBG_BUS_ETHERCAT]         = "EtherCAT",
    [FBG_BUS_ETHERNET_IP]      = "EtherNet/IP",
    [FBG_BUS_DEVICENET]        = "DeviceNet",
    [FBG_BUS_CC_LINK]          = "CC-Link",
    [FBG_BUS_CC_LINK_IE]       = "CC-Link IE Field",
    [FBG_BUS_POWERLINK]        = "Ethernet POWERLINK",
    [FBG_BUS_SERCOS_III]       = "SERCOS III",
    [FBG_BUS_HART]             = "HART",
    [FBG_BUS_FOUNDATION_FB]    = "Foundation Fieldbus",
    [FBG_BUS_AS_INTERFACE]     = "AS-Interface",
    [FBG_BUS_IO_LINK]          = "IO-Link",
    [FBG_BUS_MQTT_SPARKPLUG]   = "MQTT Sparkplug B",
    [FBG_BUS_OPC_UA]           = "OPC UA",
    [FBG_BUS_DDS]              = "DDS",
    [FBG_BUS_BACNET]           = "BACnet",
    [FBG_BUS_LONWORKS]         = "LonWorks"
};

const char *fbg_error_names[16] = {
    [0]  = "OK",
    [1]  = "Frame too short",
    [2]  = "Frame too long",
    [3]  = "CRC mismatch",
    [4]  = "Unknown protocol",
    [5]  = "Unsupported function code",
    [6]  = "Address out of range",
    [7]  = "Buffer overflow",
    [8]  = "Timeout",
    [9]  = "Invalid parameter",
    [10] = "Route not found",
    [11] = "Conversion failed",
    [12] = "Endianness mismatch",
    [13] = "Bus off",
    [14] = "Gateway overload",
    [15] = "Check failed"
};

/*===========================================================================
 * L1/L2: Configuration Initialization
 *===========================================================================*/

fbg_error_t fbg_config_init(fbg_config_t *config)
{
    if (!config) {
        return FBG_ERR_PARAM_INVALID;
    }

    memset(config, 0, sizeof(*config));
    strncpy(config->gateway_name, "FBG-Gateway", FBG_MAX_NAME_LEN - 1);
    config->gateway_name[FBG_MAX_NAME_LEN - 1] = '\0';
    config->mode          = FBG_MODE_STORE_FORWARD;
    config->rt_class      = FBG_RT_SOFT;
    config->topology      = FBG_TOPOLOGY_BUS;
    config->max_throughput = 1000;
    config->response_timeout_us = 1000000;  /* 1 second default */
    config->max_queue_depth    = 64;
    config->port_count         = 0;
    config->enable_diagnostics = true;
    config->enable_redundancy  = false;
    config->enable_time_sync   = false;

    return FBG_OK;
}

fbg_error_t fbg_port_init(fbg_port_desc_t *port, fbg_bus_type_t bus,
                           uint32_t baud, fbg_node_role_t role)
{
    if (!port) {
        return FBG_ERR_PARAM_INVALID;
    }
    if (bus >= FBG_BUS_COUNT) {
        return FBG_ERR_UNKNOWN_PROTOCOL;
    }

    memset(port, 0, sizeof(*port));
    port->bus_type   = bus;
    port->baud_rate  = baud;
    port->role       = role;
    port->enabled    = true;
    port->endianness = FBG_ENDIAN_BIG;  /* Default: safe for most fieldbuses */

    /* Set endianness based on bus type */
    switch (bus) {
    case FBG_BUS_MODBUS_RTU:
    case FBG_BUS_MODBUS_ASCII:
    case FBG_BUS_PROFIBUS_DP:
    case FBG_BUS_PROFIBUS_PA:
    case FBG_BUS_PROFINET:
        port->endianness = FBG_ENDIAN_BIG;
        break;
    case FBG_BUS_CAN_20A:
    case FBG_BUS_CAN_20B:
    case FBG_BUS_CANOPEN:
    case FBG_BUS_DEVICENET:
    case FBG_BUS_ETHERCAT:
        port->endianness = FBG_ENDIAN_LITTLE;
        break;
    case FBG_BUS_MODBUS_TCP:
        port->endianness = FBG_ENDIAN_BIG;
        break;
    default:
        port->endianness = FBG_ENDIAN_MIXED;
        break;
    }

    fbg_qos_reset(&port->stats);
    return FBG_OK;
}

/*===========================================================================
 * L1: Protocol Properties — PDU Sizes, CRC Widths
 *===========================================================================*/

uint16_t fbg_max_payload(fbg_bus_type_t bus)
{
    switch (bus) {
    case FBG_BUS_MODBUS_RTU:
    case FBG_BUS_MODBUS_ASCII:
        return 252;  /* 253 - 1 address byte */
    case FBG_BUS_MODBUS_TCP:
        return 252;  /* PDU max = 253 - 1 unit ID */
    case FBG_BUS_CAN_20A:
    case FBG_BUS_CAN_20B:
        return 8;    /* Per CAN frame; CANopen SDO allows segmentation */
    case FBG_BUS_CANOPEN:
        return 8;    /* Per PDO frame; SDO block transfer for larger */
    case FBG_BUS_PROFIBUS_DP:
        return 244;  /* DU field: 0-244 bytes (SD2 format) */
    case FBG_BUS_PROFIBUS_PA:
        return 244;
    case FBG_BUS_PROFINET:
        return 1440; /* Standard Ethernet payload */
    case FBG_BUS_ETHERCAT:
        return 1486; /* Max EtherCAT datagram data */
    case FBG_BUS_ETHERNET_IP:
        return 1500 - 54;  /* ≈1446 after TCP/IP/CIP headers */
    case FBG_BUS_DEVICENET:
        return 8;    /* CAN-based */
    case FBG_BUS_CC_LINK:
        return 918;  /* Max cyclic transmission data */
    case FBG_BUS_CC_LINK_IE:
        return 1500 - 46; /* ≈1454 after headers */
    case FBG_BUS_POWERLINK:
        return 1490; /* PollResponseChaining frame */
    case FBG_BUS_SERCOS_III:
        return 1494; /* MDT/AT data area */
    case FBG_BUS_HART:
        return 25;   /* Typical, can be up to 255 in burst mode */
    case FBG_BUS_FOUNDATION_FB:
        return 232;  /* H1: 256 - 16 overhead - 8 FCS */
    case FBG_BUS_AS_INTERFACE:
        return 4;    /* 4 bits of user data per slave */
    case FBG_BUS_IO_LINK:
        return 32;   /* Process data up to 32 bytes */
    case FBG_BUS_MQTT_SPARKPLUG:
    case FBG_BUS_OPC_UA:
    case FBG_BUS_DDS:
        return 65535; /* Virtually unlimited (TCP/IP based) */
    case FBG_BUS_BACNET:
        return 1476; /* BACnet/IP max NPDU */
    case FBG_BUS_LONWORKS:
        return 228;  /* Standard network variable message */
    default:
        return 0;
    }
}

uint8_t fbg_default_crc_bits(fbg_bus_type_t bus)
{
    switch (bus) {
    case FBG_BUS_MODBUS_RTU:
    case FBG_BUS_MODBUS_ASCII:
        return 16;  /* CRC-16-IBM */
    case FBG_BUS_MODBUS_TCP:
        return 32;  /* Ethernet CRC-32 (TCP checksum at transport layer) */
    case FBG_BUS_CAN_20A:
    case FBG_BUS_CAN_20B:
        return 15;  /* CRC-15 (ISO 11898-1) */
    case FBG_BUS_PROFIBUS_DP:
    case FBG_BUS_PROFIBUS_PA:
        return 8;   /* FCS (simple checksum, not true CRC) */
    case FBG_BUS_PROFINET:
    case FBG_BUS_ETHERCAT:
    case FBG_BUS_ETHERNET_IP:
    case FBG_BUS_POWERLINK:
    case FBG_BUS_SERCOS_III:
        return 32;  /* Ethernet CRC-32 */
    case FBG_BUS_DEVICENET:
        return 15;  /* CAN CRC-15 */
    case FBG_BUS_CC_LINK:
        return 16;  /* CRC-16 */
    case FBG_BUS_CC_LINK_IE:
        return 32;  /* CRC-32 */
    case FBG_BUS_HART:
        return 8;   /* CRC-8 (checksum byte) */
    case FBG_BUS_FOUNDATION_FB:
        return 16;  /* CRC-16 for H1 */
    case FBG_BUS_AS_INTERFACE:
        return 0;   /* No CRC (parity bit only, Manchester encoding) */
    case FBG_BUS_IO_LINK:
        return 8;   /* Checksum (UART parity + checksum byte) */
    case FBG_BUS_MQTT_SPARKPLUG:
    case FBG_BUS_OPC_UA:
    case FBG_BUS_DDS:
        return 32;  /* TCP/IP stack handles integrity */
    case FBG_BUS_BACNET:
    case FBG_BUS_LONWORKS:
        return 16;
    default:
        return 0;
    }
}

/*===========================================================================
 * L1: String Lookup Functions
 *===========================================================================*/

const char *fbg_bus_type_str(fbg_bus_type_t bus)
{
    if (bus >= FBG_BUS_COUNT) {
        return "Unknown";
    }
    return fbg_bus_type_names[bus];
}

const char *fbg_error_str(fbg_error_t err)
{
    /* Map negative error codes to positive index */
    int idx = -((int)err);
    if (idx < 0 || idx > 15) {
        return "Unknown error";
    }
    return fbg_error_names[idx];
}

const char *fbg_state_str(fbg_state_t state)
{
    static const char *state_names[] = {
        "IDLE", "RECEIVING", "VALIDATING", "ROUTING", "CONVERTING",
        "QUEUED", "TRANSMITTING", "WAITING_ACK", "DONE", "ERROR"
    };
    if (state > FBG_STATE_ERROR) {
        return "UNKNOWN";
    }
    return state_names[state];
}

uint32_t fbg_default_baud(fbg_bus_type_t bus)
{
    switch (bus) {
    case FBG_BUS_MODBUS_RTU:
    case FBG_BUS_MODBUS_ASCII:
        return 9600;
    case FBG_BUS_MODBUS_TCP:
        return 100000000;  /* 100 Mbps Ethernet */
    case FBG_BUS_CAN_20A:
    case FBG_BUS_CAN_20B:
        return 500000;     /* 500 kbps typical */
    case FBG_BUS_CANOPEN:
        return 500000;
    case FBG_BUS_DEVICENET:
        return 500000;
    case FBG_BUS_PROFIBUS_DP:
        return 1500000;    /* 1.5 Mbps typical */
    case FBG_BUS_PROFIBUS_PA:
        return 31250;      /* 31.25 kbps (MBP) */
    case FBG_BUS_PROFINET:
    case FBG_BUS_ETHERCAT:
    case FBG_BUS_ETHERNET_IP:
    case FBG_BUS_POWERLINK:
    case FBG_BUS_SERCOS_III:
        return 100000000;  /* 100 Mbps */
    case FBG_BUS_CC_LINK:
        return 10000000;   /* 10 Mbps */
    case FBG_BUS_CC_LINK_IE:
        return 1000000000; /* 1 Gbps */
    case FBG_BUS_HART:
        return 1200;       /* FSK on 4-20 mA */
    case FBG_BUS_FOUNDATION_FB:
        return 31250;      /* H1: 31.25 kbps */
    case FBG_BUS_AS_INTERFACE:
        return 167000;     /* 167 kbps (APM) */
    case FBG_BUS_IO_LINK:
        return 230400;     /* COM3: 230.4 kbps */
    case FBG_BUS_MQTT_SPARKPLUG:
    case FBG_BUS_OPC_UA:
    case FBG_BUS_DDS:
        return 100000000;  /* 100 Mbps */
    case FBG_BUS_BACNET:
        return 100000000;
    case FBG_BUS_LONWORKS:
        return 78000;      /* 78 kbps (TP/FT-10) */
    default:
        return 0;
    }
}

/*===========================================================================
 * L4: Timing Computations (Fundamental Laws)
 *===========================================================================*/

double fbg_transmission_delay_us(uint32_t frame_bits, uint32_t baud_rate)
{
    if (baud_rate == 0) {
        return 0.0;
    }
    /* T_tx = frame_size_bits / baud_rate  (seconds → microseconds) */
    return (double)frame_bits / (double)baud_rate * 1e6;
}

double fbg_propagation_delay_us(double distance_m, double velocity_factor)
{
    /* Speed of light: c = 299792458 m/s ≈ 3e8 m/s */
    const double SPEED_OF_LIGHT = 299792458.0;

    if (velocity_factor <= 0.0 || velocity_factor > 1.0) {
        return 0.0;
    }

    /* Propagation speed in medium: v = vf * c */
    /* Propagation time: T_prop = distance / v */
    double propagation_speed = velocity_factor * SPEED_OF_LIGHT;
    if (propagation_speed <= 0.0) {
        return 0.0;
    }

    return (distance_m / propagation_speed) * 1e6;  /* seconds → microseconds */
}

/*===========================================================================
 * L1: QoS Metrics Management
 *===========================================================================*/

void fbg_qos_reset(fbg_qos_metrics_t *metrics)
{
    if (!metrics) return;
    memset(metrics, 0, sizeof(*metrics));
}

void fbg_qos_update_forward(fbg_qos_metrics_t *metrics, double latency_us,
                            uint32_t frame_bytes)
{
    if (!metrics) return;

    metrics->frames_forwarded++;
    metrics->bytes_forwarded += frame_bytes;

    /* EWMA (Exponential Weighted Moving Average) for latency:
     *   avg_new = α * sample + (1-α) * avg_old
     *   α = 0.125 (gives ~8-sample effective window)
     */
    const double alpha = 0.125;

    if (metrics->frames_forwarded == 1) {
        /* First sample — initialize directly */
        metrics->avg_latency_us = latency_us;
        metrics->min_latency_us = latency_us;
        metrics->max_latency_us = latency_us;
        metrics->jitter_us = 0.0;
    } else {
        metrics->avg_latency_us = alpha * latency_us +
                                   (1.0 - alpha) * metrics->avg_latency_us;

        if (latency_us < metrics->min_latency_us) {
            metrics->min_latency_us = latency_us;
        }
        if (latency_us > metrics->max_latency_us) {
            metrics->max_latency_us = latency_us;
        }

        /* Jitter: EWMA of absolute deviation from average */
        double deviation = latency_us - metrics->avg_latency_us;
        if (deviation < 0) deviation = -deviation;
        metrics->jitter_us = alpha * deviation +
                              (1.0 - alpha) * metrics->jitter_us;
    }
}

void fbg_qos_update_drop(fbg_qos_metrics_t *metrics)
{
    if (!metrics) return;
    metrics->frames_dropped++;
    metrics->packet_loss_rate = (double)metrics->frames_dropped /
        (double)(metrics->frames_forwarded + metrics->frames_dropped + 1);
}
