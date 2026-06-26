#include "ethercat_profinet.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int main(void) {
    printf("=== PROFINET Cyclic IO Exchange ===\n\n");
    pn_device_t controller, device;
    uint8_t ctrl_mac[6] = {0x00,0x0E,0xCF,0x00,0x00,0x01};
    uint8_t dev_mac[6]  = {0x00,0x0E,0xCF,0x00,0x01,0x01};
    pn_device_init(&controller, "plc-1", ctrl_mac, PN_ROLE_IO_CONTROLLER, PN_CC_C);
    pn_device_init(&device, "io-device-1", dev_mac, PN_ROLE_IO_DEVICE, PN_CC_C);
    uint8_t ip[4] = {192,168,0,10}, mask[4] = {255,255,255,0}, gw[4] = {192,168,0,1};
    pn_device_set_ip(&device, ip, mask, gw);
    pn_state_transition(&device, PN_STATE_WAIT_FOR_CONNECT);
    pn_connection_t conn;
    if (pn_connection_establish(&conn, &controller, &device, 0x8000, 0x8001, 32, 32) == 0) {
        printf("Connection established! Cycle counter: %u\n", conn.data_status.cycle_counter);
        for (int c = 1; c <= 3; c++) {
            uint8_t out[32]; memset(out, (uint8_t)c, 32);
            uint8_t in[32]; size_t ilen;
            pn_io_exchange_cycle(&conn, out, 32, in, &ilen, 32);
            printf("  Cycle %d: %d bytes exchanged, status=0x%02X\n",
                   c, (int)ilen, conn.data_status.data_status);
        }
        pn_connection_free(&conn);
    }
    pn_device_free(&controller); pn_device_free(&device);
    return 0;
}
