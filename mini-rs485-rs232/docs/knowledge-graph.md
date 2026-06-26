# Knowledge Graph - RS-485/RS-232 Industrial Fieldbus

## L1: Definitions (Complete ✅)

| ID | Definition | File | Type |
|----|-----------|------|------|
| D01 | RS-485 differential voltage (Vdiff = VA - VB) | rs485_core.h | macro/typedef |
| D02 | RS-232 voltage levels (MARK: -3..-15V, SPACE: +3..+15V) | rs232_core.h | macro/typedef |
| D03 | Unit Load (UL) = 1.0 mA @ 12V | rs485_core.h | macro |
| D04 | Baud rate (bps) vs bit rate | uart_frame.h | macro/typedef |
| D05 | UART frame: start bit + data + parity + stop | uart_frame.h | struct |
| D06 | Parity types: none, even, odd, mark, space | uart_frame.h | enum |
| D07 | Modbus function codes (01-18) | fieldbus_protocol.h | macro |
| D08 | Modbus exception codes (01-0B) | fieldbus_protocol.h | macro |
| D09 | RS-485 termination: 120 Ohm characteristic impedance | rs485_core.h | macro |
| D10 | Characteristic impedance Z0 = sqrt(L/C) | line_driver.h | function |
| D11 | CRC-16 polynomial: x^16+x^15+x^2+1 | fieldbus_protocol.h | macro |
| D12 | Flow control: RTS/CTS, XON/XOFF | rs232_core.h | enum |
| D13 | Differential pair common mode: Vcm = (VA+VB)/2 | line_driver.h | struct |
| D14 | Slew rate: dV/dt (V/us) | rs232_core.h | macro |
| D15 | Break condition: SPACE > 1 frame time | uart_frame.h | function |
| D16 | Eye diagram: eye height, eye width, jitter | rs485_core.h | struct |
| D17 | VSWR: (1+|Gamma|)/(1-|Gamma|) | rs485_core.h | struct |
| D18 | Cable model: RLCG parameters | line_driver.h | struct |
| D19 | Modbus data model: coils, discrete, holding, input | fieldbus_protocol.h | struct |
| D20 | Signaling rate vs distance table | rs485_core.h | struct |

## L2: Core Concepts (Complete ✅)

| ID | Concept | File | Implementation |
|----|---------|------|---------------|
| C01 | Multi-drop bus topology | rs485_core.c | `rs485_bus_add_node()` |
| C02 | Differential vs single-ended signaling | line_driver.c | `differential_pair_decode()` |
| C03 | Bus contention detection | rs485_core.c | `rs485_detect_contention()` |
| C04 | Master-slave protocol architecture | fieldbus_protocol.c | `modbus_device_process_request()` |
| C05 | Asynchronous serial communication | uart_frame.c | `uart_build_frame()` |
| C06 | Flow control (hardware/software) | rs232_core.c | signal state management |
| C07 | Bus loading and unit load budget | rs485_core.c | `rs485_bus_total_unit_load()` |
| C08 | Driver/receiver electrical models | line_driver.c | `line_driver_model_default()` |
| C09 | Half-duplex direction control | rs485_core.c | `rs485_compute_auto_direction_timing()` |
| C10 | Configuration validation | rs485_core.c | `rs485_validate_configuration()` |
| C11 | Modbus transaction state machine | fieldbus_protocol.c | `modbus_device_init()` |
| C12 | Serial frame timing and synchronization | uart_frame.c | `uart_compute_bit_timing()` |

## L3: Mathematical Structures (Complete ✅)

| ID | Math Structure | File | Implementation |
|----|---------------|------|---------------|
| M01 | Transmission line: Z0 = sqrt((R+jwL)/(G+jwC)) | rs485_core.c | `rs485_bus_init()` |
| M02 | RC rise time: tr = 2.2*R*C | line_driver.c | `line_driver_compute_rise_time()` |
| M03 | Reflection coefficient: Gamma = (ZL-Z0)/(ZL+Z0) | rs485_core.c | `rs485_compute_reflection()` |
| M04 | VSWR: (1+|Gamma|)/(1-|Gamma|) | rs485_core.c | `rs485_compute_reflection()` |
| M05 | CRC polynomial division (modulo-2) | fieldbus_protocol.c | `modbus_crc16()` |
| M06 | Cable attenuation: alpha(f) = alpha_DC + alpha_AC*sqrt(f) | rs485_core.c | `rs485_compute_bus_attenuation()` |
| M07 | Propagation delay: t_pd = sqrt(LC) | rs485_core.c | `rs485_bus_init()` |
| M08 | Bus capacitance: C_total = sum(C_node_i) + C_cable | rs485_core.c | `rs485_compute_load_budget()` |
| M09 | LRC: two's complement of byte sum | fieldbus_protocol.c | `modbus_lrc_compute()` |
| M10 | Knee frequency: f_knee = 0.35/t_rise | rs485_core.c | `rs485_compute_load_budget()` |
| M11 | Transfer function: H(f) = e^(-gamma*l) | line_driver.c | `cable_segment_transfer_function()` |
| M12 | Baud rate error: |actual-nominal|/nominal × 100% | uart_frame.c | `uart_baud_rate_error_percent()` |
| M13 | Fletcher checksum: sum1, sum2 modulo 255 | error_detection.c | `checksum_fletcher16()` |
| M14 | Hamming distance: popcount(A xor B) | error_detection.c | `hamming_distance_8()` |

## L4: Fundamental Laws (Complete ✅)

| ID | Law/Theorem | File | Verification |
|----|------------|------|-------------|
| T01 | Bandwidth-distance product: rate × length ≤ k | rs485_core.c | `rs485_max_bitrate_for_length()` |
| T02 | Nyquist sampling: 16x oversampling for UART | uart_frame.c | `uart_compute_bit_timing()` |
| T03 | Shannon-Hartley: C = B × log2(1+SNR) | rs485_core.c | `rs485_measure_eye_diagram()` |
| T04 | Termination matching: ZL = Z0 for no reflection | rs485_core.c | `rs485_compute_reflection()` |
| T05 | Fail-safe biasing: Vdiff = Vcc × Rterm/(Rterm+2Rth) | rs485_core.c | `rs485_calculate_failsafe()` |
| T06 | CRC error detection: P_undetected ~ 2^(-n) | error_detection.c | `compute_residual_error_rate()` |
| T07 | Frame error rate: P_fe = 1-(1-BER)^bits | error_detection.c | `compute_frame_error_rate()` |
| T08 | BER from Q-factor: BER = 0.5×erfc(Q/sqrt(2)) | line_driver.c | `estimate_ber_from_q_factor()` |
| T09 | Critical length: L_crit = t_rise/(2×t_pd) | line_driver.c | `cable_segment_critical_length()` |
| T10 | RS-485 bus state distinctness | rs485_lean.lean | `bus_state_mark_ne_space` |

## L5: Algorithms/Methods (Complete ✅)

| ID | Algorithm | File | Complexity |
|----|----------|------|-----------|
| A01 | Modbus CRC-16 computation | fieldbus_protocol.c | O(n) |
| A02 | Parity generation (even/odd/mark/space) | uart_frame.c | O(n) |
| A03 | Majority voting (3-of-16 oversample) | uart_frame.c | O(1) |
| A04 | Modbus RTU frame building | fieldbus_protocol.c | O(n) |
| A05 | Auto-baud rate detection (min pulse) | auto_baud.c | O(n) |
| A06 | Auto-baud rate detection (histogram) | auto_baud.c | O(n) |
| A07 | Signal integrity overshoot/undershoot | line_driver.c | O(n) |
| A08 | CRC-8 Maxim (Dallas 1-Wire) | error_detection.c | O(n) |
| A09 | CRC-16-CCITT (XMODEM) | error_detection.c | O(n) |
| A10 | Fletcher-16 checksum | error_detection.c | O(n) |
| A11 | Burst error detection | error_detection.c | O(n) |
| A12 | Baud rate standard lookup | uart_frame.c | O(1) |

## L6: Canonical Problems (Complete ✅)

| ID | Problem | Solution | Example |
|----|---------|----------|---------|
| P01 | RS-485 multi-drop sensor network | `rs485_bus_init` + `rs485_bus_add_node` | ex1 |
| P02 | RS-232 link quality assessment | `rs232_assess_link_quality` | ex2 |
| P03 | Modbus RTU master-slave PLC read | `modbus_device_process_request` | ex3 |
| P04 | Eye diagram measurement | `rs485_measure_eye_diagram` | ex1 |
| P05 | Speed-distance tradeoff table | `rs485_generate_speed_distance_table` | ex1 |
| P06 | Auto-direction timing for half-duplex | `rs485_compute_auto_direction_timing` | src/rs485_core.c |
| P07 | Termination matching design | `rs485_compute_reflection` | ex1 |
| P08 | Fail-safe biasing design | `rs485_calculate_failsafe` | test_rs485.c |

## L7: Applications (Complete ✅ - 3+ applications)

| ID | Application | File | Domain |
|----|------------|------|--------|
| AP01 | Industrial PLC data acquisition (SCADA) | ex3_modbus_master.c | Industrial Automation |
| AP02 | Multi-sensor RS-485 network | ex1_rs485_multidrop.c | Factory Monitoring |
| AP03 | Console port link quality analysis | ex2_rs232_link.c | Industrial Maintenance |
| AP04 | Heavy industrial noise environment modeling | line_driver.c | EMC/EMI |
| AP05 | Auto-configuration for field devices | auto_baud.c | Plug-and-Play Fieldbus |

## L8: Advanced Topics (Partial ✅ - 3/5)

| ID | Topic | File | Status |
|----|-------|------|--------|
| AV01 | Noise environment characterization (IEC 61000) | line_driver.c | Implemented |
| AV02 | Multi-method auto-baud fusion | auto_baud.c | Implemented |
| AV03 | Error statistics and burst analysis | error_detection.c | Implemented |
| AV04 | Eye diagram Q-factor analysis | line_driver.c | Implemented |
| AV05 | Signal integrity (overshoot/ringback) | line_driver.c | Implemented |

## L9: Research Frontiers (Partial ✅ - documented)

| ID | Topic | Documentation | Status |
|----|-------|--------------|--------|
| RF01 | TSN (Time-Sensitive Networking) over serial | rs485_lean.lean (comment) | Documented |
| RF02 | Single-Pair Ethernet (10BASE-T1L) | course-alignment.md | Documented |
| RF03 | IO-Link wireless gateway | gap-report.md | Documented |
