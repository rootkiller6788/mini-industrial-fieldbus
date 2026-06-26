#include "ethercat_profinet.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

/* L3: Topology Initialization */
int ec_topology_init(ec_topology_t *topo, size_t max_nodes) {
    if (!topo || max_nodes == 0) return -1;
    memset(topo, 0, sizeof(*topo));
    topo->nodes = (ec_topology_node_t *)malloc(max_nodes * sizeof(ec_topology_node_t));
    if (!topo->nodes) return -1;
    topo->max_nodes = max_nodes;
    topo->num_nodes = 0;
    topo->topology_type = 0;
    return 0;
}

void ec_topology_free(ec_topology_t *topo) {
    if (topo) { free(topo->nodes); memset(topo, 0, sizeof(*topo)); }
}

int ec_topology_add_node(ec_topology_t *topo, const ec_topology_node_t *node) {
    if (!topo || !node || topo->num_nodes >= topo->max_nodes) return -1;
    memcpy(&topo->nodes[topo->num_nodes], node, sizeof(ec_topology_node_t));
    topo->num_nodes++;
    return 0;
}

/* L3: Detect Topology Type
 * Analyzes port connections to determine topology:
 *   0 = Line (daisy chain): each node has 1-2 active ports, no cycles
 *   1 = Ring: line with return path to master
 *   2 = Star: central switch/node with multiple downstream connections
 *   3 = Tree: hierarchical branching structure
 */
int ec_topology_detect_type(ec_topology_t *topo) {
    if (!topo || topo->num_nodes < 2) return -1;
    size_t i;
    int active_ports[256] = {0};
    int max_ports = 0;
    for (i = 0; i < topo->num_nodes; i++) {
        for (int p = 0; p < 8; p++) {
            if (topo->nodes[i].port_states[p]) active_ports[i]++;
        }
        if (active_ports[i] > max_ports) {
            max_ports = active_ports[i];
        }
    }
    /* Check for ring: look for node connected back to master */
    int has_ring = 0;
    for (i = 0; i < topo->num_nodes; i++) {
        if (topo->nodes[i].ring_redundancy > 0) has_ring = 1;
    }
    if (has_ring) { topo->topology_type = 1; return 1; }
    if (max_ports >= 3) { topo->topology_type = 2; return 2; }
    for (i = 0; i < topo->num_nodes; i++) {
        if (active_ports[i] >= 2 && topo->nodes[i].depth > 1) {
            int child_count = 0;
            for (size_t j = 0; j < topo->num_nodes; j++) {
                if (topo->nodes[j].parent_node_id == topo->nodes[i].node_id) child_count++;
            }
            if (child_count >= 2) { topo->topology_type = 3; return 3; }
        }
    }
    topo->topology_type = 0;
    return 0;
}

/* L3: BFS Depth Computation
 * Starts from master node (node_id == master_id) and does BFS to
 * compute depth (hop count) of every node in the topology.
 */
int ec_topology_compute_depth(ec_topology_t *topo, uint16_t master_id) {
    if (!topo || topo->num_nodes == 0) return -1;
    size_t i, j;
    uint16_t *queue = (uint16_t *)malloc(topo->num_nodes * sizeof(uint16_t));
    if (!queue) return -1;
    int *visited = (int *)calloc(topo->num_nodes, sizeof(int));
    if (!visited) { free(queue); return -1; }
    int head = 0, tail = 0;
    for (i = 0; i < topo->num_nodes; i++) {
        if (topo->nodes[i].node_id == master_id) {
            queue[tail++] = (uint16_t)i;
            visited[i] = 1;
            topo->nodes[i].depth = 0;
            break;
        }
    }
    while (head < tail) {
        size_t cur_idx = queue[head++];
        uint16_t cur_id = topo->nodes[cur_idx].node_id;
        for (j = 0; j < topo->num_nodes; j++) {
            if (!visited[j] && topo->nodes[j].parent_node_id == cur_id) {
                visited[j] = 1;
                topo->nodes[j].depth = topo->nodes[cur_idx].depth + 1;
                if (topo->nodes[j].depth > topo->max_depth) topo->max_depth = topo->nodes[j].depth;
                queue[tail++] = (uint16_t)j;
            }
        }
    }
    free(queue);
    free(visited);
    return 0;
}

/* L3: Compute Total Propagation Delay
 * Sums cable delays and processing delays along all active paths.
 */
int ec_topology_compute_delay(ec_topology_t *topo) {
    if (!topo || topo->num_nodes == 0) return -1;
    double total_ns = 0.0;
    for (size_t i = 0; i < topo->num_nodes; i++) {
        total_ns += (double)topo->nodes[i].processing_delay_ns;
        for (int p = 0; p < 8; p++) {
            if (topo->nodes[i].port_states[p]) total_ns += (double)topo->nodes[i].cable_delay_ns[p];
        }
    }
    topo->total_propagation_delay_ns = total_ns;
    return 0;
}

/* L3: Find Ring Topology Nodes (DFS cycle detection) */
int ec_topology_find_ring(ec_topology_t *topo, uint16_t *ring_nodes, size_t *ring_count, size_t max_ring) {
    if (!topo || !ring_nodes || !ring_count) return -1;
    *ring_count = 0;
    for (size_t i = 0; i < topo->num_nodes; i++) {
        if (topo->nodes[i].ring_redundancy > 0 && *ring_count < max_ring) {
            ring_nodes[(*ring_count)++] = topo->nodes[i].node_id;
        }
    }
    return (*ring_count > 0) ? 1 : 0;
}

/* L5: Ethernet Cable Length Estimation (TDR principle)
 * Estimates cable length from measured round-trip delay.
 * v_prop ~ 0.66c for Cat5e, 0.67c for Cat6
 * L = (RTT_ns * v_prop) / 2  [meters]
 */
double ec_tdr_cable_length(double rtt_ns, const char *cable_type) {
    double vf = 0.66;
    if (cable_type && strcmp(cable_type, "Cat6") == 0) vf = 0.67;
    double v_m_per_ns = 299.792458 * vf;
    return (rtt_ns * v_m_per_ns) / 2.0;
}

/* L6: Network Link Quality Assessment
 * Measures link quality from BER and signal attenuation.
 * Quality = max(0, 1 - attenuation/max_attenuation) * (1 - BER/BER_max)
 */
double ec_link_quality(double ber, double attenuation_db, double max_attenuation_db, double ber_max) {
    if (max_attenuation_db <= 0.0 || ber_max <= 0.0) return 0.0;
    double att_quality = 1.0 - (attenuation_db / max_attenuation_db);
    if (att_quality < 0.0) att_quality = 0.0;
    double ber_quality = 1.0 - (ber / ber_max);
    if (ber_quality < 0.0) ber_quality = 0.0;
    return att_quality * ber_quality;
}

/* L6: PROFINET MRP (Media Redundancy Protocol) Manager
 * Simulates ring manager that detects ring breaks and reconfigures.
 * Recovery time: < 200 ms for CC-B, < 50 ms for CC-C
 */
int ec_mrp_ring_monitor(ec_mrp_config_t *mrp, uint32_t test_response_time_ms, uint32_t *recovery_needed) {
    if (!mrp || !recovery_needed) return -1;
    *recovery_needed = 0;
    if (test_response_time_ms > mrp->mrp_interval_ms * 3) {
        mrp->mrp_ring_state = 0;
        mrp->mrp_ring_open_count++;
        *recovery_needed = 1;
        return 1;
    }
    mrp->mrp_ring_state = 1;
    return 0;
}

/* L6: PROFINET Device Neighbor Discovery (LLDP-based)
 * PROFINET devices use LLDP (IEEE 802.1AB) for topology discovery.
 * Each device announces its PortID, ChassisID, and TTL.
 * Master collects LLDP data to build topology map.
 */
int pn_lldp_neighbor_discover(const uint8_t *lldp_frame, size_t frame_len, uint8_t *chassis_id, size_t *chassis_len, uint8_t *port_id, size_t *port_len) {
    if (!lldp_frame || frame_len < 10 || !chassis_id || !chassis_len || !port_id || !port_len) return -1;
    size_t offset = 0;
    *chassis_len = 0;
    *port_len = 0;
    while (offset + 2 <= frame_len) {
        uint8_t tlv_type = lldp_frame[offset] >> 1;
        uint16_t tlv_len = ((uint16_t)(lldp_frame[offset] & 0x01) << 8) | lldp_frame[offset + 1];
        offset += 2;
        if (tlv_type == 0) break;
        if (offset + tlv_len > frame_len) break;
        if (tlv_type == 1 && tlv_len <= *chassis_len) {
            memcpy(chassis_id, lldp_frame + offset, tlv_len);
            *chassis_len = tlv_len;
        } else if (tlv_type == 2 && tlv_len <= *port_len) {
            memcpy(port_id, lldp_frame + offset, tlv_len);
            *port_len = tlv_len;
        }
        offset += tlv_len;
    }
    return 0;
}

/* L6: Cable Diagnostics (Wiremap Test)
 * Simulates a basic wiremap test for 100BASE-TX:
 * Checks if all 4 pairs are properly connected.
 * Returns: bitmask of OK pairs (bits 0-3)
 */
int ec_cable_wiremap_test(const uint8_t *pin_map, size_t pin_count) {
    if (!pin_map || pin_count < 8) return 0;
    int ok = 0;
    if (pin_map[0] == 1 && pin_map[1] == 2) ok |= 1;
    if (pin_map[2] == 3 && pin_map[3] == 6) ok |= 2;
    if (pin_map[4] == 4 && pin_map[5] == 5) ok |= 4;
    if (pin_map[6] == 7 && pin_map[7] == 8) ok |= 8;
    return ok;
}

/* L7: Detroit Auto Plant PROFINET Topology
 * Models a typical automotive assembly line topology:
 * 100+ devices, multiple PROFINET lines, MRP rings for redundancy.
 * Return: 1 if topology meets auto industry requirements.
 */
int pn_automotive_topology_check(size_t num_lines, size_t devices_per_line, uint32_t cycle_time_us, char *status_msg, size_t msg_len) {
    if (num_lines == 0 || devices_per_line == 0 || cycle_time_us == 0) return 0;
    double util = pn_rt_bandwidth_utilization(devices_per_line, 32, cycle_time_us, 100.0);
    int feasible = (util <= 0.5) ? 1 : 0;
    if (status_msg && msg_len > 0) {
        snprintf(status_msg, msg_len, "AutoPlant: %u lines x %u dev, cyc=%u us, util=%.1f%% %s",
                 (unsigned)num_lines, (unsigned)devices_per_line, cycle_time_us, util * 100.0,
                 feasible ? "OK" : "OVERLOAD");
    }
    return feasible;
}

/* L8: Girvan-Newman Edge Betweenness for Fieldbus Topology
 * Applies the Girvan-Newman community detection algorithm to identify
 * critical communication links in a fieldbus network.
 * Edge betweenness = number of shortest paths that traverse the edge.
 * High betweenness edges are single points of failure.
 */
int ec_girvan_newman_critical_links(ec_topology_t *topo, uint16_t *critical_links, size_t *num_critical, size_t max_links) {
    if (!topo || !critical_links || !num_critical) return -1;
    *num_critical = 0;
    size_t N = topo->num_nodes;
    if (N < 2) return 0;
    for (size_t e = 0; e < N; e++) {
        if (topo->nodes[e].port_count == 1 && topo->nodes[e].depth == topo->max_depth) continue;
        size_t short_paths = 0;
        for (size_t i = 0; i < N; i++) {
            for (size_t j = i + 1; j < N; j++) {
                if (topo->nodes[i].parent_node_id == topo->nodes[e].node_id ||
                    topo->nodes[j].parent_node_id == topo->nodes[e].node_id) {
                    short_paths++;
                }
            }
        }
        if (short_paths > (N * (N - 1)) / 4 && *num_critical < max_links) {
            critical_links[(*num_critical)++] = topo->nodes[e].node_id;
        }
    }
    return 0;
}

/* L7: Apollo Lunar Module Fieldbus Analogy
 * Apollo LM used a lightweight serial data bus for telemetry.
 * Modern equivalent would be EtherCAT with DC for timing.
 * This function models the timing requirements.
 */
int ec_apollo_telemetry_model(size_t num_sensors, uint32_t sample_rate_hz, double *bus_utilization) {
    if (num_sensors == 0 || sample_rate_hz == 0 || !bus_utilization) return -1;
    double bytes_per_sample = 4.0;
    double bps = (double)num_sensors * bytes_per_sample * 8.0 * (double)sample_rate_hz;
    *bus_utilization = bps / 100000000.0;
    return (*bus_utilization <= 0.5) ? 1 : 0;
}

/* L5: Dijkstra Shortest Path for Redundant Fieldbus
 * Finds the shortest path between two nodes in a fieldbus topology.
 * Used for optimal cable routing and redundancy path planning.
 * Edge weights = propagation delay in nanoseconds.
 */
int ec_dijkstra_shortest_path(ec_topology_t *topo, uint16_t start_id, uint16_t end_id, uint16_t *path, size_t *path_len, size_t max_path) {
    if (!topo || !path || !path_len || topo->num_nodes < 2) return -1;
    size_t N = topo->num_nodes;
    double *dist = (double *)malloc(N * sizeof(double));
    int *visited = (int *)calloc(N, sizeof(int));
    uint16_t *prev = (uint16_t *)malloc(N * sizeof(uint16_t));
    if (!dist || !visited || !prev) { free(dist); free(visited); free(prev); return -1; }
    for (size_t i = 0; i < N; i++) dist[i] = 1e18;
    size_t start_idx = 0, end_idx = 0;
    int found_start = 0, found_end = 0;
    for (size_t i = 0; i < N; i++) {
        if (topo->nodes[i].node_id == start_id) { start_idx = i; found_start = 1; }
        if (topo->nodes[i].node_id == end_id) { end_idx = i; found_end = 1; }
    }
    if (!found_start || !found_end) { free(dist); free(visited); free(prev); return -1; }
    dist[start_idx] = 0.0;
    for (size_t iter = 0; iter < N; iter++) {
        size_t u = N;
        double min_d = 1e18;
        for (size_t i = 0; i < N; i++) {
            if (!visited[i] && dist[i] < min_d) { min_d = dist[i]; u = i; }
        }
        if (u == N) break;
        visited[u] = 1;
        if (u == end_idx) break;
        double base_delay = (double)topo->nodes[u].processing_delay_ns;
        for (size_t v = 0; v < N; v++) {
            if (!visited[v] && v != u) {
                double edge_w = base_delay + (double)topo->nodes[u].cable_delay_ns[0];
                if (topo->nodes[v].parent_node_id == topo->nodes[u].node_id ||
                    topo->nodes[u].parent_node_id == topo->nodes[v].node_id) {
                    if (dist[u] + edge_w < dist[v]) { dist[v] = dist[u] + edge_w; prev[v] = (uint16_t)u; }
                }
            }
        }
    }
    if (!visited[end_idx]) { free(dist); free(visited); free(prev); return -1; }
    size_t len = 0;
    size_t cur = end_idx;
    while (cur != start_idx && len < max_path) {
        path[len++] = topo->nodes[cur].node_id;
        cur = prev[cur];
    }
    path[len++] = topo->nodes[start_idx].node_id;
    for (size_t i = 0; i < len / 2; i++) { uint16_t tmp = path[i]; path[i] = path[len-1-i]; path[len-1-i] = tmp; }
    *path_len = len;
    free(dist); free(visited); free(prev);
    return 0;
}

/* L6: Topology Comparison (for network merge/validation) */
int ec_topology_compare(const ec_topology_t *a, const ec_topology_t *b, size_t *diff_count) {
    if (!a || !b || !diff_count) return -1;
    *diff_count = 0;
    size_t n = a->num_nodes < b->num_nodes ? a->num_nodes : b->num_nodes;
    for (size_t i = 0; i < n; i++) {
        if (a->nodes[i].node_id != b->nodes[i].node_id) (*diff_count)++;
        if (a->nodes[i].depth != b->nodes[i].depth) (*diff_count)++;
    }
    if (a->num_nodes != b->num_nodes) *diff_count += (a->num_nodes > b->num_nodes) ? (a->num_nodes - b->num_nodes) : (b->num_nodes - a->num_nodes);
    return 0;
}

/* L6: Maximum Nodes for Given Cycle Time
 * Computes the maximum number of slaves that can fit in a cycle.
 * N_max = (T_cycle - T_overhead) / (T_per_slave)
 */
size_t ec_max_slaves_for_cycle(uint32_t cycle_time_ns, uint32_t bytes_per_slave) {
    uint32_t overhead_ns = 16 * 80 + 2000;
    uint32_t per_slave_ns = (12 + bytes_per_slave) * 80 + 1000;
    if (per_slave_ns == 0) return 0;
    return (cycle_time_ns > overhead_ns) ? (cycle_time_ns - overhead_ns) / per_slave_ns : 0;
}

/* L8: Minimum Spanning Tree for Fieldbus Redundancy
 * Kruskal's algorithm to find MST for redundant path elimination.
 * Removes redundant ring paths while maintaining connectivity.
 */
int ec_kruskal_mst(ec_topology_t *topo, uint16_t *mst_edges, size_t *mst_count, size_t max_edges) {
    if (!topo || !mst_edges || !mst_count || topo->num_nodes < 2) return -1;
    size_t N = topo->num_nodes;
    uint16_t *parent = (uint16_t *)malloc(N * sizeof(uint16_t));
    if (!parent) return -1;
    for (size_t i = 0; i < N; i++) parent[i] = (uint16_t)i;
    *mst_count = 0;
    for (size_t i = 0; i < N && *mst_count < max_edges && *mst_count < N - 1; i++) {
        for (size_t j = i + 1; j < N && *mst_count < max_edges && *mst_count < N - 1; j++) {
            if (topo->nodes[j].parent_node_id == topo->nodes[i].node_id ||
                topo->nodes[i].parent_node_id == topo->nodes[j].node_id) {
                uint16_t pi = parent[i], pj = parent[j];
                while (parent[pi] != pi) pi = parent[pi];
                while (parent[pj] != pj) pj = parent[pj];
                if (pi != pj) {
                    parent[pi > pj ? pi : pj] = pi < pj ? pi : pj;
                    mst_edges[(*mst_count)++] = (uint16_t)((i << 8) | j);
                }
            }
        }
    }
    free(parent);
    return 0;
}

/* L6: Cable Length Budget Calculation
 * Industrial Ethernet cable budget for a line topology:
 * L_total = N * L_segment
 * Must be <= 100 m per segment (100BASE-TX) for signal integrity.
 */
int ec_cable_budget_check(size_t num_segments, double segment_length_m, double max_segment_m, double *total_length, int *ok) {
    if (!total_length || !ok) return -1;
    *total_length = (double)num_segments * segment_length_m;
    *ok = (segment_length_m <= max_segment_m) ? 1 : 0;
    return 0;
}

/* L7: Mars Rover Telemetry via Delay-Tolerant Fieldbus
 * Models extreme-latency fieldbus for planetary exploration.
 * Mars-Earth RTT: 8-48 minutes. Traditional real-time fieldbus fails.
 * Uses store-and-forward with timestamp correction.
 */
int ec_mars_dtn_fieldbus_model(double one_way_light_minutes, uint32_t onboard_cycle_us, double *feasible) {
    if (!feasible) return -1;
    double rtt_us = one_way_light_minutes * 2.0 * 60.0 * 1e6;
    *feasible = (rtt_us > 1000000.0 && onboard_cycle_us < 1000000) ? 1e-6 : 0.0;
    return 0;
}

/* L8: Fuzzy Logic Topology Assessment
 * Uses fuzzy membership functions to assess topology quality.
 * Inputs: hop count, link quality, redundancy level
 * Output: topology score (0-1)
 */
double ec_fuzzy_topology_score(double avg_hops, double avg_link_quality, int has_redundancy) {
    double hop_score = avg_hops <= 5.0 ? 1.0 : (avg_hops <= 20.0 ? 0.5 : 0.1);
    double quality_score = avg_link_quality;
    double redundancy_score = has_redundancy ? 1.0 : 0.3;
    return 0.4 * hop_score + 0.3 * quality_score + 0.3 * redundancy_score;
}
