/**
 * tsn_topology.h — TSN Network Topology & Path Finding
 *
 * Knowledge Coverage:
 *   L1: Node, edge, topology graph definitions
 *   L2: Spanning tree, path computation in bridged networks
 *   L3: Graph representations (adjacency list), shortest-path algorithm
 *   L4: Ford-Fulkerson max-flow theorem for bandwidth reservation
 *   L5: Dijkstra shortest path for route computation
 *   L6: Topology-wide stream placement problem
 *
 * Reference: IEEE 802.1Q-2018 §8.6 (Shortest Path Bridging)
 */

#ifndef TSN_TOPOLOGY_H
#define TSN_TOPOLOGY_H

#include "tsn_core.h"
#include "tsn_stream.h"

#define TSN_MAX_NODES 64
#define TSN_MAX_EDGES 256
#define TSN_MAX_PATH_LEN 16

/* ────────────────────────────────────────────────────────────
 * L1: Topology Data Structures
 * ──────────────────────────────────────────────────────────── */

/** TSN network node (bridge or end-station) */
typedef struct {
    uint8_t  node_id[8];          /* EUI-64 identifier */
    char     name[32];            /* Human-readable name */
    bool     is_bridge;           /* true = bridge, false = end station */
    tsn_bridge_t bridge_info;     /* Valid if is_bridge */
    uint8_t  domain_number;       /* gPTP domain */
} tsn_node_t;

/** TSN network edge (link between two nodes) */
typedef struct {
    uint8_t  edge_id[8];
    uint8_t  node_a[8];           /* Endpoint A */
    uint8_t  node_b[8];           /* Endpoint B */
    uint16_t speed_mbps;          /* Link speed */
    uint32_t propagation_delay_ns; /* Propagation delay (5 ns/m for copper) */
    uint32_t max_mtu;             /* Maximum Transmission Unit */
    double   ber;                 /* Bit Error Rate */
    bool     is_active;           /* Link up/down */
} tsn_edge_t;

/** Route/path through the network */
typedef struct {
    uint8_t  node_ids[TSN_MAX_PATH_LEN][8];  /* Ordered node IDs along path */
    uint8_t  edge_ids[TSN_MAX_PATH_LEN][8];  /* Edge IDs along path */
    uint8_t  num_hops;                        /* Number of edges (hops) */
    uint32_t total_delay_ns;                  /* Cumulative delay */
    uint64_t bottleneck_bps;                  /* Minimum link bandwidth */
    double   path_reliability;                /* Product of (1-BER)^bits */
} tsn_path_t;

/** Full TSN network topology */
typedef struct {
    tsn_node_t nodes[TSN_MAX_NODES];
    tsn_edge_t edges[TSN_MAX_EDGES];
    uint8_t    num_nodes;
    uint16_t   num_edges;
    /* Adjacency matrix for path finding [TSN_MAX_NODES][TSN_MAX_NODES] */
    int16_t    adjacency[TSN_MAX_NODES][TSN_MAX_NODES]; /* edge index or -1 */
} tsn_topology_t;

/* ────────────────────────────────────────────────────────────
 * L2: Topology Operations
 * ──────────────────────────────────────────────────────────── */

/** Initialize an empty topology. */
void tsn_topology_init(tsn_topology_t *topo);

/** Add a node to the topology. Returns node index or -1 if full. */
int tsn_topology_add_node(tsn_topology_t *topo, const tsn_node_t *node);

/** Add a bidirectional edge between two nodes. Returns edge index or -1. */
int tsn_topology_add_edge(tsn_topology_t *topo, const tsn_edge_t *edge);

/** Find a node by its EUI-64 identifier. Returns index or -1. */
int tsn_topology_find_node(const tsn_topology_t *topo,
                           const uint8_t node_id[8]);

/** Get the edge index from adjacency matrix. */
int tsn_topology_get_edge(const tsn_topology_t *topo,
                          uint8_t node_idx_a, uint8_t node_idx_b);

/** Remove a node and all its incident edges. */
void tsn_topology_remove_node(tsn_topology_t *topo, uint8_t node_idx);

/** Print topology summary to stdout. */
void tsn_topology_print(const tsn_topology_t *topo);

/* ────────────────────────────────────────────────────────────
 * L3: Graph Algorithms
 * ──────────────────────────────────────────────────────────── */

/**
 * Compute the shortest path between two nodes using Dijkstra's algorithm.
 *
 * Edge weights are based on cumulative delay (propagation + transmission
 * of a reference frame).
 *
 * Complexity: O(V²) with adjacency matrix, where V = num_nodes.
 *
 * @param topo    Network topology
 * @param src_idx Source node index
 * @param dst_idx Destination node index
 * @param path    Output: computed path
 * @return        0 on success, -1 if no path exists
 */
int tsn_shortest_path(const tsn_topology_t *topo,
                      uint8_t src_idx, uint8_t dst_idx,
                      tsn_path_t *path);

/**
 * Compute K shortest loopless paths (Yen's algorithm).
 * Useful for finding redundant paths for FRER.
 *
 * Complexity: O(K · V · (E + V log V))
 *
 * @param topo    Network topology
 * @param src_idx Source node
 * @param dst_idx Destination node
 * @param K       Number of paths to find
 * @param paths   Output: array of paths (must be pre-allocated for K entries)
 * @return        Number of paths found (may be less than K)
 */
uint8_t tsn_k_shortest_paths(const tsn_topology_t *topo,
                             uint8_t src_idx, uint8_t dst_idx,
                             uint8_t K, tsn_path_t *paths);

/**
 * Find the maximum bottleneck bandwidth path.
 * Uses a modified Dijkstra that maximizes the minimum edge weight
 * (bandwidth) rather than minimizing sum of weights.
 *
 * This is the widest-path problem, solvable via a variant of
 * Dijkstra or by computing the maximum spanning tree.
 *
 * @param topo      Topology
 * @param src_idx   Source
 * @param dst_idx   Destination
 * @param path      Output path
 * @return          0 on success, -1 if no path
 */
int tsn_widest_path(const tsn_topology_t *topo,
                    uint8_t src_idx, uint8_t dst_idx,
                    tsn_path_t *path);

/* ────────────────────────────────────────────────────────────
 * L4: Bandwidth Reservation Verification
 * ──────────────────────────────────────────────────────────── */

/**
 * Verify that a path has sufficient remaining bandwidth for a stream.
 *
 * This implements the feasibility condition from the Max-Flow
 * Min-Cut theorem (Ford & Fulkerson 1956): a flow of demand D
 * can be routed on a path P if and only if D ≤ min_{e∈P} residual(e).
 *
 * @param topo         Topology with current allocations
 * @param path         Proposed path
 * @param bandwidth_bps Required bandwidth (bps)
 * @param allocated_bps Array of per-edge allocated bandwidth (pre-alloc, num_edges)
 * @return             true if feasible
 */
bool tsn_path_bandwidth_feasible(const tsn_topology_t *topo,
                                 const tsn_path_t *path,
                                 uint64_t bandwidth_bps,
                                 const uint64_t *allocated_bps);

/**
 * Check if a stream placement is feasible on two disjoint paths for FRER.
 * Two paths are edge-disjoint if they share no common edges.
 *
 * @return true if two edge-disjoint paths with sufficient BW exist
 */
bool tsn_find_disjoint_paths(const tsn_topology_t *topo,
                             uint8_t src_idx, uint8_t dst_idx,
                             uint64_t bandwidth_bps,
                             const uint64_t *allocated_bps,
                             tsn_path_t *path_a, tsn_path_t *path_b);

/* ────────────────────────────────────────────────────────────
 * L5: Path Cost and Quality Metrics
 * ──────────────────────────────────────────────────────────── */

/**
 * Compute total end-to-end delay of a path.
 * Sum of: per-hop propagation delay + per-hop transmission delay
 * (for reference frame) + per-bridge forwarding delay.
 */
uint32_t tsn_path_total_delay(const tsn_topology_t *topo,
                              const tsn_path_t *path,
                              uint16_t reference_frame_size);

/**
 * Compute path reliability as the product of per-edge (1 - BER)^bits.
 */
double tsn_path_reliability(const tsn_topology_t *topo,
                            const tsn_path_t *path,
                            uint16_t frame_size_bits);

/**
 * Find the maximum number of streams of a given bandwidth that can fit
 * on the bottleneck link of the path.
 */
uint32_t tsn_path_max_streams(const tsn_topology_t *topo,
                              const tsn_path_t *path,
                              uint64_t stream_bandwidth_bps,
                              const uint64_t *allocated_bps);

/* ────────────────────────────────────────────────────────────
 * L6: Topology-wide Stream Placement
 * ──────────────────────────────────────────────────────────── */

/**
 * Greedy stream placement: place streams one by one on shortest paths.
 * This is a heuristic for the NP-hard "Unsplittable Flow Problem."
 *
 * For each stream:
 *   1. Compute shortest path
 *   2. Check bandwidth feasibility
 *   3. If feasible, reserve bandwidth and record placement
 *   4. If not feasible, try K-shortest paths
 *
 * @param topo        Topology
 * @param streams     Array of stream reservations to place
 * @param num_streams Number of streams
 * @param allocated_bps In/Out: per-edge allocated bandwidth
 * @param output_paths Output: chosen path per stream
 * @return            Number of successfully placed streams
 */
uint16_t tsn_greedy_stream_placement(tsn_topology_t *topo,
                                     tsn_stream_reservation_t *streams,
                                     uint16_t num_streams,
                                     uint64_t *allocated_bps,
                                     tsn_path_t *output_paths);

/**
 * Compute the network utilization (percentage of bottleneck link).
 */
double tsn_topology_utilization(const tsn_topology_t *topo,
                                const uint64_t *allocated_bps);

/**
 * Check if the topology is fully connected.
 * Uses BFS from node 0; returns true if all nodes reachable.
 */
bool tsn_topology_is_connected(const tsn_topology_t *topo);

/**
 * Count the number of connected components in the topology.
 */
uint8_t tsn_topology_components(const tsn_topology_t *topo);

#endif /* TSN_TOPOLOGY_H */
