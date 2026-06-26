# Course Dependency Tree — mini-hart-wirelesshart

## Prerequisites
```
mini-hart-wirelesshart
├── mini-communication-principle/     (digital modulation, BER, channel capacity)
│   ├── FSK modulation theory
│   ├── Shannon-Hartley theorem
│   └── AWGN channel model
├── mini-digital-signal-process/      (Goertzel, PLL, filter design)
│   ├── DFT and Goertzel algorithm
│   ├── IIR filter structures
│   └── Digital PLL design
├── mini-electromagnetic-wave/        (Friis equation, path loss)
│   ├── Free-space propagation
│   └── Link budget analysis
├── mini-circuit-analysis/            (4-20mA loop, impedance)
│   ├── Current loop fundamentals
│   └── Analog signal conditioning
├── mini-mcu-embedded-sys/            (real-time constraints)
│   ├── TDMA scheduling
│   └── Time synchronization
├── mini-sensor-measurement/          (process variables, transducers)
│   ├── Pressure/temperature/flow sensing
│   └── Engineering unit conversion
├── mini-control-automation/          (PID, process control)
│   ├── Industrial process control
│   └── Alarm/limit detection
└── mini-wireless-mobile-comm/        (IEEE 802.15.4, mesh networking)
    ├── DSSS PHY layer
    ├── TDMA MAC
    └── Ad-hoc routing
```

## Core Knowledge Chain (This Module)
```
L1: Definitions (struct types)
  └── L2: Core Concepts (init, checksum, scaling)
        ├── L3: Math Structures (GF(2^8), CPFSK, Goertzel)
        │     └── L4: Fundamental Laws (Nyquist, Shannon, Friis, CRC bound)
        │           └── L5: Algorithms (DDS, Goertzel demod, Dijkstra, AES, CCM)
        │                 ├── L6: Problems (FSK modem, mesh formation, process monitor)
        │                 │     └── L7: Applications (refinery, tank farm, pharma)
        │                 │           └── L8: Advanced (duocast, channel blacklist,
        │                 │                 multi-graph, RBD reliability)
        │                 │                 └── L9: Frontiers (AI optimization,
        │                 │                       TSN convergence, 6G, quantum-safe)
        │                 │
        │                 └── Lean 4 Formalization
        │                       ├── L1: Inductive types (HartAddress, HartCommand)
        │                       ├── L2: State machines (HartSessionState)
        │                       ├── L3: GF(2) polynomial types
        │                       ├── L4: Nyquist proof (decide), CRC theorem
        │                       ├── L5: Channel hopping proof
        │                       ├── L6: Mesh connectivity (PathExists)
        │                       ├── L7: ProcessVariable, burst mode
        │                       └── Coverage traceability matrix
        │
        └── C Test Suite (150 tests, all passing)
              ├── L1: 3 tests (frame init, short/long address)
              ├── L2: 1 test (checksum)
              ├── L3: 2 tests (CRC-16, Goertzel)
              ├── L4: 5 tests (loop current, Nyquist, BER x2, Friis x2)
              ├── L5: 5 tests (Goertzel, symbol decision, serialize, channel hop, time sync)
              ├── L6: 3 tests (command dispatch, write protect, neighbor)
              ├── L7: (covered in examples)
              └── L8: 3 tests (Dijkstra, link quality, mesh reliability)
```

## Knowledge Flow Diagram
```
Process Variable (4-20mA analog)  ───>  hart_loop_current_to_eng()
        │
        ├──>  HART FSK (Bell 202)  ───>  hart_fsk_modulate_frame()
        │         │                        hart_fsk_demodulate_sample()
        │         └──>  Goertzel DFT  ───>  hart_goertzel_magnitude()
        │
        ├──>  HART Protocol  ───>  hart_dispatch_command()
        │         │                  hart_session_set_burst()
        │         └──>  Multidrop  ───>  hart_scan_multidrop()
        │
        ├──>  WirelessHART  ───>  whart_join_process()
        │         │                 whart_channel_hop()
        │         └──>  Mesh  ───>  whart_dijkstra()
        │                             whart_build_graph_route()
        │
        └──>  Security  ───>  hart_aes_encrypt_block()
                  │             whart_seal_dlpdut()
                  └──>  CRC  ───>  hart_crc16_compute()
```
