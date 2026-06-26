# Course Tree - RS-485/RS-232 Prerequisites

## Dependency Graph

```
Level 0: Prerequisites
  ├── Digital Logic (Boolean algebra, binary representation)
  ├── Circuit Theory (Ohm's Law, Kirchhoff's Laws, RC circuits)
  └── Basic Programming (C language, data structures)

Level 1: Signal Theory Dependencies
  ├── Fourier Transform (for bandwidth analysis)
  │   └── Nyquist-Shannon Sampling Theorem
  ├── Transmission Line Theory
  │   ├── Characteristic Impedance Z0 = sqrt(L/C)
  │   ├── Reflection Coefficient Gamma = (ZL-Z0)/(ZL+Z0)
  │   └── Propagation Delay t_pd = sqrt(LC)
  └── Information Theory
      └── Shannon-Hartley Theorem: C = B * log2(1+SNR)

Level 2: Serial Communication Dependencies
  ├── Asynchronous Serial Protocol
  │   ├── Start/Stop bits
  │   ├── Baud rate vs bit rate
  │   └── Parity generation/checking
  ├── RS-232 Physical Layer
  │   ├── Single-ended voltage levels (+/-3V to +/-15V)
  │   ├── DB-9/DB-25 connector pinouts
  │   └── Flow control (RTS/CTS, XON/XOFF)
  └── RS-485 Physical Layer
      ├── Differential signaling (Vdiff = VA - VB)
      ├── Multi-drop bus topology
      └── Termination and fail-safe biasing

Level 3: Protocol Dependencies
  └── Modbus Protocol
      ├── RTU framing (address, function code, data, CRC)
      ├── ASCII framing (hex encoding, LRC)
      ├── Data model (coils, discrete inputs, registers)
      └── Master-slave transaction model
```

## Learning Path

1. **Week 1-2**: L1 - Serial communication fundamentals (baud rate, framing, parity)
2. **Week 3-4**: L2 - RS-232 and RS-485 electrical characteristics
3. **Week 5-6**: L3 - Transmission line theory and signal integrity
4. **Week 7-8**: L4 - Fundamental limits (Shannon, Nyquist, bandwidth-distance)
5. **Week 9-10**: L5 - Error detection (CRC, LRC, checksums) and auto-baud
6. **Week 11-12**: L6 - Modbus RTU master-slave implementation
7. **Week 13-14**: L7 - Industrial applications (PLC, SCADA, sensor networks)
8. **Week 15**: L8 - Advanced topics (noise modeling, EMC, multi-master)
9. **Week 16**: L9 - Research frontiers (TSN, Single-Pair Ethernet)

## Concept Prerequisites Per Function

| Function/Concept | Requires |
|-----------------|----------|
| `rs485_bus_init()` | C memory management, circuit theory |
| `rs485_decode_bus_state()` | Differential signaling, voltage thresholds |
| `rs485_max_bitrate_for_length()` | Transmission line theory, propagation delay |
| `rs485_calculate_failsafe()` | Voltage divider, Thevenin equivalent |
| `modbus_crc16()` | Binary arithmetic, polynomial division |
| `modbus_device_process_request()` | Protocol state machines, data models |
| `uart_build_frame()` | Bit manipulation, serial frame structure |
| `signal_waveform_generate_bit()` | RC circuit analysis, exponential functions |
