/**
 * @file example_protocol_analyzer.c
 * @brief L6 Example: Multi-Protocol Frame Analyzer and Validator
 *
 * Demonstrates auto-detection and validation of multiple industrial protocols.
 * This is a diagnostic tool that identifies unknown frames on a mixed-protocol
 * network segment — a canonical fieldbus engineering problem (L6).
 *
 * Supported detection: Modbus RTU, Modbus TCP, CAN 2.0A, PROFIBUS DP, EtherCAT, PROFINET
 */

#include "fbg_core.h"
#include "fbg_frame.h"
#include "fbg_crc.h"
#include "fbg_gateway.h"
#include "fbg_queue.h"
#include <stdio.h>
#include <string.h>

static void analyze_frame(const char *label, const uint8_t *data, uint16_t len) {
    printf("--- %s (%u bytes) ---\n", label, len);

    /* Print hex dump */
    printf("  Hex: ");
    for (uint16_t i = 0; i < len && i < 32; i++) {
        printf("%02X ", data[i]);
    }
    if (len > 32) printf("...");
    printf("\n");

    /* Auto-detect protocol */
    fbg_bus_type_t detected = fbg_detect_bus_type(data, len);
    if (detected == FBG_BUS_COUNT) {
        printf("  Protocol: UNKNOWN\n");
        return;
    }
    printf("  Protocol: %s\n", fbg_bus_type_str(detected));

    /* Validate frame */
    fbg_error_t err = fbg_validate_frame(data, len, detected);
    printf("  Validation: %s\n", err == FBG_OK ? "VALID" : fbg_error_str(err));

    /* Show protocol details */
    switch (detected) {
    case FBG_BUS_MODBUS_RTU: {
        modbus_rtu_frame_t frame;
        err = fbg_parse_modbus_rtu(data, len, &frame);
        if (err == FBG_OK || err == FBG_ERR_CRC_MISMATCH) {
            printf("  Slave Addr: %u\n", frame.address);
            printf("  Function:   0x%02X (%s)\n", frame.function_code,
                   (frame.function_code & 0x80) ? "ERROR RESPONSE" : "Request");
            printf("  Data len:   %u bytes\n", frame.data_len);
            printf("  CRC:        0x%04X (computed: 0x%04X, %s)\n",
                   frame.crc_received, frame.crc_computed,
                   frame.crc_valid ? "OK" : "MISMATCH");
        }
        break;
    }
    case FBG_BUS_MODBUS_TCP: {
        uint16_t trans_id = ((uint16_t)data[0] << 8) | data[1];
        uint16_t proto_id = ((uint16_t)data[2] << 8) | data[3];
        uint16_t mbap_len = ((uint16_t)data[4] << 8) | data[5];
        uint8_t unit_id = data[6];
        uint8_t fc = data[7];
        printf("  Trans ID:    %u\n", trans_id);
        printf("  Proto ID:    %u (%s)\n", proto_id,
               proto_id == 0 ? "Modbus" : "Unknown");
        printf("  Length:      %u\n", mbap_len);
        printf("  Unit ID:     %u\n", unit_id);
        printf("  Function:    0x%02X\n", fc);
        break;
    }
    case FBG_BUS_PROFIBUS_DP: {
        profibus_frame_t frame;
        err = fbg_parse_profibus(data, len, &frame);
        if (err == FBG_OK) {
            printf("  SD:          0x%02X\n", frame.start_delim);
            printf("  DA (dest):   %u\n", frame.dest_addr);
            printf("  SA (src):    %u\n", frame.src_addr);
            printf("  FC:          0x%02X\n", frame.function_code);
            printf("  Data len:    %u bytes\n", frame.data_len);
            printf("  FCS:         0x%02X (computed: 0x%02X, %s)\n",
                   frame.fcs_received, frame.fcs_computed,
                   frame.fcs_valid ? "OK" : "MISMATCH");
        }
        break;
    }
    case FBG_BUS_CAN_20A: {
        can_frame_t frame;
        err = fbg_parse_can(data, len, &frame);
        if (err == FBG_OK) {
            printf("  Identifier:  0x%03X\n", frame.identifier);
            printf("  Extended:    %s\n", frame.is_extended ? "yes" : "no");
            printf("  DLC:         %u\n", frame.data_len);
            printf("  CRC:         %s\n", frame.crc_valid ? "OK" : "MISMATCH");
        }
        break;
    }
    default:
        break;
    }
    printf("\n");
}

int main(void) {
    printf("=== Multi-Protocol Frame Analyzer (L6: Canonical Problem) ===\n\n");

    /* Test 1: Modbus RTU — Read Holding Registers */
    uint8_t modbus_rtu[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x02};
    uint16_t crc = fbg_crc16_modbus(modbus_rtu, sizeof(modbus_rtu));
    uint8_t modbus_frame[8];
    memcpy(modbus_frame, modbus_rtu, 6);
    modbus_frame[6] = (uint8_t)(crc & 0xFF);
    modbus_frame[7] = (uint8_t)(crc >> 8);
    analyze_frame("Modbus RTU: Read Registers", modbus_frame, 8);

    /* Test 2: Modbus TCP */
    uint8_t modbus_tcp[] = {
        0x00, 0x01,           /* Transaction ID = 1 */
        0x00, 0x00,           /* Protocol ID = 0 */
        0x00, 0x06,           /* Length = 6 */
        0x01,                 /* Unit ID = 1 */
        0x03,                 /* FC = Read Holding Registers */
        0x00, 0x00,           /* Start addr */
        0x00, 0x02            /* Quantity = 2 */
    };
    analyze_frame("Modbus TCP: Read Registers", modbus_tcp, 12);

    /* Test 3: PROFIBUS DP — SD1 (fixed length, no data) */
    uint8_t profibus_sd1[] = {
        0x10,                 /* SD1: Fixed length, no data */
        0x05,                 /* DA = 5 */
        0x01,                 /* SA = 1 */
        0x00,                 /* FC */
        0x06,                 /* FCS = 1+5+0 = 6 */
        0x16                  /* ED */
    };
    analyze_frame("PROFIBUS DP: SD1 (Token/Short ACK)", profibus_sd1, 6);

    /* Test 4: CRC benchmark comparison */
    printf("=== CRC Performance Summary ===\n");
    const uint8_t test_data[] = "The quick brown fox jumps over the lazy dog";
    printf("  CRC-16 Modbus:       0x%04X\n",
           fbg_crc16_modbus(test_data, sizeof(test_data) - 1));
    printf("  CRC-32 Ethernet:     0x%08X\n",
           fbg_crc32_ethernet(test_data, sizeof(test_data) - 1));
    printf("  PROFIBUS FCS:        0x%02X\n",
           fbg_checksum_profibus(test_data, sizeof(test_data) - 1));

    /* Test 5: Protocol property summary */
    printf("\n=== Protocol Properties ===\n");
    fbg_bus_type_t buses[] = {
        FBG_BUS_MODBUS_RTU, FBG_BUS_MODBUS_TCP, FBG_BUS_CAN_20A,
        FBG_BUS_PROFIBUS_DP, FBG_BUS_ETHERCAT, FBG_BUS_PROFINET
    };
    const char *header = "%-20s %8s %8s %5s %12s\n";
    printf(header, "Protocol", "Min(B)", "Max(B)", "CRC", "Baud(def)");
    printf("--------------------------------------------------------------\n");
    for (int i = 0; i < 6; i++) {
        fbg_bus_type_t bus = buses[i];
        printf("%-20s %8u %8u %5u %12u\n",
               fbg_bus_type_str(bus),
               fbg_min_frame_size(bus),
               fbg_max_frame_size(bus),
               fbg_default_crc_bits(bus),
               fbg_default_baud(bus));
    }

    printf("\n=== Protocol analyzer complete ===\n");
    return 0;
}
