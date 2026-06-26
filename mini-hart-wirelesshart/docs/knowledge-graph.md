# HART/WirelessHART Knowledge Graph — Nine-Level Coverage

## L1: Definitions (Complete)
| #  | Definition                  | C Type                  | File              |
|----|-----------------------------|-------------------------|-------------------|
| 1  | HART Frame Structure        | `hart_frame_t`          | hart_core.h       |
| 2  | Short/Long Address          | `hart_short_addr_t`     | hart_core.h       |
| 3  | Unique Device Identifier    | `hart_unique_id_t`      | hart_core.h       |
| 4  | Device Variable             | `hart_device_variable_t`| hart_core.h       |
| 5  | HART Device Descriptor      | `hart_device_t`         | hart_core.h       |
| 6  | Command Descriptor          | `hart_command_descriptor_t`| hart_core.h    |
| 7  | FSK Parameters              | `hart_fsk_params_t`     | hart_fsk.h        |
| 8  | Device Status               | `hart_device_status_t`  | hart_core.h       |
| 9  | Loop Current (4-20mA)       | `hart_loop_current_t`   | hart_core.h       |
| 10 | WirelessHART Device         | `whart_device_t`        | wireless_hart.h   |
| 11 | DLPDU Frame                 | `whart_dlpdut`          | wireless_hart.h   |
| 12 | TDMA Timeslot               | `whart_timeslot_t`      | wireless_hart.h   |
| 13 | Superframe                  | `whart_superframe_t`    | wireless_hart.h   |
| 14 | Neighbor Table Entry        | `whart_neighbor_t`      | wireless_hart.h   |
| 15 | Graph Route                 | `whart_graph_route_t`   | wireless_mesh.h   |
| 16 | Source Route                | `whart_source_route_t`  | wireless_mesh.h   |
| 17 | AES-128 Key                 | `hart_aes_key_t`        | hart_security.h   |
| 18 | CCM Nonce                   | `whart_ccm_nonce_t`     | hart_security.h   |
| 19 | CRC-16 Context              | `hart_crc16_context_t`  | hart_security.h   |
| 20 | Security Session            | `hart_security_session_t`| hart_security.h  |

## L2: Core Concepts (Complete)
| #  | Concept                     | Implementation          | File              |
|----|-----------------------------|-------------------------|-------------------|
| 1  | Frame Initialization        | `hart_frame_init()`     | hart_core.c       |
| 2  | Short/Long Addressing       | `hart_frame_set_*_addr()`| hart_core.c      |
| 3  | Checksum (XOR Parity)       | `hart_compute_checksum()`| hart_core.c      |
| 4  | 4-20mA Linear Scaling       | `hart_loop_current_to_eng()`| hart_core.c  |
| 5  | Device Variable Management  | `hart_device_set/get_variable()`| hart_core.c|
| 6  | Session Management          | `hart_session_init()`   | hart_protocol.c   |
| 7  | Burst Mode                  | `hart_session_set_burst()`| hart_protocol.c |
| 8  | Command Dispatch            | `hart_dispatch_command()`| hart_protocol.c  |
| 9  | Frame Construction          | `hart_build_*()`        | hart_protocol.c   |
| 10 | Address Filtering           | `hart_address_match_*()`| hart_protocol.c   |
| 11 | WirelessHART Init           | `whart_device_init()`   | wireless_hart.c   |
| 12 | PHY Configuration           | `whart_phy_configure()` | wireless_hart.c   |
| 13 | Key Management              | `hart_security_session_init()`| hart_security.c|

## L3: Mathematical Structures (Complete)
| #  | Structure                   | Implementation          | File              |
|----|-----------------------------|-------------------------|-------------------|
| 1  | CPFSK Signal Model          | `hart_fsk_modulator_t`  | hart_fsk.h/c      |
| 2  | GF(2^8) Arithmetic (AES)    | `gf_mul(), gf_mul2()`   | hart_security.c   |
| 3  | CRC Polynomial Arithmetic   | `crc16_table[]`         | hart_security.c   |
| 4  | Goertzel Filter (DFT bin)   | `hart_goertzel_magnitude()`| hart_fsk.c     |
| 5  | Costas PLL (Phase Lock)     | `hart_pll_demod_sample()`| hart_fsk.c       |
| 6  | Adjacency Matrix (Graph)    | `whart_network_graph_t` | wireless_mesh.h/c |
| 7  | Reliability Block Diagram   | `whart_mesh_reliability()`| wireless_mesh.c |
| 8  | AES State Matrix (4x4)      | `hart_aes_state_t`      | hart_security.c   |
| 9  | Lean: GF(2) poly types      | `BinPoly`, `polyAdd`    | hart_lean.lean    |

## L4: Fundamental Laws (Complete)
| #  | Theorem/Law                 | C Verification          | Lean Statement    |
|----|-----------------------------|-------------------------|-------------------|
| 1  | Nyquist Sampling (f_s >= 2f_max) | `test_nyquist_criterion()` | `sample_rate_meets_nyquist` |
| 2  | Shannon-Hartley (FSK capacity)   | `hart_fsk_ber_*()`     | `hart_capacity_exceeds_bitrate` |
| 3  | Parseval/Energy via Goertzel      | `hart_goertzel_magnitude()`| Implicit       |
| 4  | Friis Transmission Equation       | `whart_friis_path_loss_db()`| Documented   |
| 5  | CRC Error Detection Bound         | `test_crc16()`         | `crc_detects_single_bit_error` |
| 6  | Dijkstra Optimality               | `test_dijkstra_routing()`| Structure defined |
| 7  | 4-20mA Bijection                  | `test_loop_current_conversion()`| `scaling_is_bijective` |

## L5: Algorithms/Methods (Complete)
| #  | Algorithm                   | Complexity  | File              |
|----|-----------------------------|-------------|-------------------|
| 1  | CPFSK Modulation (DDS)      | O(1)/sample | hart_fsk.c        |
| 2  | Goertzel Tone Detection     | O(N)/bin    | hart_fsk.c        |
| 3  | Non-coherent FSK Demod      | O(N)        | hart_fsk.c        |
| 4  | PLL Coherent Demod          | O(1)/sample | hart_fsk.c        |
| 5  | Frame Serialization         | O(n)        | hart_protocol.c   |
| 6  | Dijkstra Shortest Path      | O(V^2)      | wireless_mesh.c   |
| 7  | Graph Route Construction    | O(N*V^2)    | wireless_mesh.c   |
| 8  | Source Route Construction   | O(V^2)      | wireless_mesh.c   |
| 9  | Channel Hopping (LCG)       | O(B)        | wireless_hart.c   |
| 10 | AES-128 Encrypt/Decrypt     | O(1)        | hart_security.c   |
| 11 | AES Key Expansion           | O(1)        | hart_security.c   |
| 12 | CTR Mode Stream Cipher      | O(n)        | hart_security.c   |
| 13 | CCM* Auth Encryption        | O(n)        | hart_security.c   |
| 14 | CRC-16-CCITT (Table-driven) | O(n)        | hart_security.c   |
| 15 | Time Sync (ACK-based)       | O(1)        | wireless_hart.c   |

## L6: Canonical Problems (Complete)
| #  | Problem                     | Solved In               |
|----|-----------------------------|-------------------------|
| 1  | 4-20mA FSK Encoding/Decoding| example_hart_fsk_modem.c|
| 2  | WirelessHART Network Formation| example_wireless_hart_network.c|
| 3  | Process Variable Monitoring | example_hart_process_monitor.c|
| 4  | Multidrop Bus Scanning      | `hart_scan_multidrop()` |
| 5  | Burst Mode Data Publishing  | `hart_session_set_burst()`|
| 6  | Mesh Route Repair           | `whart_repair_graph_route()`|
| 7  | Duocast Partner Selection   | `whart_find_duocast_partner()`|
| 8  | Channel Blacklisting        | `whart_update_channel_blacklist()`|

## L7: Applications (Partial+)
| #  | Application                 | Evidence                |
|----|-----------------------------|-------------------------|
| 1  | Petrochemical Distillation  | example_hart_fsk_modem.c (Houston Refinery) |
| 2  | Tank Farm Monitoring        | example_wireless_hart_network.c (Rotterdam Terminal) |
| 3  | Pharma Batch Reactor        | example_hart_process_monitor.c (Basel API, FDA 21 CFR Part 11) |
| 4  | Pressure Transmitter (ISO)  | test_hart.c (Emerson PT-4201) |

## L8: Advanced Topics (Partial+)
| #  | Topic                       | Implementation          |
|----|-----------------------------|-------------------------|
| 1  | Duocast Redundant Routing   | `whart_configure_duocast()`|
| 2  | Adaptive Channel Blacklisting| `whart_channel_quality_score()`|
| 3  | Multi-Graph Load Balancing  | `whart_select_graph_round_robin()`|
| 4  | Disjoint Path Counting      | `whart_count_disjoint_paths()`|
| 5  | Mesh Reliability (RBD)      | `whart_mesh_reliability()`|
| 6  | Key Derivation (AES-based)  | `hart_security_derive_session_key()`|
| 7  | Replay Protection (ASN)     | `hart_security_check_replay()`|

## L9: Research Frontiers (Partial)
| #  | Frontier                    | Status                  |
|----|-----------------------------|-------------------------|
| 1  | AI-driven Network Optimization| Documented in gap-report|
| 2  | TSN-WirelessHART Convergence | Documented             |
| 3  | 6G Industrial Wireless       | Documented             |
| 4  | Quantum-resistant Security   | Documented             |
