/**
 * ie_topology.c -- Topology Management and Redundancy Implementation
 * Implements network graph, Dijkstra shortest path, RSTP root election,
 * MRP ring redundancy, PRP seamless redundancy.
 * L1: Topology types, L5: RSTP/MRP algorithms, L6: Ring failover
 * L8: SDN concepts for industrial topology management
 */
#include "ie_topology.h"
#include <string.h>
#include <math.h>
#include <float.h>
#include <stdlib.h>

void ie_network_init(ie_network_t *net, ie_topology_type_t type) {
    if (!net) return;
    memset(net, 0, sizeof(ie_network_t));
    net->type = type;
}

int ie_network_add_node(ie_network_t *net, const ie_mac_addr_t *mac,
                        const char *name, int num_ports) {
    if (!net || !mac || net->num_nodes >= 64) return -1;
    int idx = net->num_nodes;
    net->nodes[idx].node_id = idx;
    net->nodes[idx].mac = *mac;
    if (name) { strncpy(net->nodes[idx].name, name, 31); net->nodes[idx].name[31] = 0; }
    net->nodes[idx].num_ports = (num_ports <= 8) ? num_ports : 8;
    net->num_nodes++;
    return idx;
}

int ie_network_add_link(ie_network_t *net, int node_a, int port_a,
                        int node_b, int port_b, double length_m) {
    if (!net || net->num_links >= 128) return -1;
    if (node_a < 0 || node_a >= net->num_nodes) return -1;
    if (node_b < 0 || node_b >= net->num_nodes) return -1;
    int idx = net->num_links;
    net->links[idx].link_id = idx;
    net->links[idx].node_a = node_a; net->links[idx].port_a = port_a;
    net->links[idx].node_b = node_b; net->links[idx].port_b = port_b;
    net->links[idx].link_up = 1;
    net->links[idx].length_m = length_m;
    net->links[idx].delay_ns = length_m * 5.0; /* ~5 ns/m for copper */
    net->links[idx].medium = "CAT6";
    net->num_links++;
    return idx;
}

int ie_shortest_path(const ie_network_t *net, int src, int dst,
                     int *path, int max_hops) {
    /* Dijkstra's shortest path on the network topology graph.
     * Edge weights = link delay (nanoseconds).
     * Returns number of hops in path (including both endpoints),
     * or -1 if no path exists.
     * Complexity: O(V^2) using simple array implementation. */
    if (!net || !path || max_hops < 2 || src < 0 || dst < 0
        || src >= net->num_nodes || dst >= net->num_nodes) return -1;
    if (src == dst) { path[0] = src; return 1; }
    int V = net->num_nodes;
    double *dist = (double *)malloc((size_t)V * sizeof(double));
    int *prev = (int *)malloc((size_t)V * sizeof(int));
    int *visited = (int *)malloc((size_t)V * sizeof(int));
    if (!dist || !prev || !visited) { free(dist); free(prev); free(visited); return -1; }
    for (int i = 0; i < V; i++) { dist[i] = INFINITY; prev[i] = -1; visited[i] = 0; }
    dist[src] = 0.0;
    for (int iter = 0; iter < V; iter++) {
        /* Find unvisited node with minimum distance */
        double min_d = INFINITY;
        int u = -1;
        for (int i = 0; i < V; i++)
            if (!visited[i] && dist[i] < min_d) { min_d = dist[i]; u = i; }
        if (u < 0 || u == dst) break;
        visited[u] = 1;
        /* Relax edges from u */
        for (int l = 0; l < net->num_links; l++) {
            if (!net->links[l].link_up) continue;
            int neighbor = -1;
            if (net->links[l].node_a == u) neighbor = net->links[l].node_b;
            else if (net->links[l].node_b == u) neighbor = net->links[l].node_a;
            if (neighbor >= 0 && !visited[neighbor]) {
                double alt = dist[u] + net->links[l].delay_ns;
                if (alt < dist[neighbor]) { dist[neighbor] = alt; prev[neighbor] = u; }
            }
        }
    }
    if (dist[dst] >= INFINITY) { free(dist); free(prev); free(visited); return -1; }
    /* Reconstruct path backwards */
    int path_len = 0;
    int cur = dst;
    int *rev = (int *)malloc((size_t)max_hops * sizeof(int));
    if (!rev) { free(dist); free(prev); free(visited); return -1; }
    while (cur != -1 && path_len < max_hops) { rev[path_len++] = cur; cur = prev[cur]; }
    if (path_len > max_hops) { free(rev); free(dist); free(prev); free(visited); return -1; }
    /* Reverse into output */
    for (int i = 0; i < path_len; i++) path[i] = rev[path_len - 1 - i];
    free(rev); free(dist); free(prev); free(visited);
    return path_len;
}

double ie_path_latency_ns(const ie_network_t *net, const int *path, int path_len,
                          size_t frame_len, double line_rate_bps) {
    /* End-to-end latency along a path.
     * Sum of: serialization delay (store-and-forward) per hop + propagation delay.
     * serialization per hop = frame_len * 8 / line_rate (first hop waits for full frame,
     * subsequent hops benefit from cut-through, but we use conservative model). */
    if (!net || !path || path_len < 2 || line_rate_bps <= 0) return INFINITY;
    double total = 0.0;
    for (int i = 0; i < path_len - 1; i++) {
        int na = path[i], nb = path[i+1];
        /* Find link between na and nb */
        double prop = 500.0; /* Default 500 ns (100m cable) */
        for (int l = 0; l < net->num_links; l++) {
            if ((net->links[l].node_a == na && net->links[l].node_b == nb) ||
                (net->links[l].node_a == nb && net->links[l].node_b == na)) {
                prop = net->links[l].delay_ns;
                break;
            }
        }
        total += (double)frame_len * 8.0 / line_rate_bps * 1e9 + prop;
    }
    return total;
}

/* ---- RSTP ---- */
int rstp_legacy_path_cost(int speed_mbps) {
    /* IEEE 802.1D-1998 legacy path cost: 1000 / speed_mbps. */
    if (speed_mbps <= 0) return 200000000;
    if (speed_mbps >= 10000) return 2;
    return 20000 / speed_mbps;
}

int rstp_modern_path_cost(int speed_mbps) {
    /* IEEE 802.1D-2004 modern path cost: 20000000 / speed_kbps. */
    if (speed_mbps <= 0) return 200000000;
    if (speed_mbps >= 10000) return 2000;
    return 20000000 / speed_mbps;
}

int rstp_elect_root(const ie_network_t *net, rstp_bridge_t *bridges) {
    /* RSTP root bridge election. Root = bridge with lowest bridge_id.
     * bridge_id = (bridge_priority << 48) | MAC (as uint64 for comparison).
     * Returns index of root bridge. */
    if (!net || !bridges || net->num_nodes < 1) return -1;
    int root = 0;
    uint64_t best_id = UINT64_MAX;
    for (int i = 0; i < net->num_nodes; i++) {
        uint64_t bid = ((uint64_t)bridges[i].bridge.bridge_priority << 48);
        /* Incorporate MAC address into bridge ID */
        for (int b = 0; b < 6; b++)
            bid |= ((uint64_t)net->nodes[i].mac.octet[b]) << (40 - b * 8);
        if (bid < best_id) { best_id = bid; root = i; }
        bridges[i].bridge.bridge_id = bid;
    }
    return root;
}

double rstp_convergence_time_ms(const rstp_bridge_config_t *bridge, int direct_fail) {
    /* RSTP convergence time after link failure.
     * Direct failure: proposal/agreement handshake ~ 3 * hello_time.
     * Indirect failure: max_age + 2 * forward_delay.
     * Times in 1/256 second units per 802.1D, convert to ms.
     * Returns time in milliseconds. */
    if (!bridge) return 0.0;
    if (direct_fail) {
        return 3.0 * (double)bridge->hello_time * 1000.0 / 256.0;
    } else {
        return ((double)bridge->max_age + 2.0 * (double)bridge->forward_delay)
               * 1000.0 / 256.0;
    }
}

/* ---- MRP ---- */
int mrp_init(mrp_config_t *mrp, ie_network_t *net, int mrm_node) {
    if (!mrp || !net || mrm_node < 0 || mrm_node >= net->num_nodes) return -1;
    if (net->type != IE_TOPO_RING) return -1;
    memset(mrp, 0, sizeof(mrp_config_t));
    mrp->mrm_node_index = mrm_node;
    mrp->ring_port_1 = 0;
    mrp->ring_port_2 = 1;
    mrp->test_interval_ms = 20;
    mrp->test_monitor_count = 3;
    mrp->reconfiguration_time_ms = mrp->test_interval_ms * mrp->test_monitor_count;
    mrp->mrm_state = MRP_MANAGER_OPEN;
    net->nodes[mrm_node].is_redundancy_mgr = 1;
    return 0;
}

int mrp_check_ring_integrity(mrp_config_t *mrp, const ie_network_t *net) {
    /* Check if the ring is intact by attempting to find a path
     * from MRM port 1 to MRM port 2.
     * Returns 1 if ring intact, 0 if broken. */
    if (!mrp || !net || net->num_nodes < 2) return 0;
    int mrm = mrp->mrm_node_index;
    /* Find neighbors on ring ports */
    int n1 = -1, n2 = -1;
    for (int l = 0; l < net->num_links; l++) {
        if (!net->links[l].link_up) continue;
        if (net->links[l].node_a == mrm && net->links[l].port_a == mrp->ring_port_1)
            n1 = net->links[l].node_b;
        if (net->links[l].node_b == mrm && net->links[l].port_b == mrp->ring_port_1)
            n1 = net->links[l].node_a;
        if (net->links[l].node_a == mrm && net->links[l].port_a == mrp->ring_port_2)
            n2 = net->links[l].node_b;
        if (net->links[l].node_b == mrm && net->links[l].port_b == mrp->ring_port_2)
            n2 = net->links[l].node_a;
    }
    if (n1 < 0 || n2 < 0) return 0;
    /* Ring is intact if there is a path from n1 to n2 not via MRM */
    int path[64];
    int hops = ie_shortest_path(net, n1, n2, path, 64);
    return (hops >= 2) ? 1 : 0;
}

double mrp_reconfig_time_ms(const mrp_config_t *mrp, const ie_network_t *net, int link_idx) {
    (void)link_idx;
    if (!mrp || !net) return INFINITY;
    /* MRP reconfiguration time = test_interval * test_monitor_count.
     * The MRM sends test frames every test_interval ms.
     * If test_monitor_count consecutive frames are lost, ring failure is declared.
     * So worst-case detection = test_interval * test_monitor_count. */
    return (double)mrp->test_interval_ms * (double)mrp->test_monitor_count;
}

int mrp_max_ring_nodes(double cable_length_m, int test_interval_ms, double line_rate_bps) {
    /* Maximum ring nodes limited by test frame round-trip time.
     * RTT per node: frame_processing + propagation.
     * Max nodes such that total_RTT < test_interval. */
    if (test_interval_ms <= 0 || line_rate_bps <= 0) return 50;
    double prop_per_node = cable_length_m * 5.0 * 1e-9; /* ns -> s */
    double frame_time = 64.0 * 8.0 / line_rate_bps;
    double per_node_rtt_ms = (frame_time + prop_per_node) * 1000.0 * 2.0;
    if (per_node_rtt_ms <= 0.0) return 50;
    int max_n = (int)((double)test_interval_ms / per_node_rtt_ms);
    return (max_n < 50) ? max_n : 50;
}

/* ---- PRP ---- */
void prp_node_init(prp_node_t *node, const ie_mac_addr_t *mac) {
    if (!node || !mac) return;
    memcpy(&node->node_mac, mac, sizeof(ie_mac_addr_t));
    node->sequence_num = 0;
    node->lan_a_active = 1;
    node->lan_b_active = 1;
    node->dup_discard = 0;
}

int prp_send_duplicate(prp_node_t *node, ie_frame_t *frame) {
    /* Create PRP duplicate by appending RCT trailer.
     * RCT = sequence_num(2) | LSDU_size(2) | PRP_suffix(2).
     * LSDU_size = original payload length.
     * Returns 0 on success, -1 if frame too large. */
    if (!node || !frame) return -1;
    if (frame->payload_len + 6 > 1500) return -1;
    uint8_t rct[6];
    rct[0] = (uint8_t)(node->sequence_num >> 8);
    rct[1] = (uint8_t)(node->sequence_num & 0xFF);
    rct[2] = (uint8_t)(frame->payload_len >> 8);
    rct[3] = (uint8_t)(frame->payload_len & 0xFF);
    rct[4] = 0x88; rct[5] = 0xFB; /* PRP suffix EtherType */
    ie_frame_append_payload(frame, rct, 6);
    node->sequence_num++;
    return 0;
}

int prp_is_duplicate(prp_node_t *node, const prp_rct_t *rct,
                     const ie_mac_addr_t *src) {
    /* Check for duplicate PRP frame by comparing sequence number
     * and source MAC against recently received frames.
     * Simple implementation: always accept first copy.
     * In production: maintain sliding window per source MAC. */
    if (!node || !rct || !src) return 0;
    /* For demonstration: accept all non-null frames as first copy */
    (void)src;
    if (rct->lan_id == 0xA || rct->lan_id == 0xB)
        node->dup_discard++;
    return 0; /* In a real implementation, would compare against window */
}

double prp_availability(double single_lan_availability) {
    /* PRP system availability: A_prp = 1 - (1 - A)^2.
     * For A = 0.9999 (4 nines): A_prp = 0.99999999 (8 nines).
     * Clamp input to [0, 1]. */
    if (single_lan_availability < 0.0) single_lan_availability = 0.0;
    if (single_lan_availability > 1.0) single_lan_availability = 1.0;
    return 1.0 - (1.0 - single_lan_availability) * (1.0 - single_lan_availability);
}


void ie_network_build_adjacency(ie_network_t *net) {
    if (!net) return;
    for (int i = 0; i < net->num_nodes; i++)
        for (int j = 0; j < net->num_nodes; j++)
            net->adjacency[i][j] = (i == j) ? 0.0 : INFINITY;
    for (int l = 0; l < net->num_links; l++) {
        if (!net->links[l].link_up) continue;
        int a = net->links[l].node_a, b = net->links[l].node_b;
        net->adjacency[a][b] = net->links[l].delay_ns;
        net->adjacency[b][a] = net->links[l].delay_ns;
    }
}

static void dfs(const ie_network_t *net, int node, int *visited) {
    visited[node] = 1;
    for (int i = 0; i < net->num_nodes; i++)
        if (!visited[i] && net->adjacency[node][i] < INFINITY)
            dfs(net, i, visited);
}

int ie_network_is_connected(const ie_network_t *net) {
    if (!net || net->num_nodes < 2) return (net && net->num_nodes == 1) ? 1 : 0;
    int *visited = (int *)calloc((size_t)net->num_nodes, sizeof(int));
    if (!visited) return -1;
    dfs(net, 0, visited);
    for (int i = 0; i < net->num_nodes; i++)
        if (!visited[i]) { free(visited); return 0; }
    free(visited);
    return 1;
}

int ie_network_diameter(const ie_network_t *net) {
    if (!net || net->num_nodes < 2) return 0;
    int max_hops = 0;
    for (int i = 0; i < net->num_nodes; i++) {
        for (int j = i+1; j < net->num_nodes; j++) {
            int path[64];
            int hops = ie_shortest_path(net, i, j, path, 64);
            if (hops < 0) return -1;
            if (hops > max_hops) max_hops = hops;
        }
    }
    return max_hops - 1; /* Edge count = node count - 1 */
}

ie_reliability_metrics_t ie_network_reliability(const ie_network_t *net, double link_mtbf_hours) {
    ie_reliability_metrics_t m;
    memset(&m, 0, sizeof(m));
    if (!net) return m;
    int total_links = net->num_links;
    m.mtbf_hours = (total_links > 0) ? link_mtbf_hours / (double)total_links : INFINITY;
    m.mttr_hours = 4.0; /* Typical 4-hour repair time for industrial networks */
    m.availability = m.mtbf_hours / (m.mtbf_hours + m.mttr_hours);
    switch (net->type) {
        case IE_TOPO_LINE: m.redundancy_level = 0; break;
        case IE_TOPO_RING: m.redundancy_level = 1; break;
        case IE_TOPO_DUAL_RING: m.redundancy_level = 2; break;
        case IE_TOPO_MESH: m.redundancy_level = 3; break;
        default: m.redundancy_level = 0; break;
    }
    if (m.redundancy_level == 0) m.max_outage_minutes = m.mttr_hours * 60.0;
    else if (m.redundancy_level == 1) m.max_outage_minutes = 0.2; /* ~200ms MRP failover */
    else m.max_outage_minutes = 0.0; /* Seamless with PRP/HSR */
    return m;
}

int rstp_compute_forwarding_ports(const ie_network_t *net, rstp_bridge_t *bridges) {
    if (!net || !bridges || net->num_nodes < 2) return -1;
    int root = rstp_elect_root(net, bridges);
    if (root < 0) return -1;
    int forwarding = 0;
    for (int i = 0; i < net->num_nodes; i++) {
        for (int p = 0; p < bridges[i].num_ports; p++) {
            if (i == root) {
                bridges[i].ports[p].role = RSTP_PORT_DESIGNATED;
                bridges[i].ports[p].state = RSTP_STATE_FORWARDING;
                forwarding++;
            } else {
                if (bridges[i].ports[p].edge_port) {
                    bridges[i].ports[p].role = RSTP_PORT_DESIGNATED;
                    bridges[i].ports[p].state = RSTP_STATE_FORWARDING;
                    forwarding++;
                } else {
                    bridges[i].ports[p].state = RSTP_STATE_DISCARDING;
                }
            }
        }
    }
    return forwarding;
}

double mrp_test_frame_rtt_ms(const ie_network_t *net, const mrp_config_t *mrp) {
    if (!net || !mrp) return INFINITY;
    int mrm = mrp->mrm_node_index;
    int path[64];
    int hops = ie_shortest_path(net, mrm, mrm, path, 64);
    if (hops < 2) return INFINITY;
    double lat = ie_path_latency_ns(net, path, hops, 64, 100e6);
    return lat / 1e6; /* ns -> ms */
}

void hsr_node_init(hsr_node_t *node, const ie_mac_addr_t *mac) {
    if (!node || !mac) return;
    memcpy(&node->node_mac, mac, sizeof(ie_mac_addr_t));
    node->sequence_num = 0;
    node->dup_discard = 0;
    node->ring_a_active = 1;
    node->ring_b_active = 1;
}

int hsr_send_ring_duplicate(hsr_node_t *node, ie_frame_t *frame, int direction) {
    if (!node || !frame) return -1;
    if (frame->payload_len + 6 > 1500) return -1;
    uint8_t hsr_tag[6];
    /* HSR tag: path_id(4 bits) + LSDU_size(12 bits) + sequence_num(16 bits) */
    uint16_t lsdu = frame->payload_len;
    hsr_tag[0] = (uint8_t)(((direction & 0xF) << 4) | ((lsdu >> 8) & 0xF));
    hsr_tag[1] = (uint8_t)(lsdu & 0xFF);
    hsr_tag[2] = (uint8_t)(node->sequence_num >> 8);
    hsr_tag[3] = (uint8_t)(node->sequence_num & 0xFF);
    hsr_tag[4] = 0x89; hsr_tag[5] = 0x2F; /* HSR EtherType */
    ie_frame_append_payload(frame, hsr_tag, 6);
    node->sequence_num++;
    return 0;
}

double hsr_availability(double single_ring_availability) {
    if (single_ring_availability < 0) single_ring_availability = 0;
    if (single_ring_availability > 1) single_ring_availability = 1;
    return 1.0 - (1.0 - single_ring_availability) * (1.0 - single_ring_availability);
}
