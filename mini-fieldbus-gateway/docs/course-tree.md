# Course Dependency Tree - mini-fieldbus-gateway

## Prerequisites

This module depends on knowledge from earlier modules:

```
mini-fieldbus-gateway
├── 0. mini-signal-system-theory
│   ├── Fourier analysis (for CRC polynomial analysis)
│   ├── Convolution (for digital filter models in queueing)
│   └── Laplace transform (for queueing theory s-domain analysis)
│
├── 1. mini-circuit-analysis
│   ├── Impedance matching (for RS-485 termination)
│   ├── Differential signaling (for CAN/PROFIBUS physical layer)
│   └── Transmission line theory (for propagation delay)
│
├── 3. mini-digital-electronics
│   ├── Serial communication (UART - basis for Modbus RTU)
│   ├── Manchester encoding (for PROFIBUS, AS-Interface)
│   └── NRZ encoding (for CAN bit timing)
│
├── 5. mini-communication-principle
│   ├── Error detection/correction (CRC, FCS, checksum)
│   ├── Channel capacity (Shannon-Hartley, Nyquist)
│   ├── Framing and synchronization
│   └── Multiplexing (TDMA for EtherCAT, token for PROFIBUS)
│
├── 6. mini-digital-signal-process
│   ├── Digital filter design (for EWMA statistics)
│   ├── Sampling theory (Nyquist rate for fieldbus data)
│   └── Quantization (for analog sensor data conversion)
│
├── 11. mini-wireless-mobile-comm
│   └── QoS models (for real-time classification)
│
├── 15. mini-iot-edge-computing
│   ├── MQTT protocol (for MQTT Sparkplug B)
│   ├── OPC UA (for unified architecture)
│   └── Edge analytics (for gateway data processing)
│
└── 16. mini-industrial-fieldbus
    ├── Modbus protocol knowledge
    ├── CAN/CANopen protocol knowledge
    ├── PROFIBUS/PROFINET protocol knowledge
    └── EtherCAT protocol knowledge
```

## Knowledge Dependencies (DAG)

```
Signal Theory --> Communication Principles --> Fieldbus Gateway
                      |                          |
                      +--> CRC Analysis ---------+

Circuit Analysis --> Physical Layer --> Frame Timing --> Gateway

Digital Electronics --> Serial Comm --> Modbus RTU Layer --> Gateway

Queueing Theory (external) --> Little''s Law --> Buffer Dimensioning

Information Theory --> Shannon-Hartley --> Throughput Analysis
```

## Learning Path

1. Foundation: Signal theory, circuit analysis, digital electronics (modules 0-3)
2. Core Theory: Communication principles, error detection (modules 5-6)
3. Protocols: Industrial fieldbus protocols (this module - 16)
4. Integration: IIoT and edge computing integration (modules 11, 15)
5. Advanced: TSN, security, redundancy (L8 advanced topics)

## Key Prior Knowledge Required

| Concept | Source Module | Usage in Gateway |
|---------|---------------|------------------|
| Nyquist sampling | 0. signal-system-theory | Bandwidth calculation for Shannon |
| Differential signaling | 1. circuit-analysis | RS-485 physical layer for Modbus/PROFIBUS |
| UART framing | 3. digital-electronics | Modbus RTU character framing |
| Error detection codes | 5. communication-principle | CRC algorithms |
| Channel capacity | 5. communication-principle | Shannon-Hartley throughput bound |
| Digital filtering | 6. digital-signal-process | EWMA latency smoothing |
| MQTT publish/subscribe | 15. iot-edge-computing | MQTT Sparkplug B integration |
| OPC UA information model | 15. iot-edge-computing | OPC UA bus type support |

## Future Dependencies

Modules that depend on this gateway module:

- 17. mini-audio-video-eng: Real-time streaming over industrial networks
- 18. mini-emc-signal-integrity: Industrial EMC for fieldbus cables
- 19. mini-electronic-mfg-test: Automated test systems using fieldbus
- 20-29. Practical Modules: Motor drives, power supply monitoring, SMT control
