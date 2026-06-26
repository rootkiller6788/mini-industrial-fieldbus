# Course Alignment -- mini-industrial-ethernet

## MIT
| Course | Topic | Coverage |
|--------|-------|----------|
| 6.003 Signal Processing | Shannon-Hartley theorem, Nyquist criterion | `ie_shannon_min_snr`, `ie_nyquist_check` |
| 6.450 Digital Communications | CRC error detection, GF(2) codes | `ie_crc32`, `ie_gf2_poly_mul` |
| 6.630 EM Waves | Transmission line theory for CAT6/6A | `ie_port_status_t` (PHY layer) |

## Stanford
| Course | Topic | Coverage |
|--------|-------|----------|
| EE102A Signal Processing | Digital filtering, clock recovery | PI clock servo `ptp_pi_servo_update` |
| EE359 Wireless Communications | Synchronization, timing advance | PTP BMCA, timestamp error analysis |

## Berkeley
| Course | Topic | Coverage |
|--------|-------|----------|
| EE123 Digital Signal Processing | Polynomial algebra, CRC-32 | `ie_gf2_poly_mod`, sliced CRC |
| EE117 Electromagnetics | Transmission line bandwidth, ISI | Nyquist check for Ethernet |

## Illinois
| Course | Topic | Coverage |
|--------|-------|----------|
| ECE 459 Communications | Industrial protocol design | CIP, Modbus framing |
| ECE 310 DSP | Signal encoding (4B5B, MLT-3) | Shannon-Hartley analysis |

## Michigan
| Course | Topic | Coverage |
|--------|-------|----------|
| EECS 411 Microwave Circuits | Ethernet PHY, eye diagrams | Link status, auto-negotiation |
| EECS 455 Communications | QoS, scheduling, network calculus | WFQ, CBS, strict priority |

## Georgia Tech
| Course | Topic | Coverage |
|--------|-------|----------|
| ECE 6601 Communication Networks | Protocol stacks, topology | EtherNet/IP, Modbus TCP stacks |
| ECE 6350 EM Theory | Signal propagation, cable models | Link delay, asymmetry analysis |

## TU Munich
| Course | Topic | Coverage |
|--------|-------|----------|
| High-Frequency Engineering | Ethernet PHY jitter budget | Link capability, port status |
| Communications | Real-time protocols | PROFINET IRT, MRP timing |

## ETH Zurich
| Course | Topic | Coverage |
|--------|-------|----------|
| 227-0436 Communications | Network calculus, guaranteed service | Arrival/service curves, delay bounds |
| 227-0455 EM Theory | Transmission lines, eye patterns | Cable length, propagation delay |

## Tsinghua
| Course | Topic | Coverage |
|--------|-------|----------|
| Signals and Systems | Fourier analysis of Ethernet signals | `ie_shannon_min_snr` |
| Communication Principles | Error detection codes | CRC-32/CRC-16 implementations |
| Electromagnetic Fields | Transmission lines for CAT6 | Link propagation delay model |
