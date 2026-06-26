#ifndef ETHERCAT_PROFINET_H
#define ETHERCAT_PROFINET_H

/**
 * @file    ethercat_profinet.h
 * @brief   Industrial Real-Time Ethernet Fieldbus: EtherCAT + PROFINET
 *
 * Covers two dominant IEC 61158 industrial Ethernet protocols:
 *
 * EtherCAT (Ethernet for Control Automation Technology):
 *   - Developed by Beckhoff Automation (2003)
 *   - IEC 61158 Type 12
 *   - "Processing on the fly" — frame modified as it passes through slaves
 *   - Distributed Clocks (DC) for sub-microsecond synchronization
 *   - Process Data Object (PDO) for cyclic I/O
 *   - Service Data Object (SDO) for acyclic configuration (CoE)
 *   - FSoE (Functional Safety over EtherCAT), SIL 3 per IEC 61508
 *
 * PROFINET (Process Field Network):
 *   - Developed by Siemens and Profibus User Organization (PNO)
 *   - IEC 61158 Type 10, IEC 61784 CPF 3
 *   - RT (Real-Time) with VLAN priority tagging, < 1 ms cycle
 *   - IRT (Isochronous Real-Time) with TDMA, 31.25 us cycle
 *   - DCP (Discovery and Configuration Protocol) for commissioning
 *   - PROFIsafe for functional safety, SIL 3 per IEC 61784-3-3
 *   - MRP (Media Redundancy Protocol), recovery < 200 ms
 *
 * Knowledge Coverage:
 *   L1 (Definitions):     Frame formats, device models, state enums, struct types
 *   L2 (Core Concepts):   Datagram chaining, FMMU mapping, sync managers, VLAN priority
 *   L3 (Math Structures): Network timing models, topology graphs, error statistics
 *   L4 (Fundamental Laws): Shannon-Hartley capacity, Liu-Layland schedulability
 *   L5 (Algorithms):       Bus scan state machine, DCP discovery, SII parser, CRC32/16
 *   L6 (Canonical Problems): Frame construction/parsing, state transitions, watchdog
 *   L7 (Applications):     FSoE/PROFIsafe safety, Boeing 787, Tesla factory, Detroit auto
 *   L8 (Advanced Topics):  MRP ring redundancy, Girvan-Newman critical links, Lyapunov
 *   L9 (Research):         Documented in knowledge-graph.md
 *
 * Reference:
 *   - ETG.1000.1-6 (EtherCAT Specification), Beckhoff Automation
 *   - IEC 61158 Type 10, 12 (Industrial Communication Networks)
 *   - IEC 61784-3-3 (PROFIsafe), IEC 61508 (Functional Safety)
 *   - Rostan, M. (2008) "EtherCAT enabled Advanced Control Architecture", IEEE ETFA
 *   - Jasperneite, J. et al. (2007) "Performance of PROFINET IRT", IEEE ETFA
 *   - Prytz, G. (2007) "A performance analysis of EtherCAT and PROFINET IRT", IEEE ETFA
 */

#include <stddef.h>
#include <stdint.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * L1: EtherCAT Datagram Types
 * Reference: ETG.1000.4 Section 4.3 (Datagram Description)
 * ========================================================================= */
typedef enum {
    EC_DATAGRAM_TYPE_NOP=0, EC_DATAGRAM_TYPE_APRD=1, EC_DATAGRAM_TYPE_APWR=2,
    EC_DATAGRAM_TYPE_APRW=3, EC_DATAGRAM_TYPE_FPRD=4, EC_DATAGRAM_TYPE_FPWR=5,
    EC_DATAGRAM_TYPE_FPRW=6, EC_DATAGRAM_TYPE_BRD=7, EC_DATAGRAM_TYPE_BWR=8,
    EC_DATAGRAM_TYPE_BRW=9, EC_DATAGRAM_TYPE_LRD=10, EC_DATAGRAM_TYPE_LWR=11,
    EC_DATAGRAM_TYPE_LRW=12, EC_DATAGRAM_TYPE_ARMW=13, EC_DATAGRAM_TYPE_FRMW=14
} ec_datagram_type_t;

typedef struct { uint8_t cmd,idx; uint16_t address; uint8_t address_hi; uint16_t length,circulating,more_ethercat,irq; } ec_datagram_header_t;
typedef struct { ec_datagram_header_t header; uint16_t working_counter; uint8_t *data; size_t data_capacity,data_length; } ec_datagram_t;
typedef struct { uint8_t dst_mac[6],src_mac[6]; uint16_t ethertype; uint8_t ec_header_length,ec_reserved; ec_datagram_t *datagrams; size_t num_datagrams,max_datagrams; uint32_t fcs; } ec_frame_t;

typedef struct { uint16_t physical_start_addr,length; uint8_t control_byte,status_byte,enable,watchdog_mode; uint16_t watchdog_trigger; uint32_t event_mask; } ec_sync_manager_t;
typedef struct { uint32_t logical_start; uint16_t length; uint8_t logical_start_bit,logical_stop_bit,type,active; uint16_t physical_start; uint8_t physical_start_bit; } ec_fmmu_t;
typedef struct { uint16_t index; uint8_t subindex,bit_length; uint16_t offset; const char *name; } ec_pdo_entry_t;

typedef struct {
    uint16_t ring_position,configured_addr; uint32_t vendor_id,product_code,revision,serial_number;
    ec_sync_manager_t sync_managers[16]; uint8_t num_sync_managers;
    ec_fmmu_t *fmmus; size_t num_fmmus; ec_pdo_entry_t *rx_pdo_entries,*tx_pdo_entries;
    size_t num_rx_pdo_entries,num_tx_pdo_entries; uint16_t rx_mailbox_offset,rx_mailbox_size,tx_mailbox_offset,tx_mailbox_size;
    uint8_t dc_supported; uint32_t dc_receive_time; int32_t dc_system_time_diff; uint32_t dc_delay;
    uint8_t al_status; uint16_t al_status_code; uint16_t *sii_image; size_t sii_size_words;
} ec_slave_config_t;

typedef struct { uint32_t cycle_time_ns,dc_reference_cycle; int32_t max_jitter_ns; uint8_t num_slaves,redundancy_enabled,dc_enabled,fsoe_enabled; } ec_master_config_t;
typedef struct { ec_master_config_t config; ec_slave_config_t *slaves; size_t num_slaves; uint8_t al_state_requested,al_state_current; uint64_t cycle_counter; int64_t dc_ref_time; uint32_t frame_error_count,wkc_error_count,lost_frame_count; double jitter_measured_ns,jitter_max_ns,jitter_mean_ns; } ec_master_t;

typedef enum { PN_ETHERTYPE=0x8892, PN_FRAMEID_PTCP_SYNC=0x0020, PN_FRAMEID_PTCP_FOLLOWUP=0x0021, PN_FRAMEID_RTC_1=0x8000, PN_FRAMEID_RTC_2=0x8001, PN_FRAMEID_RTC_3=0x8002, PN_FRAMEID_ALARM_HIGH=0xFC01, PN_FRAMEID_ALARM_LOW=0xFE01, PN_FRAMEID_DCP_IDENTIFY=0xFEFE, PN_FRAMEID_DCP_HELLO=0xFEFF, PN_FRAMEID_DCP_GETSET=0xFEFD } pn_frame_id_t;
typedef struct { uint8_t dst_mac[6],src_mac[6]; uint16_t vlan_tpid,vlan_tci,ethertype,frame_id; } pn_rt_header_t;
typedef struct { uint16_t cycle_counter; uint8_t data_status,transfer_status; } pn_data_status_t;
typedef struct { uint16_t slot,subslot,data_length; uint8_t *data; pn_data_status_t io_ps; } pn_io_data_object_t;

typedef enum { PN_CC_A=0, PN_CC_B=1, PN_CC_C=2, PN_CC_D=3 } pn_conformance_class_t;
typedef enum { PN_ROLE_IO_CONTROLLER=0, PN_ROLE_IO_DEVICE=1, PN_ROLE_IO_SUPERVISOR=2 } pn_device_role_t;
typedef struct { char tag_function[32],tag_location[32],installation_date[16],descriptor[54],signature[54]; uint16_t revision_counter,profile_id,profile_specific_type; uint8_t im_version_major,im_version_minor; } pn_im_data_t;
typedef struct { char station_name[256]; uint8_t mac_addr[6],ip_addr[4],subnet_mask[4],gateway[4]; pn_device_role_t role; pn_conformance_class_t cc; uint16_t vendor_id,device_id; char device_type[32],order_id[20],serial_number[16]; pn_im_data_t im_data; uint16_t api,num_slots,*slot_ids; uint32_t send_clock_factor; uint16_t reduction_ratio,watchdog_factor; uint32_t data_hold_ms; uint8_t mrp_domain_id[16],mrp_role; uint32_t mrp_recovery_time_ms; uint16_t ar_state; uint8_t device_state; } pn_device_t;
typedef struct { uint16_t ar_uuid[16],session_key,cr_input_id,cr_output_id,send_clock,frame_id_input,frame_id_output; uint8_t *input_data,*output_data; size_t input_length,output_length; pn_data_status_t data_status; uint8_t established; } pn_connection_t;

typedef struct { uint64_t system_time; int32_t offset_ns; uint32_t delay_ns,drift_ppm; uint8_t sync_active,is_reference_clock; uint32_t sync_cycle_ns,sync0_shift_ns,sync1_shift_ns; } ec_dc_config_t;
typedef struct { uint64_t ptp_tx_timestamp_ns,ptp_rx_timestamp_ns,pdelay_req_tx_ns,pdelay_req_rx_ns,pdelay_resp_tx_ns,pdelay_resp_rx_ns; int64_t offset_from_master; uint32_t mean_path_delay_ns; uint16_t ptcp_sequence_id,ptcp_domain_number; uint8_t ptcp_state; } pn_ptcp_t;

typedef enum { EC_AL_STATE_INIT=1, EC_AL_STATE_PREOP=2, EC_AL_STATE_BOOTSTRAP=3, EC_AL_STATE_SAFEOP=4, EC_AL_STATE_OP=8 } ec_al_state_t;
typedef struct { ec_al_state_t requested,current; uint16_t error_code; uint8_t transition_active; uint32_t timeout_ms; } ec_state_machine_t;
typedef enum { PN_STATE_NO_DEVICE_NAME=0, PN_STATE_WAIT_FOR_CONNECT=1, PN_STATE_CONNECTED=2, PN_STATE_ERROR=3 } pn_device_state_t;

typedef enum { COE_OD_DEVICE_TYPE=0x1000, COE_OD_ERROR_REGISTER=0x1001, COE_OD_IDENTITY_OBJECT=0x1018, COE_OD_SYNC_MANAGER_CHANNEL=0x1C00, COE_OD_RXPDO_MAPPING=0x1600, COE_OD_TXPDO_MAPPING=0x1A00, COE_OD_DC_SYSTEM_TIME=0x0910, COE_OD_DC_CYCLE_TIME=0x09A0, COE_OD_DC_SYNC_ACTIVATE=0x0981 } coe_od_index_t;
typedef struct { uint8_t sdo_command; uint16_t index; uint8_t subindex,transfer_type,abort_code; uint32_t data_value; uint8_t *data_blob; size_t blob_length; } coe_sdo_t;
typedef struct { uint16_t error_code; uint8_t error_register,manufacturer_err[5]; } coe_emergency_t;

typedef struct { uint32_t total_cycle_ns,master_processing_ns,frame_tx_ns,per_slave_delay_ns,propagation_delay_ns,num_slaves,datagram_overhead_ns,margin_ns; } ec_cycle_time_model_t;
typedef struct { double jitter_mean_ns,jitter_stddev_ns,jitter_min_ns,jitter_max_ns,jitter_pk_pk_ns,jitter_rms_ns; uint32_t num_samples; double *sample_buffer; size_t buffer_size,write_index; } ec_jitter_stats_t;
typedef struct { uint16_t node_id,parent_node_id,depth; uint8_t mac_addr[6],port_count,port_states[8],device_type,ring_redundancy; uint32_t cable_delay_ns[8],processing_delay_ns; double link_quality[8]; } ec_topology_node_t;
typedef struct { ec_topology_node_t *nodes; size_t max_nodes,num_nodes; uint8_t topology_type; uint32_t total_cable_length_m,max_depth; double total_propagation_delay_ns; } ec_topology_t;
typedef struct { uint64_t total_frames_sent,total_frames_received,crc_errors,working_counter_errors,lost_frames,late_frames; double ber_estimated,fer_estimated,packet_loss_rate; } ec_error_stats_t;

typedef struct { uint32_t max_latency_ns,min_latency_ns,mean_latency_ns,deadline_ns; uint8_t deadline_met; double utilization; uint32_t jitter_margin_ns,cummulative_forwarding_ns; } ec_latency_model_t;
typedef struct { double bandwidth_hz,snr_db,capacity_bps,actual_rate_bps,attenuation_db,ber_theoretical; uint32_t cable_length_m; uint8_t cable_type; } ec_phy_channel_t;

typedef struct { uint16_t ring_position,configured_addr; uint32_t vendor_id,product_code,revision,serial_number; uint8_t al_state,dc_supported,has_mailbox; uint16_t rx_mailbox_size,tx_mailbox_size; } ec_scan_entry_t;
typedef struct { ec_scan_entry_t *entries; size_t max_entries,num_found; uint32_t scan_duration_ns; } ec_scan_results_t;
typedef struct { uint8_t mac_addr[6],ip_addr[4],ip_mask[4],ip_gateway[4],device_role,conformance_class; char name_of_station[256],device_type[32]; uint16_t vendor_id,device_id; } pn_scan_entry_t;
typedef struct { pn_scan_entry_t *entries; size_t max_entries,num_found; } pn_scan_results_t;

typedef struct { uint8_t *frame_buffer; size_t buffer_capacity,frame_length; uint16_t ethertype; ec_datagram_t *datagrams; size_t num_datagrams,max_datagrams; uint32_t fcs; uint8_t fcs_valid; } ec_frame_buffer_t;

typedef struct { uint8_t fsoe_command,fsoe_reserved,fsoe_conn_valid; uint16_t fsoe_connection_id,fsoe_watchdog_ms,fsoe_crc; uint8_t *fsoe_safety_data; size_t fsoe_data_length; } fsoe_frame_t;
typedef struct { uint8_t ps_command,ps_cons_number,ps_sil_level; uint32_t ps_crc,ps_f_parameter; uint8_t *ps_safety_data; size_t ps_data_length; } profisafe_frame_t;
typedef struct { uint16_t mrp_domain_uuid[8],mrp_interval_ms; uint8_t mrp_sa[6],mrp_ring_state,mrp_node_state; uint32_t mrp_recovery_time_ms,mrp_test_rx_count,mrp_test_tx_count,mrp_ring_open_count; } ec_mrp_config_t;
typedef enum { EC_REDUNDANCY_NONE=0, EC_REDUNDANCY_CABLE=1, EC_REDUNDANCY_DUAL_NIC=2, EC_REDUNDANCY_RING=3 } ec_redundancy_mode_t;
typedef struct { ec_redundancy_mode_t mode; uint8_t primary_port_active,backup_port_active,cable_primary_ok,cable_backup_ok; uint32_t failover_time_ns,frames_lost_on_failover; } ec_redundancy_state_t;

/* Core API */
int ec_master_init(const ec_master_config_t *cfg, ec_master_t *master);
void ec_master_free(ec_master_t *master);
int ec_slave_config_from_sii(const uint16_t *sii_image, size_t sii_words, ec_slave_config_t *slave);
void ec_slave_config_free(ec_slave_config_t *slave);
int ec_datagram_init(ec_datagram_t *dg, size_t max_data_len);
void ec_datagram_free(ec_datagram_t *dg);
int ec_datagram_set(ec_datagram_t *dg, ec_datagram_type_t type, uint16_t address, uint16_t offset, const uint8_t *data, size_t data_len);
int ec_datagram_parse(const uint8_t *buf, size_t buf_len, ec_datagram_t *dg_out, size_t *consumed);
void ec_datagram_header_encode(const ec_datagram_header_t *hdr, uint8_t *buf);
void ec_datagram_header_decode(const uint8_t *buf, ec_datagram_header_t *hdr);
int ec_frame_init(ec_frame_buffer_t *fb, size_t max_size, size_t max_dgs);
void ec_frame_free(ec_frame_buffer_t *fb);
int ec_frame_add_datagram(ec_frame_buffer_t *fb, const ec_datagram_t *dg);
int ec_frame_build(ec_frame_buffer_t *fb, const uint8_t *dst_mac, const uint8_t *src_mac);
int ec_frame_validate(const ec_frame_buffer_t *fb);
int ec_frame_fcs_compute(const uint8_t *data, size_t len, uint32_t *fcs_out);
int ec_process_on_the_fly(const uint8_t *frame, size_t frame_len, ec_slave_config_t *slave, uint8_t *output_frame, size_t *output_len, uint16_t *wkc_out);
int pn_device_init(pn_device_t *dev, const char *station_name, const uint8_t *mac, pn_device_role_t role, pn_conformance_class_t cc);
void pn_device_free(pn_device_t *dev);
int pn_device_set_ip(pn_device_t *dev, const uint8_t *ip, const uint8_t *mask, const uint8_t *gateway);
int pn_rt_frame_build(const uint8_t *dst_mac, const uint8_t *src_mac, uint16_t frame_id, const uint8_t *io_data, size_t io_len, uint16_t cycle_counter, uint8_t *frame_out, size_t *frame_len, size_t max_frame_len);
int pn_rt_frame_parse(const uint8_t *frame, size_t frame_len, pn_rt_header_t *header_out, uint8_t *io_data, size_t *io_len, size_t max_io_len, pn_data_status_t *status_out);
int pn_dcp_identify_request(uint8_t *frame_out, size_t *frame_len, size_t max_len, const uint8_t *src_mac);
int pn_dcp_identify_response_parse(const uint8_t *frame, size_t frame_len, pn_scan_entry_t *entry);
int pn_dcp_set_ip_request(uint8_t *frame_out, size_t *frame_len, size_t max_len, const uint8_t *src_mac, const uint8_t *target_mac, const uint8_t *ip, const uint8_t *mask, const uint8_t *gateway);
int ec_dc_measure_delay(ec_master_t *master, size_t slave_idx, uint32_t *delay_ns_out);
int ec_dc_compute_offset(const ec_master_t *master, size_t slave_idx, int32_t *offset_ns_out);
int ec_cycle_time_calc(const ec_master_config_t *master_cfg, size_t num_slaves, uint32_t data_per_slave_bytes, ec_cycle_time_model_t *model);
void ec_jitter_stats_init(ec_jitter_stats_t *stats, size_t buffer_size);
void ec_jitter_stats_update(ec_jitter_stats_t *stats, double new_jitter_ns);
void ec_jitter_stats_report(const ec_jitter_stats_t *stats, double *mean, double *stddev, double *pk_pk, double *rms);
void ec_jitter_stats_free(ec_jitter_stats_t *stats);
int ec_latency_evaluate(const ec_cycle_time_model_t *cycle_model, const ec_jitter_stats_t *jitter, ec_latency_model_t *latency);
int pn_ptcp_sync_step(pn_ptcp_t *ptcp, uint64_t sync_tx_ns, uint64_t sync_rx_ns, uint64_t pdelay_req_tx_ns, uint64_t pdelay_req_rx_ns, uint64_t pdelay_resp_tx_ns, uint64_t pdelay_resp_rx_ns);
int ec_al_state_transition(ec_slave_config_t *slave, ec_al_state_t target, ec_state_machine_t *sm);
int ec_al_transition_allowed(ec_al_state_t from, ec_al_state_t to);
int ec_al_can_exchange_pdo(ec_al_state_t state);
int pn_state_transition(pn_device_t *dev, pn_device_state_t target);
int pn_is_connected(const pn_device_t *dev);
int ec_topology_init(ec_topology_t *topo, size_t max_nodes);
void ec_topology_free(ec_topology_t *topo);
int ec_topology_add_node(ec_topology_t *topo, const ec_topology_node_t *node);
int ec_topology_detect_type(ec_topology_t *topo);
int ec_topology_compute_delay(ec_topology_t *topo);
int ec_topology_find_ring(ec_topology_t *topo, uint16_t *ring_nodes, size_t *ring_count, size_t max_ring);
int ec_topology_compute_depth(ec_topology_t *topo, uint16_t master_id);
void ec_error_stats_init(ec_error_stats_t *stats);
void ec_error_stats_update(ec_error_stats_t *stats, int crc_ok, int wkc_ok, int lost, int late);
double ec_error_stats_ber_estimate(const ec_error_stats_t *stats, size_t bits_per_frame);
int fsoe_frame_build(uint8_t cmd, uint16_t conn_id, const uint8_t *safety_data, size_t data_len, fsoe_frame_t *frame);
int fsoe_frame_validate(const fsoe_frame_t *frame);
int profisafe_frame_build(uint8_t ps_cmd, uint8_t cons_number, const uint8_t *safety_data, size_t data_len, uint32_t f_parameter, uint8_t sil_level, profisafe_frame_t *frame);
int profisafe_frame_validate(const profisafe_frame_t *frame);
int profisafe_watchdog_check(const profisafe_frame_t *frame, uint32_t last_valid_timestamp_ms, uint32_t current_timestamp_ms, uint32_t *elapsed_ms);
double ec_phy_capacity(double bandwidth_hz, double snr_db);
double ec_phy_ber(double snr_db, const char *modulation);
double ec_cable_attenuation(double frequency_mhz, double length_m, const char *cable_type);
double ec_max_cable_length(double rate_mbps, double snr_db, const char *cable_type);
void ec_bus_scan_simulate(ec_scan_results_t *results, size_t num_slaves, const uint32_t *vendor_ids, const uint32_t *product_codes, const uint32_t *revisions, const uint32_t *serial_numbers);
void ec_mrp_init(ec_mrp_config_t *mrp, const uint8_t *ring_manager_mac, uint16_t interval_ms);
int ec_mrp_ring_close(ec_mrp_config_t *mrp);
int ec_mrp_ring_open(ec_mrp_config_t *mrp);
int ec_mrp_test_frame_needed(const ec_mrp_config_t *mrp, uint32_t time_since_last_test_ms);
void ec_redundancy_init(ec_redundancy_state_t *rstate, ec_redundancy_mode_t mode);
int ec_redundancy_failover(ec_redundancy_state_t *rstate);
int ec_redundancy_restore(ec_redundancy_state_t *rstate);
uint32_t ec_crc32(const uint8_t *data, size_t len);
uint16_t ec_crc16(const uint8_t *data, size_t len);
const char *ec_datagram_type_name(ec_datagram_type_t type);
const char *ec_al_state_name(ec_al_state_t state);
int ec_mac_compare(const uint8_t *a, const uint8_t *b);
void ec_mac_copy(uint8_t *dest, const uint8_t *src);

/* Extended API — EtherCAT */
int ec_sii_eeprom_write(uint16_t *sii_image, size_t sii_words, uint16_t offset, uint16_t value);
int ec_identity_check(const ec_slave_config_t *slave, uint32_t expected_vendor, uint32_t expected_product, uint32_t expected_revision);
int ec_fmmu_translate(const ec_slave_config_t *slave, uint32_t logical_addr, uint16_t *physical_addr_out);
uint16_t ec_pdo_total_bits(const ec_pdo_entry_t *entries, size_t num_entries);
int ec_sm_watchdog_check(ec_sync_manager_t *sm, uint32_t elapsed_ms);
int coe_sdo_expedited_upload(ec_slave_config_t *slave, uint16_t index, uint8_t subindex, uint32_t *value_out);
int coe_sdo_expedited_download(ec_slave_config_t *slave, uint16_t index, uint8_t subindex, uint32_t value);
int coe_emergency_handler(const coe_emergency_t *emcy, ec_slave_config_t *slave);
int ec_watchdog_check(ec_slave_config_t *slave, uint32_t time_since_last_frame_ms, uint32_t watchdog_timeout_ms);
int ec_master_broadcast_state(ec_master_t *master, ec_al_state_t target_state);

/* Extended API — PROFINET */
int pn_alarm_frame_build(const uint8_t *src_mac, uint16_t alarm_type, uint16_t slot, uint16_t subslot, const uint8_t *alarm_data, size_t alarm_len, uint8_t *frame_out, size_t *frame_len, size_t max_len);
int pn_connection_establish(pn_connection_t *conn, const pn_device_t *controller, pn_device_t *device, uint16_t input_frame_id, uint16_t output_frame_id, size_t input_len, size_t output_len);
int pn_io_exchange_cycle(pn_connection_t *conn, const uint8_t *new_output_data, size_t out_len, uint8_t *input_data_buf, size_t *in_len, size_t max_in_len);
void pn_connection_free(pn_connection_t *conn);
int pn_resolve_device_name(const pn_device_t *devices, size_t num_devices, const char *station_name, pn_scan_entry_t *result);
int pn_ar_abort(pn_device_t *dev, uint16_t abort_reason);
int pn_watchdog_check(pn_device_t *dev, uint32_t time_since_last_frame_ms);
int pn_im_data_read(const pn_device_t *dev, uint8_t im_version, pn_im_data_t *data_out);
int pn_record_data_read(const pn_device_t *dev, uint16_t slot, uint16_t subslot, uint16_t index, uint8_t *data, size_t *data_len, size_t max_len);
int pn_device_auto_replace(const pn_device_t *old_dev, pn_device_t *new_dev, const uint8_t *new_mac, int *success);
int pn_fast_startup_check(const pn_device_t *dev, uint32_t *estimated_startup_ms);
int pn_opcua_nodeid_from_slot(uint16_t slot, uint16_t subslot, char *nodeid, size_t max_len);

/* Extended API — Timing */
double ec_propagation_delay_per_meter(const char *cable_type);
int ec_boeing_787_feasibility_check(size_t num_slaves, double cable_length_m, char *result_msg, size_t msg_len);
int ec_tesla_motion_feasibility(size_t num_axes, uint32_t cycle_time_us, double *actual_jitter_us);
double ec_jitter_estimate_from_load(double load, double jitter_base_ns, double alpha_ns);
int ptp_bmca_select(const void *clocks, size_t num_clocks, size_t *best_idx); /* uses ptp_clock_quality_t internally */
double ec_clock_drift_kalman(double prev_drift_ppm, double prev_variance, double measured_freq_error_ppm, double process_noise, double measurement_noise, double *new_variance);
uint32_t ec_frame_wire_time_ns(size_t payload_bytes, double bit_rate_mbps);
int ec_schedulability_rm_test(const uint32_t *cycle_times_ns, const uint32_t *comm_times_ns, size_t num_devices);
int ec_capacity_check(double bandwidth_hz, double snr_db, size_t bytes_per_cycle, double cycle_time_s, double *margin_out);

/* Extended API — Safety */
int safety_1oo2_compare(const uint8_t *ch_a, const uint8_t *ch_b, size_t len, int *match);
int safety_sil_from_pfh(double pfh);
int fsoe_parameter_crc_check(uint16_t f_dest_addr, uint32_t f_wd_time_us, uint8_t f_sil, uint16_t expected_crc);
void profisafe_f_parameter_decode(uint32_t f_param, uint16_t *src_addr, uint8_t *wd_ms, uint8_t *sil);
int profisafe_f_parameter_encode(uint16_t src_addr, uint8_t wd_ms, uint8_t sil, uint32_t *f_param);
int safety_response_time_calc(uint32_t watchdog_ms, uint32_t logic_scan_ms, uint32_t actuator_ms, uint32_t process_safety_ms, uint32_t *t_sr, int *acceptable);
double safety_bayesian_fault_prob(double p_crc_error_given_fault, double p_fault_prior, double p_crc_error_marginal);
int fukushima_safety_power_check(double battery_capacity_wh, double power_per_frame_w, double frame_rate_hz, double required_hours, double *sustainable_hours);
double safety_channel_mttfd(const double *component_mttfd_years, size_t num_components);
int fsoe_pdo_mapping_validate(uint16_t tx_pdo_offset, uint16_t rx_pdo_offset, size_t safety_data_len, int *valid);

/* Extended API — Topology */
int ec_dijkstra_shortest_path(ec_topology_t *topo, uint16_t start_id, uint16_t end_id, uint16_t *path, size_t *path_len, size_t max_path);
int ec_topology_compare(const ec_topology_t *a, const ec_topology_t *b, size_t *diff_count);
size_t ec_max_slaves_for_cycle(uint32_t cycle_time_ns, uint32_t bytes_per_slave);
int ec_kruskal_mst(ec_topology_t *topo, uint16_t *mst_edges, size_t *mst_count, size_t max_edges);
double ec_fuzzy_topology_score(double avg_hops, double avg_link_quality, int has_redundancy);
double ec_tdr_cable_length(double rtt_ns, const char *cable_type);
double ec_link_quality(double ber, double attenuation_db, double max_attenuation_db, double ber_max);

/* Additional APIs (defined in fieldbus_timing.c and profinet_core.c) */
double pn_rt_bandwidth_utilization(size_t num_devices, size_t bytes_per_dev, uint32_t cycle_us, double link_mbps);
int pn_irt_bandwidth_reserve(size_t num_devices, size_t bytes_per_dev, uint32_t cycle_us, double link_mbps, double *reserved);
int ec_apollo_telemetry_model(size_t num_sensors, uint32_t sample_rate_hz, double *bus_utilization);
double ec_monte_carlo_jitter_worst_case(size_t num_slaves, double per_slave_sigma_ns, int num_trials);
double ec_cycle_stability_lyapunov(double timing_error_ns, double step_size);
int pn_automotive_topology_check(size_t num_lines, size_t devices_per_line, uint32_t cycle_time_us, char *status_msg, size_t msg_len);

#ifdef __cplusplus
}
#endif
#endif /* ETHERCAT_PROFINET_H */
