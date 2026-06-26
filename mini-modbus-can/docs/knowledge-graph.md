# Knowledge Graph — mini-modbus-can

## L1: Definitions

| Entry | Type | Location |
|-------|------|----------|
| Modbus Function Codes (01-2B) | enum | include/modbus_core.h |
| Modbus Exception Codes (01-0B) | enum | include/modbus_core.h |
| Modbus Diagnostic Sub-Functions | enum | include/modbus_core.h |
| Modbus Data Model (4 tables) | enum | include/modbus_core.h |
| PDU / ADU Structures | struct | include/modbus_core.h |
| MBAP Header (TCP) | struct | include/modbus_core.h, modbus_tcp.h |
| RTU Frame Format | struct | include/modbus_rtu.h |
| RTU Baud Rates and Parity | enum | include/modbus_rtu.h |
| CAN Frame Types (4 types) | enum | include/can_core.h |
| CAN Identifier Formats (11/29-bit) | enum | include/can_core.h |
| CAN Error Types (5 types) | enum | include/can_core.h |
| CAN Error States (fault confinement) | enum | include/can_core.h |
| CAN Bit Timing Parameters | struct | include/can_core.h |
| CANopen COB-ID Ranges | macro | include/canopen.h |
| CANopen NMT States | enum | include/canopen.h |
| CANopen NMT Commands | enum | include/canopen.h |
| CANopen Object Dictionary Entry | struct | include/canopen.h |
| CANopen Data Types | enum | include/canopen.h |
| CANopen SDO Commands/Abort Codes | enum | include/canopen.h |
| CANopen PDO Comm/Mapping Parameters | struct | include/canopen.h |
| CANopen EMCY Codes | enum | include/canopen.h |
| CiA 402 Statusword/Controlword Bits | macro | include/canopen.h |
| Gateway Mapping Entry | struct | include/modbus_can_gateway.h |

## L2: Core Concepts

| Concept | Implementation |
|---------|---------------|
| Master-Slave Protocol Model | modbus_slave_t state machine |
| Modbus Addressing Model (4 tables) | modbus_addr_valid() |
| RTU Silent Interval Framing | modbus_rtu_rx_sm_process() |
| Modbus TCP Client/Server Model | modbus_tcp_client_t |
| CSMA/CR Arbitration (CAN) | can_arbitration() |
| Bit Stuffing (CAN) | can_bit_stuffing_overhead() |
| Fault Confinement (CAN) | can_update_error_counters() |
| CANopen NMT State Machine | co_nmt_process_command() |
| CANopen Producer-Consumer Model (PDO) | co_pdo_comm_param_t |
| CANopen Client-Server Model (SDO) | co_sdo_upload/download_expedited() |
| Heartbeat Protocol | co_heartbeat_generate() |
| Gateway Protocol Conversion | gw_mb_to_co_bridge() |

## L3: Mathematical Structures

| Structure | Implementation |
|-----------|---------------|
| CRC-16 (polynomial 0x8005/0xA001) | modbus_crc16() with full table |
| LRC (Longitudinal Redundancy Check) | modbus_lrc() |
| CRC-15 (CAN, polynomial 0x4599) | can_crc15() |
| Bit Stuffing Analysis | can_bit_stuffing_overhead() |
| COB-ID = FC << 7 | Node-ID | co_cob_id_compute() |
| Address Translation (Modbus ↔ CANopen) | gw_translate_mb_to_co() |
| Data Scaling (scale + offset) | gw_scale_value(), gw_unscale_value() |
| CAN Frame Bit Timing (TQ calculation) | can_bit_rate_from_timing() |

## L4: Fundamental Laws

| Law | Implementation |
|-----|---------------|
| Shannon-Hartley applied to RTU throughput | modbus_throughput_estimate() |
| RS-485 Bandwidth-Distance Product | modbus_rtu_max_cable_length() |
| RS-485 Unit Load Capacity | modbus_rtu_max_devices() |
| TCP/IP overhead analysis (Nagle) | modbus_tcp_throughput(), modbus_tcp_nagle_recommendation() |
| CAN Bus Length vs. Bit Rate | can_max_bus_length() |
| Propagation Segment Calculation | can_prop_seg_for_length() |
| CAN Frame Efficiency | can_effective_throughput() |

## L5: Algorithms/Methods

| Algorithm | Implementation |
|-----------|---------------|
| CRC-16 Table-Driven Computation | modbus_crc16() |
| PDU Construction/Parsing/Serialization | modbus_pdu_build/parse/serialize() |
| RTU Frame Assembly/CRC Validation | modbus_rtu_build_request/parse_frame() |
| RTU RX State Machine (silence detection) | modbus_rtu_rx_sm_process() |
| MBAP Header Construction/Parsing | modbus_tcp_build/parse/validate_mbap() |
| TCP ADU Serialization | modbus_tcp_serialize_adu() |
| CAN Frame Encoding/Decoding | can_encode_frame(), can_decode_frame() |
| CAN Error Counter Update Rules | can_update_error_counters() |
| Object Dictionary CRUD Operations | co_od_add/read/write/find_entry() |
| SDO Expedited Transfer | co_sdo_upload/download_expedited() |
| Gateway Engine (add/find/remove mapping) | gw_add/find/remove_mapping() |

## L6: Canonical Problems

| Problem | Implementation |
|---------|---------------|
| Read Holding Registers (FC 0x03) | modbus_read_holding_registers() |
| Write Single Coil (FC 0x05) | modbus_write_single_coil() |
| Write Multiple Registers (FC 0x10) | modbus_write_multiple_registers() |
| Write Single Register (FC 0x06) | modbus_write_single_register() |
| Mask Write Register (FC 0x16) | modbus_mask_write_register() |
| Read Coils (FC 0x01) | modbus_read_coils() |
| Request Dispatch (FC routing) | modbus_process_request() |
| End-to-End RTU Transaction | modbus_rtu_master_read_holding_regs() |
| End-to-End TCP Transaction | modbus_tcp_read_holding_regs() |
| CAN Arbitration (CSMA/CR) | can_arbitration() |
| CAN Priority Calculation | can_message_priority() |
| Fault Confinement (TEC/REC) | can_update_error_counters() |
| NMT Boot-up Sequence | co_nmt_bootup() |
| Heartbeat Generation | co_heartbeat_generate() |
| Gateway Bridge Transaction | gw_mb_to_co_bridge(), gw_co_to_mb_bridge() |
| Batch Polling | gw_poll_all_mb_to_co() |
| Gateway Diagnostics | gw_diagnostic_heartbeat_check() |

## L7: Applications

| Application | Implementation |
|-------------|---------------|
| Temperature Sensor Profile (Rosemount 248) | modbus_sensor_profile_temperature() |
| BACnet-to-Modbus Temperature Mapping | modbus_tcp_bacnet_temp_map() |
| CiA 401 I/O Device Profile (WAGO, Beckhoff) | co_profile_cia401_io_device() |
| CiA 402 Drive Profile (Bosch Rexroth, SEW) | co_profile_cia402_drive() |
| Factory Floor Integration (PLC→Servo) | gw_profile_factory_floor() |
| Building Automation (BMS↔CANopen sensors) | gw_profile_building_automation() |

## L8: Advanced Topics

| Topic | Implementation |
|-------|---------------|
| CAN FD Throughput Analysis | gw_canfd_improvement_factor() |
| CAN FD Recommendation Heuristic | gw_recommends_canfd() |

## L9: Research Frontiers

| Topic | Status |
|-------|--------|
| CAN XL Protocol | Documented, not implemented |
| OPC UA over Modbus/TCP | Documented, not implemented |
| Time-Sensitive Networking (TSN) for CAN | Documented, not implemented |
