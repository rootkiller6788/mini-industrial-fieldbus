# Gap Report — mini-opic-ua

## Current Status: COMPLETE (16/18)

## Missing Knowledge Points

### L8: Advanced Topics (2 missing)

| # | Topic | Priority | Effort | Justification |
|---|-------|----------|--------|---------------|
| 1 | OPC UA over TSN (Time-Sensitive Networking) | Medium | High | Requires real-time Linux kernel (PREEMPT_RT) and TSN-capable NIC hardware. Beyond scope of pure software library. |
| 2 | WebSocket transport for OPC UA | Low | Medium | OPC UA Part 6 defines JSON encoding over WebSocket. Requires external WebSocket library (libwebsockets). |

### L9: Research Frontiers (all documented only)

| # | Topic | Priority |
|---|-------|----------|
| 1 | OPC UA + TSN deterministic communication | Low |
| 2 | AI/ML-based anomaly detection on OPC UA streams | Low |
| 3 | Semantic OPC UA (ontology-driven information models) | Low |
| 4 | OPC UA FX (Field eXchange) | Low |
| 5 | Quantum-resistant cryptography for OPC UA | Low |

## Coverage Gap Analysis

1. **L8 TSN**: OPC UA over TSN (IEC 62541-14 Annex B) requires:
   - IEEE 802.1Qbv (time-aware shaper) driver support
   - IEEE 802.1AS (gPTP) for clock synchronization
   - These are hardware/kernel features, not implementable in pure C userspace

2. **L8 WebSocket**: Requires external dependency. The binary encoding (implemented) is sufficient for UA-TCP transport which is the mandatory transport for OPC UA.

## Recommended Next Steps

- L8 TSN: Add documentation examples referencing Linux tc-taprio configuration
- L8 WebSocket: Add wrapper for libwebsockets integration
- L9: Keep as documentation references; these are active research areas
