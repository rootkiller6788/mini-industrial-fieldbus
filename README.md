# Mini Industrial Fieldbus

A collection of **from-scratch, zero-dependency C implementations** of industrial fieldbus protocols and real-time Ethernet communication systems. Each module maps to key university courses and international standards (IEC, IEEE, ISO), translating protocol specifications and communication theory into runnable C code.

## Sub-Modules

| Sub-Module | Topics | Key Courses |
|------------|--------|-------------|
| [mini-ethercat-profinet](mini-ethercat-profinet/) | EtherCAT (IEC 61158 Type 12): processing-on-the-fly, FMMU mapping, distributed clocks, FSoE; PROFINET (Type 10): RT/IRT, VLAN priority, PROFIsafe, MRP | MIT 6.3020, RWTH Aachen Industrial Ethernet, IEC 61158/61784 |
| [mini-fieldbus-gateway](mini-fieldbus-gateway/) | Multi-protocol gateway: protocol conversion, CRC algorithms (L3/L5), frame format handling, state machines, bus topology graph theory | MIT 6.450, Stanford EE359, ETH 227-0436 |
| [mini-hart-wirelesshart](mini-hart-wirelesshart/) | HART protocol: FSK modulation/demodulation (Bell 202), command handling, multidrop bus, WirelessHART mesh networking | MIT 6.3020, IEC 62591 (WirelessHART) |
| [mini-industrial-ethernet](mini-industrial-ethernet/) | IEEE 802.3 frame structures, VLAN tagging, QoS (802.1Q), PTP time sync, CRC-32, EtherNet/IP CIP protocol, industrial topology | Michigan EECS 411, IEC 61784-2, IEEE 802.3 |
| [mini-modbus-can](mini-modbus-can/) | CAN 2.0B (ISO 11898-1): CSMA/CR arbitration, bit stuffing, CRC-15; CANopen (EN 50325-4 / CiA 301); Modbus-to-CAN gateway | MIT 6.3020, ISO 11898, CiA 301 |
| [mini-opic-ua](mini-opic-ua/) | OPC UA (IEC 62541): address space directed multigraph, binary encoding, security policies, session management, subscriptions | IEC 62541, Stanford CS249 |
| [mini-rs485-rs232](mini-rs485-rs232/) | RS-485 differential multi-point (TIA/EIA-485-A), RS-232 single-ended (TIA/EIA-232-F), UART framing, Modbus RTU/ASCII, line driver modeling | MIT 6.3020, TIA/EIA-485/232 |
| [mini-tsn-network](mini-tsn-network/) | Time-Sensitive Networking: IEEE 802.1AS gPTP clock sync, 802.1Qbv time-aware scheduling, frame preemption, 802.1CB FRER redundancy | MIT 6.829, IEEE 802.1 TSN Task Group, EPFL COM-405 |

## Design Philosophy

- **Zero external dependencies** — pure C (C99/C11), only `libc` and `libm`
- **Self-contained modules** — each directory has its own `Makefile`, `include/`, `src/`, `examples/`, `demos/`, `tests/`
- **Standards-aligned** — every module cites the relevant IEC/IEEE/ISO standard clauses in its headers
- **Layered knowledge coverage** — each module documents L1 Definitions through L6 Canonical Problems, bridging protocol specs to implementation

## Building

Each module is standalone. Navigate to a module directory and run:

```bash
cd mini-ethercat-profinet
make all    # build everything
make test   # run tests
```

Requires **GCC** and **GNU Make**.

## Project Structure

```
mini-industrial-fieldbus/
├── mini-ethercat-profinet/       # EtherCAT (processing-on-the-fly) + PROFINET (RT/IRT)
├── mini-fieldbus-gateway/        # Multi-protocol gateway with CRC engines
├── mini-hart-wirelesshart/       # HART FSK modulation and WirelessHART mesh
├── mini-industrial-ethernet/     # IEEE 802.3 frames, QoS, CIP, time sync
├── mini-modbus-can/              # CAN 2.0B, CANopen, Modbus-to-CAN bridge
├── mini-opic-ua/                 # OPC UA address space, encoding, security
├── mini-rs485-rs232/             # RS-485 differential, RS-232 single-ended, UART
└── mini-tsn-network/             # TSN gPTP clock, time-aware scheduling, FRER
```

## License

MIT
