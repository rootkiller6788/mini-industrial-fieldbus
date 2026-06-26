#include <stdio.h>
#include <string.h>
#include "../include/ie_topology.h"

int main(void) {
    printf("=== Industrial Ethernet Topology Demo ===\n\n");
    ie_network_t net;
    ie_network_init(&net, IE_TOPO_STAR);

    ie_mac_addr_t sw_mac = {{0x00,0x1A,0x2B,0x3C,0x4D,0x5E}};
    ie_mac_addr_t dev_macs[3];
    for (int i = 0; i < 3; i++) {
        dev_macs[i].octet[5] = (uint8_t)(0x10 + i);
    }
    ie_network_add_node(&net, &sw_mac, "Switch", 4);
    for (int i = 0; i < 3; i++) {
        char name[16]; snprintf(name, sizeof(name), "Device-%d", i+1);
        ie_network_add_node(&net, &dev_macs[i], name, 1);
        ie_network_add_link(&net, 0, i, i+1, 0, 30.0);
    }
    printf("Star topology: %d nodes, %d links\n", net.num_nodes, net.num_links);
    printf("Switch: %s (MAC: %02x:%02x:%02x:%02x:%02x:%02x)\n",
           net.nodes[0].name, net.nodes[0].mac.octet[0], net.nodes[0].mac.octet[1],
           net.nodes[0].mac.octet[2], net.nodes[0].mac.octet[3],
           net.nodes[0].mac.octet[4], net.nodes[0].mac.octet[5]);

    int path[10];
    int hops = ie_shortest_path(&net, 1, 3, path, 10);
    if (hops > 0) {
        printf("Path Device-1 -> Device-3: ");
        for (int i = 0; i < hops; i++) printf("%s ", net.nodes[path[i]].name);
        printf("\nHops: %d\n", hops);
        double lat = ie_path_latency_ns(&net, path, hops, 64, 100e6);
        printf("Latency: %.0f ns\n", lat);
    }
    return 0;
}
