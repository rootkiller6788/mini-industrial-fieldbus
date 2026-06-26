# Course Tree — mini-opic-ua

## Dependency Graph

```
mini-opic-ua (OPC UA Industrial Fieldbus)
|
+-- [PREREQ] C Programming Fundamentals
|   +-- struct/union/enum definitions
|   +-- function pointers (callbacks for read_fn)
|   +-- dynamic memory (not used: static allocation)
|   +-- bitwise operations (encoding, crypto)
|
+-- [PREREQ] Data Structures
|   +-- Graphs (address space as directed multigraph)
|   +-- Queues (notification queue, circular buffer)
|   +-- Hash functions (NodeId hashing)
|   +-- Trees (hierarchical type system)
|
+-- [PREREQ] Computer Networks
|   +-- Client-server model
|   +-- Session management
|   +-- Binary protocols
|   +-- Little-endian encoding
|
+-- [PREREQ] Cryptography Basics
|   +-- Hash functions (SHA-256)
|   +-- Message Authentication Codes (HMAC)
|   +-- Symmetric encryption (AES-CTR)
|   +-- Certificate chains
|
+-- [CORE] mini-opic-ua (this module)
    |
    +-- L1: Type System (opicua_types.h/c)
    |   +-- NodeId, Variant, DataValue, StatusCode
    |   +-- QualifiedName, LocalizedText
    |   +-- Node, Reference, Endpoint
    |
    +-- L2: Address Space (opicua_address_space.h/c)
    |   +-- Graph representation
    |   +-- Node/Reference CRUD
    |   +-- Browse service (BFS)
    |   +-- Read/Write attributes
    |
    +-- L3: Session Management (opicua_session.h/c)
    |   +-- Session state machine
    |   +-- Authentication
    |   +-- Timeout management
    |
    +-- L4: Subscription (opicua_subscription.h/c)
    |   +-- Publish loop
    |   +-- Deadband filtering
    |   +-- Keep-alive/lifetime
    |
    +-- L5: Binary Encoding (opicua_encoding.h/c)
    |   +-- LE primitive encoding
    |   +-- NodeId 5-form encoding
    |   +-- Variant/DataValue encoding
    |
    +-- L6: Security (opicua_security.h/c)
    |   +-- SHA-256, HMAC-SHA256
    |   +-- AES-256-CTR
    |   +-- P_SHA256 key derivation
    |   +-- Certificate validation
    |
    +-- L7/L8: PubSub (opicua_pubsub.c)
        +-- Factory monitoring (ISO 22400)
        +-- Smart grid (ISO 50001)
        +-- MQTT transport (simulated)
        +-- Aggregation server
        +-- Historical data access
```

## Concept Dependencies (Forward)

This module enables understanding of:
- OPC UA client/server application development
- Industrial IoT (IIoT) system architecture
- SCADA/HMI integration patterns
- Industry 4.0 / Smart Manufacturing
- Field-level device communication (PLC, DCS)
- Energy management systems (ISO 50001)
- Manufacturing execution systems (ISO 22400)

## Research Frontiers (L9)

- OPC UA over TSN (Time-Sensitive Networking) — deterministic industrial Ethernet
- OPC UA FX (Field eXchange) — controller-to-controller communication
- Semantic OPC UA — ontology-based information models (AutomationML)
- AI/ML integration — anomaly detection on OPC UA telemetry streams
- Quantum-safe cryptography — post-quantum algorithms for OPC UA security
