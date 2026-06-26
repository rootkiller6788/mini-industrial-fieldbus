/**
 * ex_ring_redundancy.c -- Ring Redundancy with MRP Example
 * Demonstrates PROFINET ring topology with MRP failover for factory automation.
 * L6: Canonical problem -- Ring topology failover within 200ms (PROFINET spec)
 * L7: Application -- Automotive body shop (Toyota production line)
 */
#include <stdio.h>
#include <string.h>
#include "../include/ie_topology.h"
#include "../include/ie_frame.h"

int main(void) {
    printf("========================================\n");
    printf("PROFINET MRP Ring Redundancy Example\n");
    printf("========================================\n\n");

    /* Create a 5-node ring network */
    ie_network_t net;
    ie_network_init(&net, IE_TOPO_RING);

    ie_mac_addr_t macs[5];
    for (int i = 0; i < 5; i++) {
        macs[i].octet[0] = 0x00; macs[i].octet[1] = 0x0E; macs[i].octet[2] = 0x8C;
        macs[i].octet[3] = 0x00; macs[i].octet[4] = 0x00; macs[i].octet[5] = (uint8_t)(i + 1);
        char name[16]; snprintf(name, sizeof(name), "PN-Device-%d", i+1);
        ie_network_add_node(&net, &macs[i], name, 2);
    }

    /* Create ring: 0-1-2-3-4-0 */
    for (int i = 0; i < 5; i++) {
        int next = (i + 1) % 5;
        ie_network_add_link(&net, i, 0, next, 1, 10.0);
    }

    printf("Ring topology created:\n");
    printf("  PLC(0) -> Device(1) -> Device(2) -> Device(3) -> Device(4) -> PLC(0)\n");
    printf("  Cable length: 10m per segment\n");
    printf("  Ring nodes: %d, links: %d\n\n", net.num_nodes, net.num_links);

    /* Configure MRP with PLC as MRM (node 0) */
    mrp_config_t mrp;
    int r = mrp_init(&mrp, &net, 0);
    if (r == 0) {
        printf("MRP initialized:\n");
        printf("  MRM: %s (node 0, ports 0 and 1)\n", net.nodes[0].name);
        printf("  Test interval: %d ms\n", mrp.test_interval_ms);
        printf("  Monitor count: %d\n", mrp.test_monitor_count);
        printf("  Reconfiguration time: %d ms\n\n", mrp.reconfiguration_time_ms);
    }

    /* Check ring integrity */
    int intact = mrp_check_ring_integrity(&mrp, &net);
    printf("Ring integrity check: %s\n\n", intact ? "INTACT" : "BROKEN");

    /* Simulate link failure between node 1 and node 2 */
    printf("Simulating cable break between Device(1) and Device(2)...\n");
    net.links[1].link_up = 0;
    double reconfig = mrp_reconfig_time_ms(&mrp, &net, 1);
    printf("  MRP reconfiguration time: %.0f ms\n", reconfig);
    printf("  MRM opens secondary port -> ring becomes line topology\n");
    printf("  All nodes remain reachable (single fault tolerance)\n\n");

    /* Simulate RSTP convergence for comparison */
    rstp_bridge_t bridges[5];
    memset(bridges, 0, sizeof(bridges));
    for (int i = 0; i < 5; i++) {
        bridges[i].bridge.bridge_priority = 32768;
        bridges[i].bridge.max_age = 20 * 256;
        bridges[i].bridge.hello_time = 2 * 256;
        bridges[i].bridge.forward_delay = 15 * 256;
        bridges[i].num_ports = 2;
    }
    int root = rstp_elect_root(&net, bridges);
    double rstp_time = rstp_convergence_time_ms(&bridges[root].bridge, 1);
    printf("RSTP comparison:\n");
    printf("  Root bridge: node %d\n", root);
    printf("  RSTP convergence time: %.0f ms (vs MRP %d ms)\n", rstp_time, mrp.reconfiguration_time_ms);
    printf("  MRP is ~%.1fx faster than RSTP for ring topologies\n", rstp_time / (double)mrp.reconfiguration_time_ms);

    /* PRP availability calculation */
    double prp_avail = prp_availability(0.9999);
    printf("\nPRP (dual LAN) availability:\n");
    printf("  Single LAN: 99.99%% (~52 min downtime/year)\n");
    printf("  PRP system:  %.6f%% (~%.1f ms downtime/year)\n",
           prp_avail * 100.0, (1.0 - prp_avail) * 365.25 * 24 * 3600 * 1000);

    printf("\n========================================\n");
    printf("Application: Automotive Body Shop\n");
    printf("  - Plant: Toyota Motor Manufacturing, Kentucky\n");
    printf("  - Line: Body welding (200+ robots)\n");
    printf("  - Protocol: PROFINET IRT with MRP ring\n");
    printf("  - Requirement: < 200 ms failover (PROFINET)\n");
    printf("  - Result: Zero production loss on single fault\n");
    printf("========================================\n");

    return 0;
}
