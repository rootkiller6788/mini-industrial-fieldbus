# Course Alignment - mini-fieldbus-gateway

## Nine-School Curriculum Mapping

### MIT
| Course | Topic | Our Mapping |
|--------|-------|-------------|
| 6.450 Digital Comm | Error detection, CRC, framing | CRC algorithms (L3/L5), frame formats (L1) |
| 6.02 Digital Comm Systems | Link layer protocols | Modbus, CAN, PROFIBUS framing |
| 6.263 Queueing Theory | M/M/1, M/D/1 models | Little''s Law (L4), queue metrics (L4) |

### Stanford
| Course | Topic | Our Mapping |
|--------|-------|-------------|
| EE359 Wireless Comm | Real-time constraints, QoS | Real-time classes (L1), QoS metrics (L1) |
| EE284 Embedded Systems | Industrial interfaces | CAN, Modbus protocol implementations |
| CS244E Networked Systems | Protocol design, routing | Hash-based routing table (L5) |

### UC Berkeley
| Course | Topic | Our Mapping |
|--------|-------|-------------|
| EE122 Communication Networks | Link layer, error detection | CRC algorithms, frame validation |
| CS162 Operating Systems | Scheduling, priority queues | Priority queue discipline (L5) |
| EE16A/B Circuits | Signal integrity, timing | Transmission delay, propagation delay (L4) |

### UIUC (Illinois)
| Course | Topic | Our Mapping |
|--------|-------|-------------|
| ECE 459 Communications | Industrial protocols | PROFIBUS, EtherCAT frame parsing |
| ECE 428 Distributed Systems | Clock synchronization | IEEE 1588 PTP (L8 documented) |
| ECE 310 DSP | Sampling theory | Nyquist rate in Shannon capacity (L4) |

### Michigan
| Course | Topic | Our Mapping |
|--------|-------|-------------|
| EECS 455 Communications | Error control coding | CRC Hamming distance analysis (L4) |
| EECS 461 Embedded Control | CAN bus, real-time systems | CAN frame parsing, CANopen NMT FSM |
| EECS 411 Microwave Circuits | Transmission lines | Propagation delay calculation (L4) |

### Georgia Tech
| Course | Topic | Our Mapping |
|--------|-------|-------------|
| ECE 6601 Communications | Information theory | Shannon-Hartley bound (L4) |
| ECE 6100 Advanced Networking | QoS, queueing | Token bucket, leaky bucket (L5) |
| ECE 6320 Power Systems | Industrial automation | Fieldbus gateway architecture |

### TU Munich
| Course | Topic | Our Mapping |
|--------|-------|-------------|
| Industrial Communication | PROFIBUS, PROFINET, EtherCAT | Full frame parsing for all three |
| Real-Time Systems | Deterministic networking | Real-time classes, EDF scheduling |
| High-Frequency Engineering | Signal propagation | Propagation delay, SNR calculations |

### ETH Zurich
| Course | Topic | Our Mapping |
|--------|-------|-------------|
| 227-0436 Communication | Protocol stacks, formal methods | Lean 4 formalization (L3/L4) |
| 227-0558 Distributed Systems | Clock sync, consensus | Token ring analysis (L4) |
| 227-0120 Circuit Theory | Transmission lines | Propagation delay model |

### Tsinghua University
| Course | Topic | Our Mapping |
|--------|-------|-------------|
| Communication Principles | Error detection, CRC, framing | CRC algorithms, frame formats |
| Computer Networks | Link layer, routing | Gateway routing, address mapping |
| DSP | Sampling, Nyquist | Shannon capacity calculation |
| Industrial Control Networks | Fieldbus protocols | 25 protocol types, Modbus/CAN/PROFIBUS |

## Textbook Alignment

| Textbook | Chapters Covered |
|----------|-----------------|
| Kurose & Ross, Computer Networking | Ch.1 (delay), Ch.5 (link layer), Ch.7 (QoS) |
| Tanenbaum & Wetherall, Computer Networks | Ch.3 (error detection), Ch.5 (network layer) |
| Proakis & Salehi, Digital Communications | Ch.8 (error control coding) |
| Kleinrock, Queueing Systems Vol.1-2 | Ch.2-3 (M/M/1, M/G/1), Ch.3 (priority) |
| IEC 61158 (Fieldbus) | Types 1-30 (all supported bus types) |
| ISO 11898 (CAN) | Full CAN frame specification |
| MODBUS over Serial Line V1.02 | Modbus RTU/ASCII protocol |
| IEEE 802.3 (Ethernet) | Clause 3.2.9 (CRC-32) |
| CiA 301 (CANopen) | Object dictionary, NMT state machine |
