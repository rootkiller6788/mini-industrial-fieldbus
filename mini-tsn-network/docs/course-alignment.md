# TSN Network — Course Alignment (九校课程映射)

## MIT
| Course | Topic | Module Coverage |
|--------|-------|----------------|
| 6.003 Signal Processing | Network calculus as signal flow | Min-plus convolution (tsn_core.c) |
| 6.450 Digital Communications | Synchronization, timing recovery | gPTP clock sync (tsn_clock.c) |
| 6.829 Computer Networks | QoS, scheduling, deterministic networks | TAS, CBS scheduling (tsn_scheduler.c) |

## Stanford
| Course | Topic | Module Coverage |
|--------|-------|----------------|
| EE284 Embedded Systems | Real-time networking, CAN→TSN migration | TSN stream configuration (tsn_stream.c) |
| EE359 Wireless Communications | Synchronization across wireless/wired | gPTP two-way measurement (tsn_clock.c) |
| CS244E Networked Systems | Deterministic networking | End-to-end admission control (tsn_stream.c) |

## UC Berkeley
| Course | Topic | Module Coverage |
|--------|-------|----------------|
| EE122 Introduction to Communication Networks | Scheduling discipline, QoS | CBS credit evolution (tsn_scheduler.c) |
| CS268 Computer Networks | Data center networking, TSN for HPC | Topology, path finding (tsn_topology.c) |

## Illinois (UIUC)
| Course | Topic | Module Coverage |
|--------|-------|----------------|
| ECE 438 Communication Networks | Network calculus, QoS analysis | Delay bound theorem (tsn_core.c) |
| ECE 435 Computer Networking Lab | Real-time networking | TAS schedule synthesis (tsn_scheduler.c) |

## Michigan
| Course | Topic | Module Coverage |
|--------|-------|----------------|
| EECS 489 Computer Networks | Industrial Ethernet, TSN | FRER redundancy (tsn_redundancy.c) |
| EECS 461 Embedded Control | Real-time control over networks | Closed-loop control streams (demo_tas_schedule.c) |

## Georgia Tech
| Course | Topic | Module Coverage |
|--------|-------|----------------|
| ECE 6607 Computer Networks | QoS architectures | SRP/802.1Qat (tsn_stream.c) |
| ECE 6100 Advanced Computer Networks | Deterministic Ethernet | Network calculus for TSN (tsn_core.c) |

## TU Munich
| Course | Topic | Module Coverage |
|--------|-------|----------------|
| IN2326 Kommunikationsnetze | TSN, industrial communication | Full TSN stack alignment |
| EI7406 Industrial Ethernet | PROFINET, TSN integration | Stream reservation, admission control |

## ETH Zurich
| Course | Topic | Module Coverage |
|--------|-------|----------------|
| 227-0558-00L Network Security | TSN security, gPTP authentication | Documented in gap-report.md |
| 227-0575-00L Advanced Topics in Communication Networks | Deterministic networking | Network calculus (tsn_core.c, tsn_lean.lean) |

## Tsinghua (清华)
| Course | Topic | Module Coverage |
|--------|-------|----------------|
| 通信原理 (Communication Principles) | Timing, synchronization | gPTP BMCA (tsn_clock.c) |
| 计算机网络 (Computer Networks) | QoS, scheduling, VLAN | TSN frame processing (tsn_core.c) |
| 工业控制网络 (Industrial Control Networks) | Fieldbus evolution to TSN | Full module alignment |
