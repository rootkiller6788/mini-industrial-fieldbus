# Gap Report -- mini-industrial-ethernet

## Identified Gaps

### Priority 1 (Critical -- must be addressed before COMPLETE)
(None -- all required levels have adequate coverage)

### Priority 2 (Important -- improve for robustness)
- **IEEE 802.1AS (gPTP)**: Currently PTP v2 is implemented; gPTP for TSN
  requires additional profile-specific BMCA rules and neighbor propagation.
  Target: add gPTP profile in `ie_time_sync.h/.c`.
- **DCP (Discovery and Configuration Protocol)**: PROFINET DCP for name
  assignment and IP configuration. Currently MAC-from-name is implemented
  but full DCP state machine is not. Target: add DCP to `ie_protocol.c`.

### Priority 3 (Nice to have)
- **EtherNet/IP DLScaner**: Device-level ring (DLR) for EtherNet/IP
  redundancy (alternative to MRP/PRP for ODVA ecosystems).
- **OPC UA over TSN**: Pub/Sub model for OPC UA using TSN streams.
  Requires OPC UA binary encoding + TSN stream configuration.
- **PROFIsafe / CIP Safety**: Safety protocol profiles over industrial
  Ethernet. Requires black-channel safety coding.

### Not Needed for COMPLETE
- Hardware-specific PHY drivers (these are vendor-specific)
- Real-time OS integration (beyond scope of algorithmic library)
- Full TCP/IP stack (uses abstract socket model for C implementations)
