# Course Alignment — mini-opic-ua

## Nine-School Curriculum Mapping

| School | Course | OPC UA Topics Covered | This Module |
|--------|--------|----------------------|-------------|
| **MIT** | 6.033 Computer System Engineering | Distributed systems, client-server architecture | Sessions, endpoints |
| **Stanford** | EE284 Introduction to Computer Networks | Binary protocols, message framing, security | Encoding, security |
| **Berkeley** | EE122 Introduction to Communication Networks | Protocol design, state machines | Session lifecycle |
| **Illinois** | ECE 438 Communication Networks | Industrial protocols, QoS | Subscription, PubSub |
| **Michigan** | EECS 461 Embedded Control Systems | CAN, industrial fieldbus, real-time | PubSub, sampling |
| **Georgia Tech** | ECE 6605 Information Theory | Data encoding efficiency | Binary encoding |
| **TU Munich** | Automation and Control Systems | IEC 62541, PLC communication | Full OPC UA stack |
| **ETH** | 227-0558 Robotics and Automation | Industrial IoT protocols | MQTT, PubSub |
| **清华** | 工业控制网络 (Industrial Control Networks) | OPC UA, Modbus, Profinet | Address space, browse |

## IEEE/IEC Standards Coverage

| Standard | Title | Coverage |
|----------|-------|----------|
| IEC 62541-1 | OPC UA Overview | Concepts documented |
| IEC 62541-2 | Security Model | L4, L5 (SHA-256, HMAC, AES, certs) |
| IEC 62541-3 | Address Space Model | L2, L3, L4 (nodes, refs, browse) |
| IEC 62541-4 | Services | L2, L5 (Read, Write, Browse, Session, Subscription) |
| IEC 62541-5 | Information Model | Type system definitions |
| IEC 62541-6 | Mappings | L3, L5 (binary encoding/decoding) |
| IEC 62541-14 | PubSub | L7, L8 (MQTT, aggregation) |
| ISO 22400-2 | Manufacturing KPIs | L7 (OEE calculation) |
| ISO 50001 | Energy Management | L7 (power factor, smart grid) |

## Prerequisites

- C programming (structs, unions, pointers, function pointers)
- Basic networking concepts (client-server, TCP)
- Basic cryptography concepts (hash functions, MAC, encryption)
- Graph theory basics (adjacency, traversal)
- Binary data representation (endianness, IEEE 754)
