# Knowledge Graph — mini-opic-ua (OPC UA Industrial Fieldbus)

## L1: Definitions (Complete)

| # | Concept | Type | File |
|---|---------|------|------|
| 1 | NodeId (numeric, string, GUID, opaque) | typedef | include/opicua_types.h |
| 2 | NodeClass (8 types) | enum | include/opicua_types.h |
| 3 | StatusCode (severity + code + flags) | typedef (uint32) | include/opicua_types.h |
| 4 | Variant (tagged union, 25 built-in types) | struct | include/opicua_types.h |
| 5 | DataValue (value + status + timestamps) | struct | include/opicua_types.h |
| 6 | QualifiedName (namespace + name) | struct | include/opicua_types.h |
| 7 | LocalizedText (locale + text) | struct | include/opicua_types.h |
| 8 | Reference (source -> target + type) | struct | include/opicua_types.h |
| 9 | Node (NodeId + class + attributes + refs) | struct | include/opicua_types.h |
| 10 | SecurityPolicy, MessageSecurityMode | enum | include/opicua_types.h |
| 11 | UserTokenType | enum | include/opicua_types.h |
| 12 | ApplicationDescription | struct | include/opicua_types.h |
| 13 | EndpointDescription | struct | include/opicua_types.h |
| 14 | MonitoredItem | struct | include/opicua_subscription.h |
| 15 | Subscription | struct | include/opicua_subscription.h |
| 16 | Session (id, state, timeout, auth) | struct | include/opicua_session.h |
| 17 | SecureChannel (keys, IVs, mode) | struct | include/opicua_security.h |
| 18 | Certificate (thumbprint, validity) | struct | include/opicua_security.h |
| 19 | BrowseDescription/BrowseResult | struct | include/opicua_address_space.h |
| 20 | ReadValueId/WriteValue | struct | include/opicua_address_space.h |

## L2: Core Concepts (Complete)

| # | Concept | Implementation |
|---|---------|---------------|
| 1 | Address Space as directed multigraph | src/opicua_address_space.c |
| 2 | Node CRUD operations | src/opicua_address_space.c |
| 3 | Reference management | src/opicua_address_space.c |
| 4 | Browse service (BFS-based) | src/opicua_address_space.c |
| 5 | Read/Write attribute service | src/opicua_address_space.c |
| 6 | Session lifecycle state machine | src/opicua_session.c |
| 7 | Client authentication (CreateSession, ActivateSession) | src/opicua_session.c |
| 8 | Subscription with publishing loop | src/opicua_subscription.c |
| 9 | MonitoredItem with sampling | src/opicua_subscription.c |
| 10 | NotificationMessage generation | src/opicua_subscription.c |
| 11 | Secure channel encryption/signing | src/opicua_security.c |
| 12 | Binary encoding protocol | src/opicua_encoding.c |
| 13 | PubSub writer groups & datasets | src/opicua_pubsub.c |
| 14 | Endpoint discovery | src/opicua_session.c |

## L3: Mathematical Structures (Complete)

| # | Structure | Implementation |
|---|-----------|---------------|
| 1 | Graph adjacency list (address space) | src/opicua_address_space.c |
| 2 | Hierarchical traversal (children, ancestors) | src/opicua_address_space.c |
| 3 | BFS for Browse service | src/opicua_address_space.c |
| 4 | DFS for node-class filtering | src/opicua_address_space.c |
| 5 | Deadband filtering algebra (absolute, percent) | src/opicua_subscription.c |
| 6 | Notification queue (FIFO with discard policy) | src/opicua_subscription.c |
| 7 | Circular buffer for historical data | src/opicua_pubsub.c |
| 8 | IEEE 754 float/double bit-level encoding | src/opicua_encoding.c |
| 9 | Galois field GF(2^8) operations for AES | src/opicua_security.c |
| 10 | Merkle-Damgard construction (SHA-256) | src/opicua_security.c |

## L4: Fundamental Laws/Theorems (Complete)

| # | Law/Theorem | Verification |
|---|-------------|-------------|
| 1 | Reference type constraint model | opicua_address_space_validate_reference_type() |
| 2 | Session timeout invariant | opicua_session_is_valid() |
| 3 | Sampling theorem for subscriptions | opicua_subscription_publish() |
| 4 | NodeId encoding rules (5 forms) | src/opicua_encoding.c |
| 5 | P_SHA256 key derivation | opicua_p_sha256() |
| 6 | Certificate chain validation | opicua_cert_validate_chain() |
| 7 | Session uniqueness invariant | opicua_server_create_session() |
| 8 | Variant type safety (encoding mask) | src/opicua_encoding.c |
| 9 | String encoding: int32 length + UTF-8 | src/opicua_encoding.c |
| 10 | DataValue encoding mask rules | src/opicua_encoding.c |

## L5: Algorithms/Methods (Complete)

| # | Algorithm | Complexity | File |
|---|-----------|------------|------|
| 1 | Browse (BFS with subtype filtering) | O(V+E*R) | src/opicua_address_space.c |
| 2 | Subtype check (recursive HasSubtype) | O(D) | src/opicua_address_space.c |
| 3 | NodeId hash (Jenkins OAAT) | O(n) | src/opicua_types.c |
| 4 | Deadband filter (absolute/percent) | O(1) | src/opicua_subscription.c |
| 5 | Publish loop (sampling + filtering) | O(S*M) | src/opicua_subscription.c |
| 6 | LE integer encode/decode | O(1) per type | src/opicua_encoding.c |
| 7 | NodeId encode/decode (5 forms) | O(n) | src/opicua_encoding.c |
| 8 | Variant encode/decode | O(n) | src/opicua_encoding.c |
| 9 | SHA-256 (Merkle-Damgard) | O(N) | src/opicua_security.c |
| 10 | HMAC-SHA256 (RFC 2104) | O(N) | src/opicua_security.c |
| 11 | AES-256-CTR encrypt/decrypt | O(N) | src/opicua_security.c |
| 12 | P_SHA256 key derivation | O(L) | src/opicua_security.c |
| 13 | Certificate chain walk | O(C*R) | src/opicua_security.c |
| 14 | OEE computation (ISO 22400) | O(1) | src/opicua_pubsub.c |
| 15 | Power factor computation | O(1) | src/opicua_pubsub.c |

## L6: Canonical Problems (Complete)

| # | Problem | Solution |
|---|---------|----------|
| 1 | Build OPC UA address space | examples/example_server.c |
| 2 | Client-server session handshake | tests/test_all.c, src/opicua_session.c |
| 3 | Browse + read values from server | examples/example_server.c |
| 4 | Subscription with monitored items | tests/test_all.c |
| 5 | Binary encode/decode round-trip | tests/test_all.c |
| 6 | Secure channel sign/verify | tests/test_all.c |
| 7 | Factory KPI computation (ISO 22400) | examples/example_factory.c |

## L7: Applications (Complete — 3 applications)

| # | Application | File |
|---|-------------|------|
| 1 | Factory production line monitoring (Toyota, ISO 22400) | examples/example_factory.c, src/opicua_pubsub.c |
| 2 | Smart grid energy monitoring (ISO 50001) | examples/example_energy.c, src/opicua_pubsub.c |
| 3 | OPC UA server with session management | examples/example_server.c |

## L8: Advanced Topics (Partial — 3/5 implemented)

| # | Topic | Implementation |
|---|-------|---------------|
| 1 | PubSub over MQTT (IEC 62541-14) | src/opicua_pubsub.c (opicua_pubsub_publish_mqtt) |
| 2 | Aggregation server (multi-source) | src/opicua_pubsub.c (opicua_aggregation_server_t) |
| 3 | Historical data access (circular buffer) | src/opicua_pubsub.c (opicua_aggregation_query_history) |
| 4 | Time-Sensitive Networking (TSN) integration | (documented, not implemented) |
| 5 | OPC UA over WebSocket transport | (documented, not implemented) |

## L9: Research Frontiers (Partial — documented)

| # | Topic | Status |
|---|-------|--------|
| 1 | OPC UA over TSN for deterministic networking | Documented |
| 2 | AI/ML anomaly detection on OPC UA data streams | Documented |
| 3 | Semantic OPC UA (ontology-based information models) | Documented |
| 4 | OPC UA FX (Field eXchange) for controller-to-controller | Documented |
| 5 | Quantum-safe cryptography for OPC UA security | Documented |
