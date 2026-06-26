# Course Tree -- mini-industrial-ethernet

## Prerequisites
```
Computer Networks (TCP/IP, OSI model)
  ├── Digital Logic (binary arithmetic, shift registers)
  ├── Signals and Systems (Fourier, bandwidth)
  ├── Probability (BER, error models)
  └── Programming in C (data structures, memory management)
```

## Core Dependencies
```
Ethernet Frame Structure
  ├── CRC-32 over GF(2) ← Polynomial Algebra
  ├── VLAN / 802.1Q ← Switching
  ├── Store-and-Forward vs Cut-Through ← Queueing Theory
  └── Network Calculus ← (min,+) Algebra

Industrial Protocols
  ├── CIP / EtherNet/IP ← Object-Oriented Design
  ├── Modbus TCP ← Serial Communications
  ├── PROFINET IO ← Real-Time Systems
  └── PTP / IEEE 1588 ← Control Theory (PLL/PI)

QoS and Scheduling
  ├── Strict Priority ← Queueing Theory
  ├── Weighted Fair Queuing ← Fair Scheduling
  └── Credit-Based Shaper ← Token Bucket / Leaky Bucket

Topology and Redundancy
  ├── RSTP ← Graph Theory (spanning trees)
  ├── MRP ← Ring Networks
  ├── PRP/HSR ← Probability (reliability)
  └── Dijkstra ← Shortest Path Algorithms

Clock Synchronization
  ├── PTP v2 ← Distributed Systems
  ├── BMCA ← Comparison / Sorting
  ├── PI Servo ← Control Theory
  └── Transparent Clock ← Network Calculus

## Forward Dependencies (modules that depend on this)
```
mini-industrial-ethernet
  ├── mini-ethercat-profinet (specific protocol details)
  ├── mini-fieldbus-gateway (protocol translation)
  ├── mini-tsn-network (TSN builds on Ethernet QoS)
  └── mini-opc-ua (OPC UA over TSN/Ethernet)
```

## L8 Advanced Topics Dependencies
```
Software-Defined Networking ← Graph Theory + Control Theory
TSN (802.1Qbv/Qbu) ← CBS + Time-Aware Shaper
White Rabbit ← PTP v2 + Phase Detection
5G-ACIA ← Wireless + Industrial Ethernet
```

## L9 Research Frontiers Dependencies
```
AI Network Optimization ← Machine Learning + Queueing Theory
Quantum-Safe Communication ← Post-Quantum Cryptography + CIP Safety
6G ISAC ← Radar + Communications + Industrial Control
```
