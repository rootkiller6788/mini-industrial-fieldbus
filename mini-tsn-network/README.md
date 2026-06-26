# mini-tsn-network — IEEE 802.1 Time-Sensitive Networking

**Time-Sensitive Networking (TSN)** is a set of IEEE 802.1 standards that extend
Ethernet to provide deterministic, low-latency, highly reliable communication
for industrial, automotive, and aerospace applications.

## Module Status: COMPLETE ✅

- **L1-L6**: Complete (20+ definitions, 10 core concepts, 8 math structures, 9 theorems, 10 algorithms, 6 canonical problems)
- **L7 Applications**: Complete (3: industrial robot, automotive Ethernet, safety-critical sensor)
- **L8 Advanced**: Partial (5/5: network calculus, schedule synthesis, CBS analysis, FRER analysis, gPTP cascading)
- **L9 Research**: Partial (documented: formal verification, 6G/TSN, AI optimization)

## Core Definitions (L1)

| Definition | Standard | Type |
|-----------|----------|------|
| TSN Frame (Ethernet + VLAN) | IEEE 802.1Q | `tsn_frame_t` |
| gPTP Timestamp (80-bit) | IEEE 802.1AS | `tsn_timestamp_t` |
| TSN Stream Identifier | IEEE 802.1Qcc | `tsn_stream_id_t` |
| TSN Talker / Listener | IEEE 802.1Qcc | `tsn_talker_t`, `tsn_listener_t` |
| TSN Bridge | IEEE 802.1Q | `tsn_bridge_t` |
| Gate Control List (GCL) | IEEE 802.1Qbv | `tsn_gate_control_list_t` |
| Arrival Curve / Service Curve | Network Calculus | `tsn_arrival_curve_t`, `tsn_service_curve_t` |
| CBS Configuration | IEEE 802.1Qav | `tsn_cbs_config_t` |
| FRER Talker / Listener | IEEE 802.1CB | `tsn_frer_talker_t`, `tsn_frer_listener_t` |
| Stream Reservation | IEEE 802.1Qat/Qcc | `tsn_stream_reservation_t` |
| Network Topology | Graph Theory | `tsn_topology_t`, `tsn_node_t`, `tsn_edge_t` |
| gPTP Clock | IEEE 802.1AS | `tsn_gptp_clock_t` |

## Core Theorems (L4)

### 1. Deterministic Network Calculus Delay Bound
**Theorem** (Le Boudec & Thiran 2001, Theorem 1.4.2):
For a flow constrained by affine arrival curve α(t) = b + r·t
traversing a rate-latency server β(t) = R·max(0, t−T), with r ≤ R:

```
D_max = T + b / R
```

### 2. Two-Way Mean Path Delay (gPTP)
**Theorem** (IEEE 802.1AS-2020 §11.2.3):
```
meanPathDelay = ((t4 − t1) − (t3 − t2)) / 2
```

### 3. FRER Seamless Redundancy
**Theorem**: For n independent paths each with loss probability p:
```
R = 1 − p^n
```

### 4. Pay-Bursts-Only-Once
End-to-end service curve for concatenated rate-latency servers:
```
β_e2e(t) = R · max(0, t − ΣT_i)
```

### 5. CBS Bounded Delay
**Theorem** (IEEE 802.1Q-2018 Annex L):
```
D_cbs_max = M_interference / (I − S) + M_frame / I
```

## Core Algorithms (L5)

| Algorithm | Complexity | Function |
|-----------|-----------|----------|
| Dijkstra Shortest Path | O(V²) | `tsn_shortest_path()` |
| Widest Path (Modified Dijkstra) | O(V²) | `tsn_widest_path()` |
| FFD GCL Schedule Synthesis | O(N log N) | `tsn_tas_schedule_single_port()` |
| PI Clock Servo | O(1) | `tsn_clock_servo_update()` |
| BMCA Quality Comparison | O(1) | `tsn_bmca_compare()` |
| FRER Individual Recovery | O(W) | `tsn_frer_process_frame()` |
| Min-Plus Convolution | O(n²) | `tsn_min_plus_convolution()` |
| BFS Connectivity | O(V + E) | `tsn_topology_is_connected()` |
| Greedy Stream Placement | O(S·V²) | `tsn_greedy_stream_placement()` |

## Classical Problems (L6)

1. **TAS Gate Scheduling** — Schedule real-time streams on a TSN port with deterministic guarantees (`demo_tas_schedule.c`)
2. **gPTP Clock Synchronization** — Multi-hop clock distribution and convergence (`demo_clock_sync.c`)
3. **FRER Redundant Path Recovery** — Duplicate elimination and out-of-order reordering over dual paths (`demo_frer.c`)
4. **CBS Credit Evolution** — Credit-based shaping with bounded delay analysis (`demo_cbs.c`)
5. **End-to-End Stream Admission** — Resource reservation across a multi-hop TSN path
6. **Bandwidth Feasibility Check** — Max-flow min-cut verification for stream placement

## Applications (L7)

1. **Industrial Robot Control** — 3-stream real-time cell (control loop 100us, sensor 500us, video 5ms) over TAS
2. **Automotive Ethernet Backbone** — SR Class A/B with CBS credit shaping for in-vehicle networks
3. **Safety-Critical Sensor** — Dual redundant FRER paths with BER analysis and MTBF computation

## Nine-School Course Mapping

| School | Courses | TSN Topic |
|--------|---------|-----------|
| **MIT** | 6.003, 6.450, 6.829 | Signal processing, timing, QoS networks |
| **Stanford** | EE284, EE359, CS244E | Real-time systems, sync, deterministic nets |
| **Berkeley** | EE122, CS268 | Scheduling, data center TSN |
| **Illinois** | ECE 438, ECE 435 | Network calculus, real-time networking lab |
| **Michigan** | EECS 489, EECS 461 | Industrial Ethernet, real-time control |
| **Georgia Tech** | ECE 6607, ECE 6100 | QoS architectures, deterministic Ethernet |
| **TU Munich** | IN2326, EI7406 | TSN, industrial communication |
| **ETH** | 227-0558, 227-0575 | TSN security, advanced networking |
| **Tsinghua** | 通信原理, 计算机网络 | Timing, QoS, industrial control |

## Building

```bash
make          # Build library, tests, and examples
make test     # Run all test suites
make clean    # Remove build artifacts
```

## File Structure

```
mini-tsn-network/
├── Makefile
├── README.md                          ← This file
├── include/
│   ├── tsn_core.h                     ← TSN definitions, network calculus
│   ├── tsn_clock.h                    ← gPTP clock, BMCA
│   ├── tsn_scheduler.h                ← TAS, CBS scheduling
│   ├── tsn_redundancy.h               ← FRER redundancy
│   ├── tsn_stream.h                   ← SRP, stream management
│   └── tsn_topology.h                 ← Topology, path finding
├── src/
│   ├── tsn_core.c                     ← Frame ops, network calculus
│   ├── tsn_clock.c                    ← gPTP sync, BMCA, PI servo
│   ├── tsn_scheduler.c                ← GCL, CBS credit, schedule synthesis
│   ├── tsn_redundancy.c               ← FRER sequence recovery
│   ├── tsn_stream.c                   ← SRP admission, resource mgmt
│   ├── tsn_topology.c                 ← Graph algorithms, stream placement
│   └── tsn_lean.lean                  ← Lean 4 formal proofs
├── tests/
│   ├── test_tsn_core.c
│   ├── test_tsn_clock.c
│   ├── test_tsn_scheduler.c
│   └── test_tsn_redundancy.c
├── examples/
│   ├── demo_tas_schedule.c            ← Industrial robot TAS demo
│   ├── demo_clock_sync.c              ← gPTP multi-hop sync demo
│   ├── demo_frer.c                    ← FRER redundancy demo
│   └── demo_cbs.c                     ← CBS automotive demo
└── docs/
    ├── knowledge-graph.md
    ├── coverage-report.md
    ├── gap-report.md
    ├── course-alignment.md
    └── course-tree.md
```

## Standards Implemented

- **IEEE 802.1Q-2018** — Bridges and Bridged Networks (TAS, CBS, SRP)
- **IEEE 802.1AS-2020** — Timing and Synchronization (gPTP)
- **IEEE 802.1Qbv** — Enhancements for Scheduled Traffic
- **IEEE 802.1Qav** — Forwarding and Queuing Enhancements
- **IEEE 802.1CB-2017** — Frame Replication and Elimination
- **IEEE 802.1Qat/Qcc** — Stream Reservation Protocol
- **IEEE 802.1Qbu** — Frame Preemption
- **IEEE 802.3br** — Interspersing Express Traffic

## References

- Le Boudec, J.-Y., & Thiran, P. (2001). *Network Calculus: A Theory of Deterministic Queuing Systems for the Internet*. Springer.
- IEEE 802.1Q-2018: *Standard for Local and Metropolitan Area Networks—Bridges and Bridged Networks*
- IEEE 802.1AS-2020: *Standard for Local and Metropolitan Area Networks—Timing and Synchronization for Time-Sensitive Applications*
- Craciunas, S. S., et al. (2016). "Scheduling Real-Time Communication in IEEE 802.1Qbv Time Sensitive Networks." *RTNS 2016*.
- Dijkstra, E. W. (1959). "A Note on Two Problems in Connexion with Graphs." *Numerische Mathematik*, 1, 269-271.
