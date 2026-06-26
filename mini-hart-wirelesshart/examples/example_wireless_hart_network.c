/**
 * @file example_wireless_hart_network.c
 * @brief Example: WirelessHART Network Formation - L6, L7
 *
 * Simulates a WirelessHART mesh network formation:
 *   1. Creates a gateway and 5 field devices
 *   2. Performs neighbor discovery
 *   3. Builds graph routes using Dijkstra
 *   4. Evaluates mesh reliability
 *   5. Demonstrates channel hopping and time sync
 *
 * Application: Tank farm monitoring at a petrochemical terminal
 * with 5 wireless pressure/temperature sensors reporting to
 * a central gateway (L7).
 */

#include "hart_core.h"
#include "wireless_hart.h"
#include "wireless_mesh.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

#define NUM_DEVICES 6  /* 1 gateway + 5 field devices */

int main(void) {
    printf("=== WirelessHART Mesh Network Simulation ===\n");
    printf("Application: Tank Farm Monitoring\n");
    printf("Location: Rotterdam Petrochemical Terminal\n");
    printf("Devices: 1 Gateway + 5 Field Devices\n\n");

    /* 1. Initialize devices */
    whart_device_t devices[NUM_DEVICES];
    uint16_t nicknames[NUM_DEVICES] = {0x0001, 0x8001, 0x8002, 0x8003, 0x8004, 0x8005};
    const char *names[NUM_DEVICES] = {
        "Gateway", "Tank-TK101", "Tank-TK102", "Tank-TK103",
        "Tank-TK104", "Tank-TK105"
    };

    uint8_t i;
    for (i = 0; i < NUM_DEVICES; i++) {
        whart_device_role_t role = (i == 0) ? WHART_ROLE_GATEWAY : WHART_ROLE_FIELD_DEVICE;
        whart_device_init(&devices[i], role);
        devices[i].nickname = nicknames[i];

        /* Configure as tank level/pressure sensor */
        devices[i].hart_dev.unique_id.device_id = 0x1000 + i;
        devices[i].hart_dev.unique_id.manufacturer_id = 0x26;  /* Emerson */
        memcpy(devices[i].hart_dev.tag, names[i], strlen(names[i]));

        /* Set PHY: channel 15, 0 dBm */
        whart_phy_configure(&devices[i], 15, 0);

        /* Set process variable (tank level in meters) */
        double levels[] = {0.0, 8.5, 6.2, 9.1, 4.7, 7.3};
        hart_device_set_variable(&devices[i].hart_dev, 0, levels[i]);
        printf("  %s: nickname=0x%04X, level=%.1f m, role=%d\n",
               names[i], devices[i].nickname,
               devices[i].hart_dev.device_vars[0].value,
               devices[i].role);
    }

    /* 2. Build neighbor relationships (simulated RSSI-based) */
    printf("\n--- Neighbor Discovery ---\n");
    int8_t rssi_matrix[NUM_DEVICES][NUM_DEVICES] = {
        {  0, -45, -52, -60, -68, -72},
        {-45,   0, -40, -55, -65, -70},
        {-52, -40,   0, -42, -58, -68},
        {-60, -55, -42,   0, -44, -62},
        {-68, -65, -58, -44,   0, -48},
        {-72, -70, -68, -62, -48,   0}
    };

    for (i = 0; i < NUM_DEVICES; i++) {
        uint8_t j;
        for (j = 0; j < NUM_DEVICES; j++) {
            if (i != j && rssi_matrix[i][j] > -75) {
                hart_unique_id_t uid;
                memset(&uid, 0, sizeof(uid));
                uid.device_id = 0x1000 + j;
                whart_add_neighbor(&devices[i], nicknames[j], &uid, rssi_matrix[i][j]);
            }
        }
        printf("  %s: %u neighbors, best RSSI=%d dBm\n",
               names[i], devices[i].num_neighbors,
               devices[i].num_neighbors > 0 ? devices[i].neighbors[0].rssi_dbm : 0);
    }

    /* 3. Build network graph and compute routes */
    printf("\n--- Route Computation ---\n");
    whart_network_graph_t graph;
    whart_build_network_graph(&devices[0], &graph);  /* From gateway perspective */
    printf("Network graph: %u nodes\n", graph.num_nodes);

    whart_routing_table_t rt;
    whart_routing_init(&rt, devices[0].nickname, devices[0].nickname);
    uint8_t connected = whart_build_graph_route(&rt, &graph, 0);
    printf("Graph route 0: %u nodes connected to gateway\n", connected);

    /* 4. Evaluate mesh reliability */
    printf("\n--- Reliability Analysis ---\n");
    for (i = 1; i < NUM_DEVICES; i++) {
        /* Build graph from each device's perspective */
        whart_network_graph_t dev_graph;
        whart_build_network_graph(&devices[i], &dev_graph);
        whart_routing_table_t dev_rt;
        whart_routing_init(&dev_rt, devices[i].nickname, devices[0].nickname);
        whart_build_graph_route(&dev_rt, &dev_graph, 0);

        double reliability = whart_mesh_reliability(&dev_rt, devices[i].nickname,
                                                     devices[0].nickname);
        uint8_t disjoint = whart_count_disjoint_paths(&dev_graph,
                                                       devices[i].nickname,
                                                       devices[0].nickname);
        printf("  %s: reliability=%.2f%%, disjoint_paths=%u\n",
               names[i], reliability * 100.0, disjoint);
    }

    /* 5. Channel hopping demonstration */
    printf("\n--- Channel Hopping Sequence ---\n");
    printf("First 10 slots for Tank-TK101 (nickname 0x8001):\n  ");
    uint8_t blacklist[4] = {0};
    uint8_t bl_len = 0;
    uint32_t asn;
    for (asn = 0; asn < 10; asn++) {
        uint8_t ch = whart_channel_hop(asn, 0x8001, blacklist, bl_len);
        printf("CH%d ", ch);
    }
    printf("\n");

    /* 6. Time synchronization */
    printf("\n--- Time Synchronization ---\n");
    whart_time_sync_t sync;
    whart_time_sync_init(&sync);
    whart_time_sync_update(&sync, 10000, 100000000);
    uint32_t current_asn = whart_asn_from_local_time(&sync, 101000000);
    printf("ASN at 101s: %u (expected ~10100)\n", current_asn);

    /* 7. Summary */
    printf("\n========================================\n");
    printf("Tank Farm Monitoring Network: ONLINE\n");
    printf("  Total devices: %d\n", NUM_DEVICES);
    printf("  Mesh topology: %u nodes in graph\n", graph.num_nodes);
    printf("  All tanks reporting nominal levels\n");
    printf("========================================\n");

    return 0;
}
