# Knowledge Graph -- mini-industrial-ethernet

## L1: Definitions (Complete)
- MAC address (48-bit), OUI/NIC structure: `ie_mac_addr_t`
- EtherType registry for industrial protocols: `ie_ethertype_t`
- Frame length bounds (min 64, max 1518/1522/9000): `ie_frame_t`
- IEEE 802.1Q VLAN tag (PCP/DEI/VID): `ie_vlan_tci_t`, `ie_vlan_pcp_t`
- CIP object model (Class/Instance/Attribute): `cip_epath_t`, `cip_class_id_t`
- Modbus function codes, MBAP header: `modbus_function_code_t`, `modbus_mbap_t`
- PROFINET IO device states: `pnio_device_state_t`, `pnio_im0_t`
- PTP clock types (ordinary/boundary/transparent): `ptp_clock_type_t`
- CRC polynomial definitions (CRC-32, CRC-16 Modbus/CCITT, CRC-8 SMBus)
- Topology types (line/ring/star/tree/mesh): `ie_topology_type_t`

## L2: Core Concepts (Complete)
- Store-and-forward vs cut-through vs fragment-free forwarding
- Full-duplex switching (no CSMA/CD)
- Auto-negotiation (Clause 28, IEEE 802.3)
- Cyclic vs acyclic data (isochronous, asynchronous)
- Implicit vs explicit messaging (CIP Class 1 vs Class 3)
- Traffic classes and priority (802.1Q PCP mapping)
- PTP two-step clock synchronization (Sync/Follow_Up/Delay_Req/Delay_Resp)
- Master-slave clock hierarchy, grandmaster election

## L3: Mathematical Structures (Complete)
- CRC-32 polynomial algebra over GF(2): `ie_gf2_poly_mul`, `ie_gf2_poly_mod`
- GF(2) polynomial multiplication and division
- Hamming distance and weight computation
- Network calculus: arrival curve alpha(t), service curve beta(t)
- Leaky-bucket traffic model: `ie_arrival_curve_t`
- Rate-latency server model: `ie_service_curve_t`
- Serialization/deserialization delay models
- Timestamp arithmetic (48-bit seconds + 32-bit nanoseconds)

## L4: Fundamental Laws (Complete)
- Shannon-Hartley Theorem: C = B * log2(1 + SNR) / `ie_shannon_min_snr`
- Nyquist Criterion: Rs <= 2*B / `ie_nyquist_check`
- Metcalfe's Law: V proportional to n^2 / `ie_metcalfe_value`
- CRC error detection bounds (HD=4 up to 91639 bits)
- Burst error detection guarantee (all bursts <= 32 bits detected)
- Cramer-Rao lower bound for timestamp estimation
- Network calculus worst-case delay: D = T + b/R
- Maximum backlog: B = b + r*T
- PRP availability: A_prp = 1 - (1-A)^2

## L5: Algorithms/Methods (Complete)
- CRC-32 table-driven computation (byte-at-a-time): `ie_crc32`
- CRC-32 sliced-by-4 algorithm: `ie_crc32_sliced4`
- CRC-16 Modbus (LSB-first): `ie_crc16_modbus`
- CRC-16 CCITT: `ie_crc16_ccitt`
- CRC-8 SMBus: `ie_crc8_smbus`
- CIP Forward Open connection establishment: `cip_build_forward_open`
- CIP EPATH encoding: `cip_encode_epath`
- Modbus TCP framing (serialize/deserialize): `modbus_serialize_adu`
- Strict priority scheduling: `ie_qos_dequeue_sp`
- Weighted Fair Queuing (WFQ): `ie_wfq_select_queue`
- Credit-Based Shaper (IEEE 802.1Qav): `ie_cbs_frame_eligible`
- Dijkstra shortest path: `ie_shortest_path`
- RSTP root bridge election: `rstp_elect_root`
- BMCA (Best Master Clock Algorithm): `ptp_bmca_compare`
- PI clock servo: `ptp_pi_servo_update`

## L6: Canonical Problems (Complete)
- EtherNet/IP I/O data exchange (Forward Open, cyclic messaging)
- Modbus TCP register read/write for energy monitoring
- PROFINET ring topology MRP failover
- RSTP convergence after link failure
- PRP seamless redundancy with zero failover time
- PTP clock offset and path delay computation
- Transparent clock residence time accumulation
- Industrial traffic engineering (bandwidth utilization analysis)

## L7: Applications (Complete: 3 applications)
1. Automotive assembly line (Rockwell PLC + PowerFlex VFD via EtherNet/IP)
   -- Toyota, Detroit plants, ISO 50001 energy management
2. Factory energy monitoring (Schneider PM8000 via Modbus TCP)
   -- SCADA integration, ISO 50001 compliance
3. Body shop robot welding (PROFINET IRT with MRP ring)
   -- Toyota Kentucky, 200+ robots, < 200ms failover

## L8: Advanced Topics (Partial, 3/5 implemented)
1. IEEE 802.1Qav Credit-Based Shaper -- implemented in `ie_qos.c`
2. Time-Sensitive Networking (TSN) concepts -- API structure in headers
3. Software-Defined Networking for industrial topology -- RSTP/MRP bridging
4. White Rabbit extensions (sub-ns PTP) -- partially documented (not implemented)
5. 5G-ACIA integration -- documented only (not implemented)

## L9: Research Frontiers (Partial, documented)
- AI-driven network optimization for industrial Ethernet routing
- Quantum-safe industrial communication (post-quantum crypto for CIP Safety)
- 6G integrated sensing and communication for factory environments
