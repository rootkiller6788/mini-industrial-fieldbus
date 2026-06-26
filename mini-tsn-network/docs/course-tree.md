# TSN Network — Course Tree (前置依赖树)

## Prerequisites

```
                     Mathematics
                    /     |     \
                   /      |      \
          Calculus    Linear    Graph
          (limits,    Algebra    Theory
           series)   (matrices)  (paths)
               \        |        /
                \       |       /
                 Network Calculus
                 (Min-Plus Algebra)
                       |
              +--------+--------+
              |                  |
         Ethernet            Real-Time
         (802.3,              Systems
          VLAN)            (Scheduling)
              |                  |
              +--------+--------+
                       |
                 Time-Sensitive
                  Networking
                  (IEEE 802.1)
                       |
         +---------+---+---+---------+
         |         |       |         |
      802.1AS   802.1Qbv 802.1CB  802.1Qav
      (gPTP)    (TAS)   (FRER)    (CBS)
         |         |       |         |
         +----+----+---+---+----+----+
              |               |
         Clock Sync      Traffic
         (PI servo,      Scheduling
          BMCA)          (GCL, credit)
              |               |
              +-------+-------+
                      |
               Industrial TSN
               Applications
              (Robot, Auto,
               Safety)
```

## Knowledge Dependencies (Bottom-Up)

### Layer 0: Prerequisites
- Ethernet framing (802.3), MAC addressing
- VLAN tagging (802.1Q), priority coding
- Basic queuing theory, graph theory
- Real-time scheduling (RM, EDF)

### Layer 1: TSN Foundations (L1-L2)
- TSN frame formats → `tsn_core.h`
- Traffic classes (0-7), gate states → `tsn_core.h`
- gPTP message types, clock model → `tsn_clock.h`
- Network calculus primitives → `tsn_core.h`

### Layer 2: Core Mechanisms (L3-L4)
- Min-plus convolution/deconvolution → `tsn_core.c`
- Two-way delay measurement → `tsn_clock.c`
- Credit evolution equation → `tsn_scheduler.c`
- Sequence number arithmetic → `tsn_redundancy.c`

### Layer 3: Algorithms (L5)
- Dijkstra/BFS path finding → `tsn_topology.c`
- BMCA comparison algorithm → `tsn_clock.c`
- GCL FFD synthesis → `tsn_scheduler.c`
- FRER individual recovery → `tsn_redundancy.c`

### Layer 4: System Integration (L6-L7)
- End-to-end stream admission → `tsn_stream.c`
- Multi-port schedule synthesis → `tsn_scheduler.c`
- Industrial robot control → `demo_tas_schedule.c`
- Automotive Ethernet → `demo_cbs.c`

### Layer 5: Advanced (L8-L9)
- Network calculus end-to-end delay → `tsn_core.c`
- SMT-based schedule verification → gap-report.md
- 6G/TSN convergence → gap-report.md
- AI schedule optimization → gap-report.md
