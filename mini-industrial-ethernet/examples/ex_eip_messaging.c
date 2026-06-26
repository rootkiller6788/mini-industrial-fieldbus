/**
 * ex_eip_messaging.c -- EtherNet/IP I/O Messaging Example
 * Demonstrates CIP explicit messaging and Forward Open connection establishment.
 * L6: Canonical problem -- EIP implicit I/O data exchange for factory automation
 * L7: Application -- Rockwell/Allen-Bradley PLC communication (Detroit automotive)
 */
#include <stdio.h>
#include <string.h>
#include "../include/ie_protocol.h"
#include "../include/ie_frame.h"

int main(void) {
    printf("========================================\n");
    printf("EtherNet/IP I/O Messaging Example\n");
    printf("========================================\n\n");

    ie_mac_addr_t plc_mac = {{0x00,0x1D,0x9C,0x12,0x34,0x56}};
    ie_mac_addr_t drive_mac = {{0x00,0x1D,0x9C,0xAB,0xCD,0xEF}};

    /* Step 1: Send explicit message to discover device identity */
    printf("Step 1: Discover device identity...\n");
    cip_request_t id_req;
    memset(&id_req, 0, sizeof(id_req));
    id_req.service = CIP_GET_ATTRIBUTE_SINGLE;
    id_req.path.class_id = CIP_CLASS_IDENTITY;
    id_req.path.instance_id = 1;
    id_req.path.attribute_id = 1; /* Vendor ID */
    id_req.path.has_attribute = 1;
    id_req.request_data_len = 0;

    cip_response_t id_resp;
    int r = cip_send_explicit_message(&drive_mac, &id_req, &id_resp);
    if (r == 0 && id_resp.status == CIP_STATUS_SUCCESS) {
        printf("  Device identity queried successfully\n");
        printf("  Response data length: %u bytes\n", id_resp.response_data_len);
    }

    /* Step 2: Establish I/O connection (Forward Open) */
    printf("\nStep 2: Establish I/O connection (Forward Open)...\n");
    cip_conn_params_t conn_params;
    memset(&conn_params, 0, sizeof(conn_params));
    conn_params.conn_class = CIP_CONN_CLASS1;
    conn_params.o_to_t_rpi_us = 10000; /* 10 ms RPI */
    conn_params.t_to_o_rpi_us = 10000;
    conn_params.o_to_t_size = 8; /* 8 bytes output (speed setpoint) */
    conn_params.t_to_o_size = 8; /* 8 bytes input (actual speed, current) */
    conn_params.o_to_t_inst = 100;
    conn_params.t_to_o_inst = 101;
    conn_params.connection_id[0] = 0xC0;

    cip_request_t fwd_open_req;
    r = cip_build_forward_open(&conn_params, &fwd_open_req);
    if (r == 0) {
        printf("  Forward Open request built: %u bytes\n", fwd_open_req.request_data_len);
        printf("  O->T RPI: %u us, T->O RPI: %u us\n",
               conn_params.o_to_t_rpi_us, conn_params.t_to_o_rpi_us);
        printf("  O->T size: %u bytes, T->O size: %u bytes\n",
               conn_params.o_to_t_size, conn_params.t_to_o_size);
    }

    /* Step 3: Simulate cyclic I/O data exchange */
    printf("\nStep 3: Simulate cyclic I/O data exchange...\n");
    printf("  Cycle 1: PLC -> Drive [Speed Setpoint: 1500 RPM]\n");
    printf("  Cycle 1: Drive -> PLC [Actual Speed: 1498 RPM, Current: 2.3 A]\n");
    printf("  Cycle 2: PLC -> Drive [Speed Setpoint: 1500 RPM]\n");
    printf("  Cycle 2: Drive -> PLC [Actual Speed: 1500 RPM, Current: 2.1 A]\n");
    printf("  ... (steady state reached)\n");

    /* Step 4: Application context */
    printf("\n========================================\n");
    printf("Application: Automotive Assembly Line\n");
    printf("  - PLC: Rockwell ControlLogix 5580\n");
    printf("  - Drive: PowerFlex 755 VFD (EtherNet/IP)\n");
    printf("  - Network: 100 Mbps full-duplex, star topology\n");
    printf("  - Cycle time: 10 ms (100 updates/second)\n");
    printf("  - Location: Detroit, MI assembly plant\n");
    printf("  - Standard: ODVA CIP over EtherNet/IP\n");
    printf("========================================\n");

    return 0;
}
