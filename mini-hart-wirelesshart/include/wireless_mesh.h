#ifndef WIRELESS_MESH_H
#define WIRELESS_MESH_H

/**
 * @file wireless_mesh.h
 * @brief WirelessHART Mesh Routing - Graph Routes, Source Routes, Dijkstra - L5, L6, L8
 *
 * WirelessHART uses redundant mesh routing:
 *   - Graph routes: pre-configured directed graphs from field device to gateway
 *   - Source routes: explicit hop-by-hop path in packet header
 *   - Duocast: transmit to two neighbors for redundancy
 *
 * L5 - Algorithms: Dijkstra shortest path, graph route construction,
 *      source route construction, path redundancy.
 * L6 - Canonical Problems: mesh network formation, redundant path
 *      routing, route repair after node failure.
 * L8 - Advanced: multi-graph load balancing, adaptive route selection
 *      based on link quality, duocast optimization.
 */

#include "hart_core.h"
#include "wireless_hart.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define WHART_INFINITE_COST    0xFFFF
#define WHART_MAX_PATH_LEN     16

/** Graph route: a directed acyclic graph rooted at the gateway */
typedef struct {
    uint8_t   graph_id;
    uint16_t  gateway_nickname;
    uint16_t  parent_nickname;
    uint16_t  children[WHART_MAX_NEIGHBORS];
    uint8_t   num_children;
    uint8_t   hop_count;
    bool      is_connected;
} whart_graph_route_t;

/** Source route: an explicit ordered list of hops */
typedef struct {
    uint16_t hops[WHART_MAX_PATH_LEN];
    uint8_t  num_hops;
    uint8_t  route_id;
    uint32_t last_used_s;
    bool     is_valid;
} whart_source_route_t;

/** Link quality metric: combines RSSI, LQI, PER */
typedef struct {
    double   rssi_weight;
    double   lqi_weight;
    double   per_weight;
    double   link_score;       /* 0.0 (dead) to 1.0 (perfect) */
    uint32_t packets_sent;
    uint32_t packets_acked;
    double   packet_error_rate;
    int8_t   avg_rssi;
    uint8_t  avg_lqi;
} whart_link_metric_t;

/** Mesh routing table entry */
typedef struct {
    uint16_t destination;
    uint16_t next_hop;
    uint8_t  graph_id;
    uint8_t  hop_count;
    uint8_t  route_type;       /* 0=graph, 1=source, 2=direct */
    whart_link_metric_t metric;
    uint32_t last_updated_s;
} whart_route_entry_t;

/** Full mesh routing table */
typedef struct {
    whart_route_entry_t entries[WHART_MAX_ROUTES * 4];
    uint8_t             num_entries;
    whart_graph_route_t graphs[WHART_MAX_GRAPHS];
    uint8_t             num_graphs;
    whart_source_route_t source_routes[WHART_MAX_ROUTES];
    uint8_t             num_source_routes;
    uint16_t            local_nickname;
    uint16_t            gateway_nickname;
} whart_routing_table_t;

/** Network graph for Dijkstra computation */
typedef struct {
    uint16_t num_nodes;
    uint16_t nodes[WHART_MAX_NEIGHBORS];
    double   adjacency[WHART_MAX_NEIGHBORS][WHART_MAX_NEIGHBORS];
    bool     has_edge[WHART_MAX_NEIGHBORS][WHART_MAX_NEIGHBORS];
} whart_network_graph_t;

/* ============================================================
 * L5: Routing Algorithms
 * ============================================================ */

/**
 * @brief Initialize routing table for a device.
 *
 * Complexity: O(1)
 */
void whart_routing_init(whart_routing_table_t *rt, uint16_t local_nickname,
                         uint16_t gateway_nickname);

/**
 * @brief Dijkstra shortest path: compute best next hop to each destination.
 *
 * Standard Dijkstra algorithm on the network graph with link quality
 * as edge weights. Finds minimum-cost path from root (gateway) to all
 * nodes for downstream, and from all nodes to gateway for upstream.
 *
 * Complexity: O(V^2) where V = number of nodes in graph
 *
 * Theorem (Dijkstra 1959): For a graph with non-negative edge weights,
 * Dijkstra's algorithm finds the shortest path from source to all
 * reachable vertices in O(V^2) time (or O(E + V*log V) with heap).
 *
 * @param graph  Network topology graph
 * @param source Source node index for path computation
 * @param dist   Output: shortest distances to all nodes
 * @param prev   Output: predecessor node for path reconstruction
 */
void whart_dijkstra(const whart_network_graph_t *graph, uint16_t source,
                     double *dist, int32_t *prev);

/**
 * @brief Build graph route from gateway to a device.
 *
 * Constructs the parent-child relationships that form a directed
 * acyclic graph rooted at the gateway. Each node selects its parent
 * based on lowest-cost path to gateway.
 *
 * Complexity: O(N * V^2) where N = number of graphs, V = vertices
 *
 * @param rt     Routing table to populate
 * @param graph  Network topology
 * @param graph_id Graph identifier
 * @return       Number of nodes connected in this graph
 */
uint8_t whart_build_graph_route(whart_routing_table_t *rt,
                                 const whart_network_graph_t *graph,
                                 uint8_t graph_id);

/**
 * @brief Build source route: explicit hop-by-hop path.
 *
 * Uses Dijkstra to compute the path, then stores it as an ordered
 * list of nicknames from source to destination.
 *
 * Complexity: O(V^2)
 *
 * @param rt    Routing table
 * @param graph Network graph
 * @param src   Source device nickname
 * @param dst   Destination device nickname
 * @return      Route ID (index in rt->source_routes), -1 on failure
 */
int32_t whart_build_source_route(whart_routing_table_t *rt,
                                  const whart_network_graph_t *graph,
                                  uint16_t src, uint16_t dst);

/**
 * @brief Select next hop for a packet based on routing table.
 *
 * Decision priority:
 *   1. Source route (if specified in packet header)
 *   2. Graph route (pre-configured directed graph)
 *   3. Direct neighbor (if destination is a neighbor)
 *
 * Complexity: O(R) where R = number of route entries
 *
 * @param rt   Routing table
 * @param dst  Destination nickname
 * @param graph_id Preferred graph ID (0xFF = any)
 * @param next_hop Output: next hop nickname
 * @return      true if route found
 */
bool whart_select_next_hop(const whart_routing_table_t *rt, uint16_t dst,
                            uint8_t graph_id, uint16_t *next_hop);

/* ============================================================
 * L6: Network Topology Management
 * ============================================================ */

/**
 * @brief Build network graph from neighbor tables.
 *
 * Collects neighbor information from all reachable devices to
 * construct a complete topology graph for routing decisions.
 *
 * Complexity: O(N^2) where N = number of devices
 *
 * @param dev    Local device (provides neighbor list)
 * @param graph  Output: populated network graph
 */
void whart_build_network_graph(const whart_device_t *dev,
                                whart_network_graph_t *graph);

/**
 * @brief Evaluate path redundancy: count disjoint paths to gateway.
 *
 * Two paths are disjoint if they share no intermediate nodes.
 * More disjoint paths = higher reliability.
 *
 * Complexity: O(V * (V+E)) using repeated Dijkstra with node removal
 *
 * @param graph     Network topology
 * @param node      Source node
 * @param gateway   Destination (gateway) node
 * @return          Number of node-disjoint paths
 */
uint8_t whart_count_disjoint_paths(const whart_network_graph_t *graph,
                                    uint16_t node, uint16_t gateway);

/**
 * @brief Find optimal duocast partner for a given primary parent.
 *
 * Selects a secondary parent that maximizes path disjointness
 * while maintaining acceptable link quality.
 *
 * Complexity: O(N^2)
 *
 * @param graph          Network topology
 * @param node           Source node
 * @param primary_parent Primary parent nickname
 * @param secondary      Output: recommended secondary parent
 * @return               true if a suitable partner was found
 */
bool whart_find_duocast_partner(const whart_network_graph_t *graph,
                                 uint16_t node, uint16_t primary_parent,
                                 uint16_t *secondary);

/* ============================================================
 * L8: Advanced Routing Features
 * ============================================================ */

/**
 * @brief Multi-graph load balancing: distribute traffic across graphs.
 *
 * Assigns traffic flows to different graph routes to balance
 * network load and avoid congestion on any single path.
 *
 * Complexity: O(G * V) where G = number of graphs
 *
 * @param rt         Routing table with multiple graphs
 * @param node       Source node
 * @param num_graphs Number of available graphs
 * @return           Selected graph ID for this flow
 */
uint8_t whart_select_graph_round_robin(const whart_routing_table_t *rt,
                                        uint16_t node, uint8_t num_graphs);

/**
 * @brief Link quality weighted moving average update.
 *
 * Uses exponential moving average:
 *   new_score = alpha * instant_score + (1-alpha) * old_score
 *
 * where alpha = 0.1 to 0.3 for smoothing, instant_score based on
 * RSSI thresholding and packet success.
 *
 * Complexity: O(1)
 *
 * @param metric       Link metric to update
 * @param rssi         Latest RSSI measurement
 * @param lqi          Latest LQI measurement
 * @param packet_ok    Whether last packet was ACKed
 * @param alpha        Smoothing factor in (0, 1]
 */
void whart_update_link_metric(whart_link_metric_t *metric, int8_t rssi,
                               uint8_t lqi, bool packet_ok, double alpha);

/**
 * @brief Evaluate overall mesh reliability using reliability block diagram.
 *
 * For a path of N hops each with reliability R_i:
 *   R_path = product(R_i) for i = 1..N
 *
 * For parallel (redundant) paths:
 *   R_total = 1 - product(1 - R_path_j) for j = 1..M
 *
 * Complexity: O(N * M) for N hops and M redundant paths
 *
 * @param rt        Routing table
 * @param node      Source node
 * @param gateway   Gateway node
 * @return          End-to-end reliability [0, 1]
 */
double whart_mesh_reliability(const whart_routing_table_t *rt,
                               uint16_t node, uint16_t gateway);

/* L5: Graph route repair after node failure */
bool whart_repair_graph_route(whart_routing_table_t *rt,
                               whart_network_graph_t *graph,
                               uint16_t failed_node, uint8_t graph_id);

#endif /* WIRELESS_MESH_H */
