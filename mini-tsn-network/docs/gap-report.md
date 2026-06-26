# TSN Network — Gap Report

## Missing Knowledge Points (Priority Ordered)

### High Priority (L4-L6)
*None — L1-L6 are complete.*

### Medium Priority (L7-L8)

1. **L7: PROFINET over TSN application** — Real-world industrial protocol mapping to TSN
2. **L7: Aerospace TSN (ARINC 664 / AFDX) integration** — Avionics full-duplex switched Ethernet on TSN
3. **L8: SMT-based GCL synthesis** — Exact (non-heuristic) schedule synthesis using SAT/SMT solvers
4. **L8: Network calculus for multi-hop FIFO** — Pay-bursts-only-once for FIFO multiplexing (not just rate-latency)
5. **L8: gPTP security (802.1AS-2020 Annex C)** — Authentication of PTP messages against delay attacks

### Low Priority (L9)

1. **L9: 6G/TSN Convergence** — Integration of 5G/6G deterministic networking with wired TSN (3GPP Rel-17+)
2. **L9: AI-based TSN Schedule Optimization** — Machine learning for online schedule reconfiguration
3. **L9: TSN in Quantum Networks** — Deterministic timing for entanglement distribution

## Implementation Gap Analysis

| Area | Current | Target | Gap |
|------|---------|--------|-----|
| GCL synthesis | FFD heuristic | SMT/ILP optimal | Exact solver needed |
| CBS analysis | Rate-latency bound | Full network calculus with FIFO | Multi-hop FIFO support |
| gPTP | Two-step sync | Full 802.1AS-2020 profile | Security, multiple domains |
| FRER | Basic recovery | 802.1CB full implementation | Stream splitting, tag encoding |
| Redundancy | 2 paths | N-path redundancy with QoS | Advanced reliability models |

## Recommendations

1. Add SMT-based TAS schedule verification using Z3 or CVC5 bindings
2. Implement full network calculus end-to-end delay analysis for arbitrary topologies
3. Add IEEE 802.1AS-2020 security extensions (integrated authentication TLV)
4. Implement 802.1Qci (Per-Stream Filtering and Policing) as orthogonal module
5. Add hardware-in-the-loop demo with real-time Linux + TSN NIC simulation
