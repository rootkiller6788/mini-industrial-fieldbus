#ifndef IE_TOPOLOGY_H
#define IE_TOPOLOGY_H
#include <stdint.h>
#include <stddef.h>
#include "ie_frame.h"

typedef enum { IE_TOPO_LINE=0, IE_TOPO_RING=1, IE_TOPO_STAR=2, IE_TOPO_TREE=3, IE_TOPO_MESH=4, IE_TOPO_DUAL_RING=5 } ie_topology_type_t;

typedef struct {
    int node_id; ie_mac_addr_t mac; char name[32]; int num_ports;
    ie_port_status_t ports[8]; int is_root; int is_redundancy_mgr; int is_prp_supervisor;
} ie_network_node_t;

typedef struct {
    int link_id, node_a, port_a, node_b, port_b; int link_up;
    double length_m, delay_ns; const char *medium;
} ie_network_link_t;

typedef struct {
    ie_topology_type_t type; ie_network_node_t nodes[64]; int num_nodes;
    ie_network_link_t links[128]; int num_links;
    double adjacency[64][64]; /**< Precomputed adjacency matrix for path finding */
} ie_network_t;

typedef enum { RSTP_PORT_ROOT=0, RSTP_PORT_DESIGNATED=1, RSTP_PORT_ALTERNATE=2, RSTP_PORT_BACKUP=3, RSTP_PORT_DISABLED=4 } rstp_port_role_t;
typedef enum { RSTP_STATE_DISCARDING=0, RSTP_STATE_LEARNING=1, RSTP_STATE_FORWARDING=2 } rstp_port_state_t;
typedef struct { uint16_t bridge_priority; uint64_t bridge_id; int root_path_cost; int max_age, hello_time, forward_delay; } rstp_bridge_config_t;
typedef struct { rstp_port_role_t role; rstp_port_state_t state; int port_priority, path_cost; int edge_port, p2p_mac; } rstp_port_config_t;
typedef struct { rstp_bridge_config_t bridge; rstp_port_config_t ports[8]; int num_ports; } rstp_bridge_t;

typedef enum { MRP_MANAGER_IDLE=0, MRP_MANAGER_TESTING=1, MRP_MANAGER_OPEN=2, MRP_MANAGER_CLOSING=3 } mrp_manager_state_t;
typedef struct {
    int mrm_node_index, ring_port_1, ring_port_2, domain_id;
    int test_interval_ms, test_monitor_count, reconfiguration_time_ms;
    mrp_manager_state_t mrm_state;
} mrp_config_t;

typedef struct { ie_mac_addr_t node_mac; uint16_t sequence_num; int lan_a_active, lan_b_active; uint32_t dup_discard; } prp_node_t;
typedef struct { uint16_t sequence_number; uint8_t lan_id; uint16_t lsdu_size; } prp_rct_t;

/** HSR (High-availability Seamless Redundancy) node.
 *  HSR is similar to PRP but operates on a single ring (vs PRP's dual LANs).
 *  Frames are duplicated in both ring directions; first copy wins. */
typedef struct {
    ie_mac_addr_t node_mac;
    uint16_t      sequence_num;
    uint32_t      dup_discard;
    int           ring_a_active, ring_b_active;
} hsr_node_t;

/** Network reliability metrics. */
typedef struct {
    double mtbf_hours;           /**< Mean Time Between Failures */
    double mttr_hours;           /**< Mean Time To Repair */
    double availability;         /**< MTBF / (MTBF + MTTR) */
    int    redundancy_level;     /**< 0=none, 1=ring, 2=dual_ring, 3=mesh */
    double max_outage_minutes;   /**< Maximum single-fault outage duration */
} ie_reliability_metrics_t;

/* ---- Network Topology API ---- */
void   ie_network_init(ie_network_t *net, ie_topology_type_t type);
int    ie_network_add_node(ie_network_t *net, const ie_mac_addr_t *mac, const char *name, int num_ports);
int    ie_network_add_link(ie_network_t *net, int node_a, int port_a, int node_b, int port_b, double length_m);
int    ie_shortest_path(const ie_network_t *net, int src, int dst, int *path, int max_hops);
double ie_path_latency_ns(const ie_network_t *net, const int *path, int path_len, size_t frame_len, double line_rate_bps);

/** Build the adjacency matrix from the link list.
 *  Fills net->adjacency[i][j] with link delay (ns) or INFINITY if no link.
 *  Must be called after all nodes/links are added. */
void ie_network_build_adjacency(ie_network_t *net);

/** Check if the network is connected (every node reachable from every other).
 *  Uses DFS from node 0. Returns 1 if connected, 0 if partitioned. */
int ie_network_is_connected(const ie_network_t *net);

/** Compute network diameter: longest shortest path between any two nodes.
 *  Diameter determines worst-case latency and convergence time.
 *  Returns diameter in number of hops, or -1 if disconnected. */
int ie_network_diameter(const ie_network_t *net);

/** Compute network reliability metrics based on topology and link MTBF.
 *  Ring: tolerates 1 failure, Mesh: tolerates multiple failures.
 *  @param net       Network topology
 *  @param link_mtbf_hours  MTBF per link in hours
 *  @return Reliability metrics struct
 */
ie_reliability_metrics_t ie_network_reliability(const ie_network_t *net, double link_mtbf_hours);

/* ---- RSTP ---- */
int    rstp_legacy_path_cost(int speed_mbps);
int    rstp_modern_path_cost(int speed_mbps);
int    rstp_elect_root(const ie_network_t *net, rstp_bridge_t *bridges);
double rstp_convergence_time_ms(const rstp_bridge_config_t *bridge, int direct_fail);

/** Compute the spanning tree using RSTP port roles.
 *  Identifies which ports should be forwarding and which blocked.
 *  Returns the number of forwarding ports, or -1 on error. */
int rstp_compute_forwarding_ports(const ie_network_t *net, rstp_bridge_t *bridges);

/* ---- MRP ---- */
int    mrp_init(mrp_config_t *mrp, ie_network_t *net, int mrm_node);
int    mrp_check_ring_integrity(mrp_config_t *mrp, const ie_network_t *net);
double mrp_reconfig_time_ms(const mrp_config_t *mrp, const ie_network_t *net, int link_idx);
int    mrp_max_ring_nodes(double cable_length_m, int test_interval_ms, double line_rate_bps);

/** Compute the MRP ring round-trip delay for a test frame.
 *  Used to verify that the test_interval exceeds the worst-case RTT.
 *  @return Round-trip delay in milliseconds */
double mrp_test_frame_rtt_ms(const ie_network_t *net, const mrp_config_t *mrp);

/* ---- PRP/HSR ---- */
void   prp_node_init(prp_node_t *node, const ie_mac_addr_t *mac);
int    prp_send_duplicate(prp_node_t *node, ie_frame_t *frame);
int    prp_is_duplicate(prp_node_t *node, const prp_rct_t *rct, const ie_mac_addr_t *src);
double prp_availability(double single_lan_availability);

void   hsr_node_init(hsr_node_t *node, const ie_mac_addr_t *mac);
int    hsr_send_ring_duplicate(hsr_node_t *node, ie_frame_t *frame, int direction);
double hsr_availability(double single_ring_availability);

#endif
