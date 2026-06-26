#include "ethercat_profinet.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int main(void) {
    printf("=== Fieldbus Topology Discovery ===\n\n");
    ec_topology_t topo;
    if (ec_topology_init(&topo, 6) != 0) { printf("Failed\n"); return 1; }
    for (uint16_t i = 0; i < 5; i++) {
        ec_topology_node_t node;
        memset(&node, 0, sizeof(node));
        node.node_id = i;
        node.device_type = (i == 0) ? 0 : 1;
        node.port_count = (i == 0 || i == 4) ? 1 : 2;
        node.port_states[0] = 1;
        if (i > 0) node.parent_node_id = i - 1;
        if (i == 4) node.ring_redundancy = 1;
        node.processing_delay_ns = (i == 0) ? 2000 : 1000;
        node.cable_delay_ns[0] = 500;
        ec_topology_add_node(&topo, &node);
    }
    printf("Added %zu nodes\n", topo.num_nodes);
    ec_topology_compute_depth(&topo, 0);
    int tt = ec_topology_detect_type(&topo);
    const char *tnames[] = {"Line","Ring","Star","Tree"};
    printf("Topology: %s, Max depth: %u hops\n", tnames[tt >= 0 && tt <= 3 ? tt : 0], topo.max_depth);
    ec_topology_compute_delay(&topo);
    printf("Total propagation: %.0f ns\n", topo.total_propagation_delay_ns);
    printf("Node table:\n");
    for (size_t i = 0; i < topo.num_nodes; i++) {
        printf("  Node %u: parent=%u depth=%u delay=%u ns\n",
               topo.nodes[i].node_id, topo.nodes[i].parent_node_id,
               topo.nodes[i].depth, topo.nodes[i].processing_delay_ns);
    }
    uint16_t ring[8]; size_t rc;
    if (ec_topology_find_ring(&topo, ring, &rc, 8) == 1) {
        printf("Ring nodes: %zu found\n", rc);
        for (size_t i = 0; i < rc; i++) printf("  Node %u\n", ring[i]);
    }
    ec_topology_free(&topo);
    return 0;
}
