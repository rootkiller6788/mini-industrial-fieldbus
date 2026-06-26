#include "ethercat_profinet.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    printf("=== EtherCAT Slave Bus Scan Example ===\n\n");
    size_t num_slaves = 5;
    ec_scan_results_t results;
    results.max_entries = num_slaves;
    results.entries = (ec_scan_entry_t*)calloc(num_slaves, sizeof(ec_scan_entry_t));
    if (!results.entries) return 1;
    uint32_t vids[5] = {0xBEC00001, 0xBEC00002, 0xBEC00003, 0xBEC00004, 0xBEC00005};
    uint32_t pcs[5] = {0x0001, 0x0002, 0x0003, 0x0004, 0x0005};
    uint32_t revs[5] = {0x10000, 0x20000, 0x30000, 0x40000, 0x50000};
    uint32_t sns[5] = {1001, 1002, 1003, 1004, 1005};
    ec_bus_scan_simulate(&results, num_slaves, vids, pcs, revs, sns);
    printf("Scan found %zu slaves in %u ns\n\n", results.num_found, results.scan_duration_ns);
    for (size_t i = 0; i < results.num_found; i++) {
        printf("Slave %zu: Position=%u, Vendor=0x%08X, Product=0x%08X, State=%s\n",
               i, results.entries[i].ring_position, results.entries[i].vendor_id,
               results.entries[i].product_code, ec_al_state_name(results.entries[i].al_state));
    }
    free(results.entries);
    return 0;
}
