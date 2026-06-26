# TSN Network — Knowledge Graph

## Nine-Layer Knowledge Coverage (L1-L9)

### L1: Definitions — COMPLETE ✅

| # | Definition | C Implementation | Location |
|---|-----------|-----------------|----------|
| 1 | VLAN Tag (IEEE 802.1Q) | `tsn_vlan_tag_t` | tsn_core.h |
| 2 | gPTP Timestamp (80-bit) | `tsn_timestamp_t` | tsn_core.h |
| 3 | TSN Stream Identifier | `tsn_stream_id_t` | tsn_core.h |
| 4 | TSN Talker (source) | `tsn_talker_t` | tsn_core.h |
| 5 | TSN Listener (sink) | `tsn_listener_t` | tsn_core.h |
| 6 | TSN Frame (Ethernet+VLAN) | `tsn_frame_t` | tsn_core.h |
| 7 | Traffic Class (0-7) | `tsn_traffic_class_t` | tsn_core.h |
| 8 | Gate State (open/closed) | `tsn_gate_state_t` | tsn_core.h |
| 9 | Gate Control Entry (TAS) | `tsn_gate_control_entry_t` | tsn_core.h |
| 10 | Arrival Curve (network calculus) | `tsn_arrival_curve_t` | tsn_core.h |
| 11 | Service Curve (rate-latency) | `tsn_service_curve_t` | tsn_core.h |
| 12 | TSN Bridge Model | `tsn_bridge_t` | tsn_core.h |
| 13 | gPTP Clock Instance | `tsn_gptp_clock_t` | tsn_clock.h |
| 14 | Clock Quality Data Set | `tsn_clock_quality_t` | tsn_clock.h |
| 15 | CBS Configuration | `tsn_cbs_config_t` | tsn_scheduler.h |
| 16 | FRER Talker/Listener | `tsn_frer_talker_t`, `tsn_frer_listener_t` | tsn_redundancy.h |
| 17 | SRP Reservation | `tsn_stream_reservation_t` | tsn_stream.h |
| 18 | Network Topology (graph) | `tsn_topology_t`, `tsn_node_t`, `tsn_edge_t` | tsn_topology.h |
| 19 | gPTP Message Types | `tsn_ptp_message_type_t` | tsn_clock.h |
| 20 | Sequence Number (16-bit) | `TSN_FRER_SEQ_MASK` | tsn_redundancy.h |

### L2: Core Concepts — COMPLETE ✅

| # | Concept | Implementation | Location |
|---|---------|---------------|----------|
| 1 | Time-Aware Shaper (TAS) | GCL operations, gate queries | tsn_scheduler.c |
| 2 | Credit-Based Shaper (CBS) | Credit evolution, eligibility | tsn_scheduler.c |
| 3 | Frame Preemption (802.1Qbu) | Guard band, preemption check | tsn_scheduler.c |
| 4 | BMCA (Best Master Clock Algorithm) | Quality comparison, port state decision | tsn_clock.c |
| 5 | FRER Replication/Elimination | Individual Recovery Function | tsn_redundancy.c |
| 6 | Stream Reservation (SRP) | Talker/Listener registration | tsn_stream.c |
| 7 | Traffic Class Priority Mapping | `tsn_traffic_class_name()`, `tsn_traffic_class_latency_target()` | tsn_core.c |
| 8 | Strict Priority Queuing | Admission control | tsn_core.c |
| 9 | gPTP Two-Step Synchronization | Sync/Follow_Up processing | tsn_clock.c |
| 10 | Path Computation (bridged network) | Shortest path algorithm | tsn_topology.c |

### L3: Mathematical Structures — COMPLETE ✅

| # | Structure | Implementation | Location |
|---|-----------|---------------|----------|
| 1 | Min-Plus Convolution | `tsn_min_plus_convolution()` | tsn_core.c |
| 2 | Min-Plus Deconvolution | `tsn_min_plus_deconvolution()` | tsn_core.c |
| 3 | Horizontal Deviation | `tsn_horizontal_deviation()` | tsn_core.c |
| 4 | Credit Evolution Equation | `tsn_cbs_credit_update()` | tsn_scheduler.c |
| 5 | 16-bit Sequence Arithmetic | `tsn_frer_seq_cmp16()`, `tsn_frer_seq_distance()` | tsn_redundancy.c |
| 6 | Graph Adjacency Matrix | `topo->adjacency[][]` | tsn_topology.c |
| 7 | Rate-Latency Algebra (Nat) | Lean 4 formalization | tsn_lean.lean |
| 8 | gPTP Rate Ratio Computation | `tsn_compute_neighbor_rate_ratio()` | tsn_clock.c |

### L4: Fundamental Laws/Theorems — COMPLETE ✅

| # | Theorem | C Implementation | Lean Formalization |
|---|---------|-----------------|-------------------|
| 1 | Network Calculus Delay Bound: D_max = T + b/R | `tsn_compute_delay_bound()` | `delay_bound_nat`, `delay_bound_zero_burst` |
| 2 | Two-Way Delay: meanPathDelay = ((t4-t1)-(t3-t2))/2 | `tsn_compute_mean_path_delay()` | - |
| 3 | Pdelay: Pdelay = ((t4-t1)-(t3-t2))/2 | `tsn_compute_pdelay()` | - |
| 4 | Neighbor Rate Ratio: nrr = (t1_2-t1_1)/(t2_2-t2_1) | `tsn_compute_neighbor_rate_ratio()` | - |
| 5 | FRER Reliability: R = 1 - p^n | `tsn_frer_recovery_probability()` | - |
| 6 | Pay-Bursts-Only-Once: β_e2e = R·(t-ΣT)⁺ | `tsn_accumulate_latency()` | `rate_latency_service` |
| 7 | SRP Admission Condition (Max-Flow Min-Cut) | `tsn_path_bandwidth_feasible()` | - |
| 8 | Traffic Class Total Order | `priority_total_order` | tsn_lean.lean |
| 9 | Sequence Distance Cyclic Property | `seq_distance_cyclic` | tsn_lean.lean |

### L5: Algorithms/Methods — COMPLETE ✅

| # | Algorithm | Implementation | Complexity |
|---|-----------|---------------|-----------|
| 1 | Dijkstra Shortest Path | `tsn_shortest_path()` | O(V²) |
| 2 | Widest Path (Modified Dijkstra) | `tsn_widest_path()` | O(V²) |
| 3 | First-Fit Decreasing GCL Synthesis | `tsn_tas_schedule_single_port()` | O(N log N) |
| 4 | PI Clock Servo | `tsn_clock_servo_update()` | O(1) per update |
| 5 | BMCA Comparison | `tsn_bmca_compare()` | O(1) |
| 6 | FRER Individual Recovery | `tsn_frer_process_frame()` | O(history_len) |
| 7 | Contiguous Sequence Flush | `tsn_frer_flush_contiguous()` | O(history_len) |
| 8 | Greedy Stream Placement | `tsn_greedy_stream_placement()` | O(S·V²) |
| 9 | BFS Connectivity | `tsn_topology_is_connected()` | O(V + E) |
| 10 | Connected Components | `tsn_topology_components()` | O(V + E) |

### L6: Canonical Problems — COMPLETE ✅

| # | Problem | Example/Demo | Location |
|---|---------|-------------|----------|
| 1 | TAS GCL Schedule for Robot Cell | `demo_tas_schedule.c` | examples/ |
| 2 | gPTP Clock Sync Convergence | `demo_clock_sync.c` | examples/ |
| 3 | FRER Redundant Path Recovery | `demo_frer.c` | examples/ |
| 4 | CBS Credit Evolution & Delay Analysis | `demo_cbs.c` | examples/ |
| 5 | Multi-Hop Delay Accumulation | End-to-end latency computation | tsn_stream.c, tests/ |
| 6 | Stream Admission with Bandwidth Check | SRP end-to-end admission | tsn_stream.c |

### L7: Applications — Partial ✅ (3 applications)

| # | Application | Code Reference |
|---|-------------|---------------|
| 1 | Industrial Robot Control over TSN | `demo_tas_schedule.c` (robot cell with 3 streams), `tsn_port_scheduler_init()` |
| 2 | Automotive In-Vehicle Ethernet Backbone | `demo_cbs.c` (SR Class A/B, credit simulation, 1Gbps backbone) |
| 3 | Safety-Critical Sensor with Dual Redundancy | `demo_frer.c` (safety sensor, BER analysis, MTBF) |

### L8: Advanced Topics — Partial ✅ (2/5)

| # | Topic | Implementation |
|---|-------|---------------|
| 1 | Network Calculus Worst-Case Analysis | `tsn_compute_delay_bound()`, `tsn_min_plus_convolution()`, `tsn_min_plus_deconvolution()` |
| 2 | GCL Schedule Synthesis (NP-hard heuristic) | `tsn_tas_schedule_single_port()` with FFD heuristic |
| 3 | CBS Bounded Delay Analysis | `tsn_cbs_max_delay()` |
| 4 | FRER Reliability Analysis (MTBF) | `tsn_frer_mtbf()`, `tsn_frer_replicas_for_reliability()` |
| 5 | Multi-Hop gPTP Cascading | `demo_clock_sync.c` (3-bridge cascaded sync) |

### L9: Research Frontiers — Partial ✅ (documented)

| # | Topic | Documentation |
|---|-------|--------------|
| 1 | Formal Verification of TSN Schedules | Lean 4 formalization in `src/tsn_lean.lean` |
| 2 | 6G/TSN Convergence | Documented in `docs/gap-report.md` |
| 3 | AI-based TSN Schedule Optimization | Documented in `docs/gap-report.md` |
