# Course Tree — mini-modbus-can

## Prerequisite Knowledge Dependencies

```
mini-modbus-can
├── mini-signal-system-theory (0)
│   ├── L3: Fourier Transform (signal harmonics for bit timing)
│   ├── L4: Shannon-Hartley Theorem (channel capacity)
│   └── L4: Nyquist Sampling Theorem (bit rate constraints)
│
├── mini-circuit-analysis (1)
│   ├── L3: Kirchhoffs Laws (RS-485 termination networks)
│   └── L4: Transmission line theory (propagation delay)
│
├── mini-digital-electronics (3)
│   ├── L2: Serial communication (UART → Modbus RTU)
│   ├── L3: CRC/Error detection codes
│   └── L5: State machine design
│
├── mini-communication-principle (5)
│   ├── L2: Multiple access protocols (CSMA/CR)
│   ├── L5: Error detection/correction coding
│   └── L6: Protocol layering (ISO/OSI model)
│
├── mini-mcu-embedded-sys (4)
│   ├── L5: CAN controller peripheral programming
│   └── L7: Industrial communication stacks
│
└── mini-electromagnetic-wave (7)
    ├── L3: Maxwells Equations (signal propagation)
    └── L4: Transmission line impedance matching
```

## Internal Module Dependencies

```
modbus_core.c (foundation)
    ├── modbus_rtu.c (RTU framing on top of PDU)
    ├── modbus_tcp.c (TCP framing on top of PDU)
    └── modbus_can_gateway.c (bridge: Modbus → CANopen)

can_core.c (CAN foundation)
    ├── canopen.c (CANopen on top of CAN)
    └── modbus_can_gateway.c (bridge: CANopen ← Modbus)
```
