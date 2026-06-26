/**
 * @file wireless_mesh.c
 * @brief WirelessHART Mesh Routing Implementation - L5, L6, L8
 *
 * Implements mesh routing algorithms:
 *   - Dijkstra shortest path
 *   - Graph route construction
 *   - Source route construction
 *   - Network graph building
 *   - Disjoint path counting
 *   - Duocast partner selection
 *   - Multi-graph load balancing
 *   - Link quality tracking
 *   - Mesh reliability evaluation
 *
 * L5: Dijkstra algorithm, graph/route construction
 * L6: Network topology management, path redundancy
 * L8: Duocast, multi-graph, adaptive link metrics
 */

#include "wireless_mesh.h"
#include <string.h>
#include <math.h>
#include <float.h>

/* ============================================================
 * L5: Routing Table Initialization
 * ============================================================ */

void whart_routing_init(whart_routing_table_t *rt, uint16_t local_nickname,
                         uint16_t gateway_nickname) {
    if (!rt) return;

    memset(rt, 0, sizeof(whart_routing_table_t));
    rt->local_nickname = local_nickname;
    rt->gateway_nickname = gateway_nickname;
}

/* ============================================================
 * L5: Dijkstra Shortest Path Algorithm
 * ============================================================ */

void whart_dijkstra(const whart_network_graph_t *graph, uint16_t source,
                     double *dist, int32_t *prev) {
    if (!graph || !dist || !prev) return;

    uint16_t num_nodes = graph->num_nodes;
    if (num_nodes == 0 || source >= num_nodes) return;

    bool visited[WHART_MAX_NEIGHBORS] = {false};
    uint16_t i;

    /* Initialize distances */
    for (i = 0; i < num_nodes; i++) {
        dist[i] = DBL_MAX;
        prev[i] = -1;
        visited[i] = false;
    }
    dist[source] = 0.0;

    uint16_t nodes_visited = 0;
    while (nodes_visited < num_nodes) {
        /* Find unvisited node with minimum distance */
        double min_dist = DBL_MAX;
        uint16_t u = num_nodes;  /* Invalid index */

        for (i = 0; i < num_nodes; i++) {
            if (!visited[i] && dist[i] < min_dist) {
                min_dist = dist[i];
                u = i;
            }
        }

        if (u == num_nodes) break;  /* No reachable nodes remain */

        visited[u] = true;
        nodes_visited++;

        /* Relax edges from u */
        uint16_t v;
        for (v = 0; v < num_nodes; v++) {
            if (!visited[v] && graph->has_edge[u][v]) {
                double alt = dist[u] + graph->adjacency[u][v];
                if (alt < dist[v]) {
                    dist[v] = alt;
                    prev[v] = (int32_t)u;
                }
            }
        }
    }
}

/* ============================================================
 * L5: Graph Route Construction
 * ============================================================ */

uint8_t whart_build_graph_route(whart_routing_table_t *rt,
                                 const whart_network_graph_t *graph,
                                 uint8_t graph_id) {
    if (!rt || !graph || graph_id >= WHART_MAX_GRAPHS) return 0;

    uint16_t num_nodes = graph->num_nodes;
    if (num_nodes < 2) return 0;

    /* Find gateway index in graph nodes */
    uint16_t gateway_idx = num_nodes;
    uint16_t i;
    for (i = 0; i < num_nodes; i++) {
        if (graph->nodes[i] == rt->gateway_nickname) {
            gateway_idx = i;
            break;
        }
    }
    if (gateway_idx >= num_nodes) return 0;

    /* Run Dijkstra from gateway to all nodes */
    double dist[WHART_MAX_NEIGHBORS];
    int32_t prev[WHART_MAX_NEIGHBORS];
    whart_dijkstra(graph, gateway_idx, dist, prev);

    /* Build parent-child relationships */
    whart_graph_route_t *gr = &rt->graphs[graph_id];
    gr->graph_id = graph_id;
    gr->gateway_nickname = rt->gateway_nickname;
    gr->parent_nickname = 0xFFFF;
    gr->num_children = 0;
    gr->is_connected = true;

    uint8_t connected = 1;  /* Gateway is always connected to itself */

    for (i = 0; i < num_nodes; i++) {
        if (i == gateway_idx) continue;
        if (dist[i] < DBL_MAX) {
            connected++;
            /* This node's parent is prev[i] */
            uint16_t parent_idx = (uint16_t)prev[i];
            if (parent_idx < num_nodes) {
                /* Add this node as a child of its parent */
                if (graph->nodes[parent_idx] == rt->gateway_nickname) {
                    if (gr->num_children < WHART_MAX_NEIGHBORS) {
                        gr->children[gr->num_children++] = graph->nodes[i];
                    }
                }
                /* Add route entry */
                if (rt->num_entries < sizeof(rt->entries) / sizeof(rt->entries[0])) {
                    whart_route_entry_t *entry = &rt->entries[rt->num_entries++];
                    entry->destination = graph->nodes[i];
                    entry->next_hop = graph->nodes[parent_idx];
                    entry->graph_id = graph_id;
                    entry->hop_count = 0;  /* Will be computed by path traversal */
                    entry->route_type = 0;  /* Graph route */
                    entry->last_updated_s = 0;
                }
            }
        }
    }

    gr->hop_count = 0;  /* Gateway has hop count 0 */
    rt->num_graphs++;
    return connected;
}

/* ============================================================
 * L5: Source Route Construction
 * ============================================================ */

int32_t whart_build_source_route(whart_routing_table_t *rt,
                                  const whart_network_graph_t *graph,
                                  uint16_t src, uint16_t dst) {
    if (!rt || !graph) return -1;

    uint16_t num_nodes = graph->num_nodes;
    if (num_nodes < 2) return -1;

    /* Find source and destination indices */
    uint16_t src_idx = num_nodes, dst_idx = num_nodes;
    uint16_t i;
    for (i = 0; i < num_nodes; i++) {
        if (graph->nodes[i] == src) src_idx = i;
        if (graph->nodes[i] == dst) dst_idx = i;
    }
    if (src_idx >= num_nodes || dst_idx >= num_nodes) return -1;

    /* Run Dijkstra from source */
    double dist[WHART_MAX_NEIGHBORS];
    int32_t prev[WHART_MAX_NEIGHBORS];
    whart_dijkstra(graph, src_idx, dist, prev);

    if (dist[dst_idx] >= DBL_MAX) return -1;  /* No path */

    /* Reconstruct path */
    uint16_t path[WHART_MAX_PATH_LEN];
    uint8_t path_len = 0;
    int32_t current = (int32_t)dst_idx;

    while (current >= 0 && path_len < WHART_MAX_PATH_LEN) {
        path[path_len++] = graph->nodes[current];
        current = prev[current];
    }

    /* Reverse path (src -> dst order) and store */
    if (rt->num_source_routes < WHART_MAX_ROUTES) {
        whart_source_route_t *sr = &rt->source_routes[rt->num_source_routes];
        sr->route_id = (uint8_t)rt->num_source_routes;
        sr->num_hops = path_len;
        sr->is_valid = true;

        uint8_t j;
        for (j = 0; j < path_len && j < WHART_MAX_PATH_LEN; j++) {
            sr->hops[j] = path[path_len - 1 - j];
        }

        rt->num_source_routes++;
        return (int32_t)sr->route_id;
    }
    return -1;
}

/* ============================================================
 * L6: Next Hop Selection
 * ============================================================ */

bool whart_select_next_hop(const whart_routing_table_t *rt, uint16_t dst,
                            uint8_t graph_id, uint16_t *next_hop) {
    if (!rt || !next_hop) return false;

    /* Check source routes first */
    uint8_t i;
    for (i = 0; i < rt->num_source_routes; i++) {
        if (rt->source_routes[i].is_valid) {
            /* Find our position in the path */
            uint8_t j;
            for (j = 0; j < rt->source_routes[i].num_hops - 1; j++) {
                if (rt->source_routes[i].hops[j] == rt->local_nickname) {
                    *next_hop = rt->source_routes[i].hops[j + 1];
                    return true;
                }
            }
        }
    }

    /* Check graph routes */
    for (i = 0; i < rt->num_entries; i++) {
        if (rt->entries[i].destination == dst &&
            (graph_id == 0xFF || rt->entries[i].graph_id == graph_id)) {
            *next_hop = rt->entries[i].next_hop;
            return true;
        }
    }

    /* Check direct neighbor */
    /* Would require access to neighbor table, not available here */
    return false;
}

/* ============================================================
 * L6: Network Graph Building
 * ============================================================ */

void whart_build_network_graph(const whart_device_t *dev,
                                whart_network_graph_t *graph) {
    if (!dev || !graph) return;

    memset(graph, 0, sizeof(whart_network_graph_t));
    graph->num_nodes = dev->num_neighbors + 1;  /* +1 for self */

    /* Node 0 = this device */
    graph->nodes[0] = dev->nickname;

    /* Add neighbor nodes */
    uint8_t i;
    for (i = 0; i < dev->num_neighbors && i < WHART_MAX_NEIGHBORS - 1; i++) {
        graph->nodes[i + 1] = dev->neighbors[i].nickname;

        /* Edge from self to neighbor: cost based on link quality */
        double link_cost = 100.0 / (double)(dev->neighbors[i].link_quality + 1);
        graph->adjacency[0][i + 1] = link_cost;
        graph->adjacency[i + 1][0] = link_cost;  /* Symmetric */
        graph->has_edge[0][i + 1] = true;
        graph->has_edge[i + 1][0] = true;
    }

    /* Neighbor-to-neighbor edges (simplified: assume full connectivity
     * among devices that share the same time source) */
    for (i = 1; i < graph->num_nodes; i++) {
        uint8_t j;
        for (j = i + 1; j < graph->num_nodes; j++) {
            /* Assume mesh connectivity if both have good link to self */
            if (dev->neighbors[i-1].link_quality > 100 &&
                dev->neighbors[j-1].link_quality > 100) {
                double cost = (100.0 / (double)(dev->neighbors[i-1].link_quality + 1)
                             + 100.0 / (double)(dev->neighbors[j-1].link_quality + 1));
                graph->adjacency[i][j] = cost;
                graph->adjacency[j][i] = cost;
                graph->has_edge[i][j] = true;
                graph->has_edge[j][i] = true;
            }
        }
    }
}

/* ============================================================
 * L6: Disjoint Path Counting
 * ============================================================ */

uint8_t whart_count_disjoint_paths(const whart_network_graph_t *graph,
                                    uint16_t node, uint16_t gateway) {
    if (!graph) return 0;

    /* Find indices */
    uint16_t node_idx = graph->num_nodes, gw_idx = graph->num_nodes;
    uint16_t i;
    for (i = 0; i < graph->num_nodes; i++) {
        if (graph->nodes[i] == node) node_idx = i;
        if (graph->nodes[i] == gateway) gw_idx = i;
    }
    if (node_idx >= graph->num_nodes || gw_idx >= graph->num_nodes) return 0;

    /* Greedy disjoint path counting: repeatedly find shortest path,
     * remove intermediate nodes, count paths */
    uint8_t num_paths = 0;
    double dist[WHART_MAX_NEIGHBORS];
    int32_t prev[WHART_MAX_NEIGHBORS];
    bool removed[WHART_MAX_NEIGHBORS] = {false};

    while (num_paths < 4) {
        whart_dijkstra(graph, node_idx, dist, prev);
        if (dist[gw_idx] >= DBL_MAX) break;

        /* Reconstruct path and remove intermediate nodes */
        int32_t current = prev[gw_idx];
        while (current >= 0 && (uint16_t)current != node_idx) {
            if ((uint16_t)current != gw_idx) {
                removed[current] = true;
            }
            current = prev[current];
        }
        num_paths++;

        /* Check if too many nodes removed */
        uint16_t removed_count = 0;
        for (i = 0; i < graph->num_nodes; i++) {
            if (removed[i]) removed_count++;
        }
        if (removed_count >= graph->num_nodes - 2) break;
    }

    return num_paths;
}

/* ============================================================
 * L8: Duocast Partner Selection
 * ============================================================ */

bool whart_find_duocast_partner(const whart_network_graph_t *graph,
                                 uint16_t node, uint16_t primary_parent,
                                 uint16_t *secondary) {
    if (!graph || !secondary) return false;

    uint16_t node_idx = graph->num_nodes;
    uint16_t primary_idx = graph->num_nodes;
    uint16_t i;

    for (i = 0; i < graph->num_nodes; i++) {
        if (graph->nodes[i] == node) node_idx = i;
        if (graph->nodes[i] == primary_parent) primary_idx = i;
    }
    if (node_idx >= graph->num_nodes || primary_idx >= graph->num_nodes) return false;

    /* Find best alternative parent: lowest cost neighbor that is not primary */
    double best_cost = DBL_MAX;
    uint16_t best_idx = graph->num_nodes;

    for (i = 0; i < graph->num_nodes; i++) {
        if (i == primary_idx || i == node_idx) continue;
        if (graph->has_edge[node_idx][i]) {
            if (graph->adjacency[node_idx][i] < best_cost) {
                best_cost = graph->adjacency[node_idx][i];
                best_idx = i;
            }
        }
    }

    if (best_idx < graph->num_nodes) {
        *secondary = graph->nodes[best_idx];
        return true;
    }
    return false;
}

/* ============================================================
 * L8: Multi-Graph Load Balancing
 * ============================================================ */

uint8_t whart_select_graph_round_robin(const whart_routing_table_t *rt,
                                        uint16_t node, uint8_t num_graphs) {
    if (!rt || num_graphs == 0) return 0;

    /* Simple round-robin based on node nickname */
    /* In production, this would track per-graph load metrics */
    uint8_t selected = (uint8_t)(node % num_graphs);
    if (selected >= WHART_MAX_GRAPHS) selected = 0;
    return selected;
}

/* ============================================================
 * L8: Link Quality Metric Update
 * ============================================================ */

void whart_update_link_metric(whart_link_metric_t *metric, int8_t rssi,
                               uint8_t lqi, bool packet_ok, double alpha) {
    if (!metric) return;

    metric->packets_sent++;
    if (packet_ok) {
        metric->packets_acked++;
    }

    /* Update PER with exponential moving average */
    double instant_per = packet_ok ? 0.0 : 1.0;
    if (metric->packets_sent == 1) {
        metric->packet_error_rate = instant_per;
    } else {
        metric->packet_error_rate = alpha * instant_per
            + (1.0 - alpha) * metric->packet_error_rate;
    }

    /* Update RSSI moving average */
    if (metric->avg_rssi == 0) {
        metric->avg_rssi = rssi;
    } else {
        double new_rssi = alpha * (double)rssi + (1.0 - alpha) * (double)metric->avg_rssi;
        metric->avg_rssi = (int8_t)round(new_rssi);
    }

    /* Update LQI */
    metric->avg_lqi = lqi;

    /* Composite link score: weighted combination */
    double rssi_norm = (double)(metric->avg_rssi + 85) / 45.0;  /* -85->0, -40->1 */
    if (rssi_norm < 0.0) rssi_norm = 0.0;
    if (rssi_norm > 1.0) rssi_norm = 1.0;

    double lqi_norm = (double)lqi / 255.0;
    double per_score = 1.0 - metric->packet_error_rate;
    if (per_score < 0.0) per_score = 0.0;

    /* Weights by importance: RSSI 30%, LQI 30%, PER 40% */
    metric->link_score = 0.3 * rssi_norm + 0.3 * lqi_norm + 0.4 * per_score;
}

/* ============================================================
 * L8: Mesh Reliability Evaluation
 * ============================================================ */

double whart_mesh_reliability(const whart_routing_table_t *rt,
                               uint16_t node, uint16_t gateway) {
    if (!rt) return 0.0;
    (void)gateway;

    /**
     * Serial path reliability: R_path = prod(R_hop_i)
     * For redundant paths: R_total = 1 - prod(1 - R_path_j)
     */

    /* Find all paths from node to gateway via route table */
    double path_reliabilities[WHART_MAX_ROUTES] = {0.0};
    uint8_t num_paths = 0;
    uint8_t i;

    /* Collect graph route paths */
    for (i = 0; i < rt->num_entries; i++) {
        if (rt->entries[i].destination == node) {
            /* Assume each hop has 0.99 reliability */
            double hop_reliability = 0.99;
            double path_rel = pow(hop_reliability, (double)(rt->entries[i].hop_count + 1));
            if (num_paths < WHART_MAX_ROUTES) {
                path_reliabilities[num_paths++] = path_rel;
            }
        }
    }

    /* If no paths found, return 0 */
    if (num_paths == 0) return 0.0;

    /* Series-parallel reliability computation */
    double unreliability_product = 1.0;
    for (i = 0; i < num_paths; i++) {
        unreliability_product *= (1.0 - path_reliabilities[i]);
    }

    return 1.0 - unreliability_product;
}

/* ============================================================
 * L5: Graph Route Repair
 * ============================================================ */

bool whart_repair_graph_route(whart_routing_table_t *rt,
                               whart_network_graph_t *graph,
                               uint16_t failed_node, uint8_t graph_id) {
    if (!rt || !graph || graph_id >= WHART_MAX_GRAPHS) return false;

    /* Remove failed node from graph by disabling its edges */
    uint16_t failed_idx = graph->num_nodes;
    uint16_t i;
    for (i = 0; i < graph->num_nodes; i++) {
        if (graph->nodes[i] == failed_node) {
            failed_idx = i;
            break;
        }
    }

    if (failed_idx >= graph->num_nodes) return true;  /* Not in graph */

    /* Disable all edges to/from failed node */
    for (i = 0; i < graph->num_nodes; i++) {
        graph->has_edge[failed_idx][i] = false;
        graph->has_edge[i][failed_idx] = false;
    }

    /* Rebuild graph route excluding failed node */
    uint8_t connected = whart_build_graph_route(rt, graph, graph_id);
    return connected > 0;
}
