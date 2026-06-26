# mini-modbus-can — Modbus RTU/TCP + CAN 2.0B + CANopen Protocol Stack

## Module Status: COMPLETE ✅

L1-L6: Complete | L7: Complete (6 applications) | L8: Partial (2/4) | L9: Partial (documented)

Total Score: 16/18

## Overview

Complete C implementation of three industrial fieldbus protocols:
- Modbus (RTU + TCP)
- CAN 2.0B
- CANopen (CiA 301)
- Modbus-to-CANopen Gateway

Includes Lean 4 formal verification of CRC, arbitration, and NMT state machine.

## Nine-Layer Knowledge Coverage

| Level | Name | Status |
|-------|------|--------|
| L1 | Definitions | Complete |
| L2 | Core Concepts | Complete |
| L3 | Math Structures | Complete |
| L4 | Fundamental Laws | Complete |
| L5 | Algorithms | Complete |
| L6 | Canonical Problems | Complete |
| L7 | Applications | Complete |
| L8 | Advanced Topics | Partial |
| L9 | Research Frontiers | Partial |

## Building

```
make all      # Build everything
make test     # Run all tests
make count    # Line count check
make audit    # Safety review
```

See docs/ for full knowledge-graph, coverage-report, gap-report, course-alignment, course-tree.
