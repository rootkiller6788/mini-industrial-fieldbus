# Course Alignment — mini-hart-wirelesshart
## Nine-School Curriculum Mapping

### MIT (Massachusetts Institute of Technology)
| Course | Topic | Coverage |
|--------|-------|----------|
| 6.003 Signals and Systems | FSK modulation, Goertzel DFT | hart_fsk.c |
| 6.450 Digital Communications | BER analysis, Shannon-Hartley for FSK | hart_fsk.c (ber_*) |
| 6.630 EM Waves | Friis path loss for wireless range | wireless_hart.c |
| 6.857 Network Security | AES-128, CCM* authenticated encryption | hart_security.c |

### Stanford University
| Course | Topic | Coverage |
|--------|-------|----------|
| EE102A Signal Processing | Goertzel algorithm, PLL demodulation | hart_fsk.c |
| EE359 Wireless Communications | IEEE 802.15.4 PHY, mesh networking | wireless_hart.c, wireless_mesh.c |
| EE247 Optical (relevance) | Signal modulation techniques | hart_fsk.c (CPFSK) |

### UC Berkeley
| Course | Topic | Coverage |
|--------|-------|----------|
| EE16A/B Circuits | 4-20 mA analog loop interfacing | hart_core.c |
| EE123 Digital Signal Processing | FSK demodulation, Goertzel | hart_fsk.c |
| EE122 Computer Networks | TDMA scheduling, mesh routing | wireless_mesh.c |

### University of Illinois
| Course | Topic | Coverage |
|--------|-------|----------|
| ECE 310 DSP | DFT/Goertzel for tone detection | hart_fsk.c |
| ECE 459 Communications | Digital modulation (FSK), BER | hart_fsk.c |
| ECE 428 Distributed Systems | Mesh network topology management | wireless_mesh.c |

### University of Michigan
| Course | Topic | Coverage |
|--------|-------|----------|
| EECS 351 DSP | Frequency estimation, Goertzel | hart_fsk.c |
| EECS 455 Communications | FSK modulation theory | hart_fsk.h (L3 math) |
| EECS 411 Microwave | Path loss, link budget | wireless_hart.c (Friis) |

### Georgia Tech
| Course | Topic | Coverage |
|--------|-------|----------|
| ECE 4270 DSP | Goertzel, PLL, timing recovery | hart_fsk.c |
| ECE 6601 Communications | Coded modulation, CRC | hart_security.c |
| ECE 6350 EM | Wireless propagation | wireless_hart.c |

### TU Munich
| Course | Topic | Coverage |
|--------|-------|----------|
| Signal Processing | FSK demodulation, filter design | hart_fsk.c |
| Communications Engineering | Industrial fieldbus protocols | hart_protocol.c |
| High-Frequency Engineering | 2.4 GHz antenna design (Friis) | wireless_hart.c |

### ETH Zurich
| Course | Topic | Coverage |
|--------|-------|----------|
| 227-0427 Signal Processing | Spectral estimation (Goertzel) | hart_fsk.c |
| 227-0436 Communications | Digital modulation in noisy channels | hart_fsk.c (BER) |
| 227-0455 EM Waves | Free-space path loss modeling | wireless_hart.c |

### Tsinghua University (清华)
| Course | Topic | Coverage |
|--------|-------|----------|
| 信号与系统 | FSK 调制解调, Goertzel 算法 | hart_fsk.c |
| 通信原理 | 数字调制, 误码率分析, CRC 校验 | hart_fsk.c, hart_security.c |
| 电磁场 | Friis 传输方程, 路径损耗 | wireless_hart.c |
| 数字信号处理 | 频率估计, PLL 锁相环 | hart_fsk.c |

## Textbook References
| Textbook | Author | Topics Covered |
|----------|--------|---------------|
| Digital Communications (5th ed.) | Proakis & Salehi (2008) | FSK modulation, BER (Ch 5) |
| Discrete-Time Signal Processing | Oppenheim & Schafer (2010) | Goertzel, PLL (Ch 10) |
| Antenna Theory (4th ed.) | Balanis (2016) | Friis equation (Ch 4) |
| Wireless Communications (2nd ed.) | Molisch (2011) | Path loss, mesh (Ch 4, 17) |
| Embedded Systems: RTOS for ARM | Valvano (2019) | Industrial protocols (Ch 11) |
| NIST FIPS 197 | NIST (2001) | AES-128 specification |
| IEC 62591:2016 | IEC | WirelessHART standard |
| HCF_SPEC-13 | FieldComm Group | HART protocol specification |
