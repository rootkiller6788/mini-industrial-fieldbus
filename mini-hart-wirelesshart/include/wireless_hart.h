#ifndef WIRELESS_HART_H
#define WIRELESS_HART_H

/**
 * @file wireless_hart.h
 * @brief WirelessHART Protocol (IEC 62591) - L1, L2, L4, L5
 *
 * WirelessHART extends HART to wireless sensor networks using:
 *   - IEEE 802.15.4-2006 2.4 GHz DSSS PHY (O-QPSK, 250 kbps)
 *   - TDMA MAC with 10 ms timeslots
 *   - Channel hopping for frequency diversity
 *   - Self-organizing mesh networking (graph + source routing)
 *   - AES-128 CCM* security
 *
 * Reference: IEC 62591:2016
 */

#include "hart_core.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define WHART_DLPDU_MAX          127
#define WHART_MIC_LEN              4
#define WHART_MAX_NEIGHBORS       32
#define WHART_MAX_GRAPHS           4
#define WHART_MAX_ROUTES           8
#define WHART_SUPERFRAME_SLOTS   100
#define WHART_SLOT_DURATION_MS    10
#define WHART_JOIN_KEY_LEN        16
#define WHART_SESSION_KEY_LEN     16
#define WHART_NETWORK_ID_LEN       2
#define WHART_MAX_HOPS            16

#define WHART_DLPDU_ADVERTISE    0x01
#define WHART_DLPDU_KEEP_ALIVE   0x02
#define WHART_DLPDU_DATA         0x03
#define WHART_DLPDU_ACK          0x04
#define WHART_DLPDU_DISCONNECT   0x05
#define WHART_DLPDU_JOIN_REQ     0x06
#define WHART_DLPDU_JOIN_RESP    0x07

#define WHART_CHANNEL_MIN         11
#define WHART_CHANNEL_MAX         26
#define WHART_CHANNEL_COUNT       16

typedef enum {
    WHART_ROLE_FIELD_DEVICE  = 0,
    WHART_ROLE_ROUTER        = 1,
    WHART_ROLE_GATEWAY       = 2,
    WHART_ROLE_NETWORK_MGR   = 3,
    WHART_ROLE_ACCESS_POINT  = 4,
    WHART_ROLE_ADAPTER       = 5,
    WHART_ROLE_HANDHELD      = 6
} whart_device_role_t;

typedef enum {
    WHART_JOIN_IDLE,
    WHART_JOIN_SCANNING,
    WHART_JOIN_NEGOTIATING,
    WHART_JOIN_AUTHENTICATING,
    WHART_JOIN_ACTIVE,
    WHART_JOIN_FAILED
} whart_join_state_t;

typedef struct {
    uint8_t  channel;
    int8_t   tx_power_dbm;
    int8_t   rx_sensitivity_dbm;
    uint8_t  dsss_spreading;
} whart_phy_config_t;

typedef struct {
    uint16_t network_id;
    uint8_t  network_tag[16];
    uint32_t join_time_s;
} whart_network_id_t;

typedef struct {
    uint16_t slot_index;
    uint16_t channel_offset;
    uint8_t  slot_type;
    uint8_t  link_type;
    uint16_t neighbor_nickname;
    bool     is_shared;
    bool     is_duocast;
} whart_timeslot_t;

typedef struct {
    uint16_t superframe_id;
    uint16_t num_slots;
    uint32_t slot_duration_us;
    uint32_t superframe_period_ms;
    uint8_t  active_flag;
    whart_timeslot_t slots[WHART_SUPERFRAME_SLOTS];
    uint16_t num_active_slots;
} whart_superframe_t;

typedef struct {
    uint16_t slot_index;
    uint8_t  channel_offset;
    uint16_t neighbor_addr;
    uint8_t  link_options;
    uint8_t  link_type;
} whart_link_t;

typedef struct {
    uint16_t nickname;
    hart_unique_id_t long_address;
    int8_t   rssi_dbm;
    uint8_t  link_quality;
    uint8_t  num_missed_acks;
    uint32_t last_heard_s;
    bool     is_time_source;
    bool     is_graph_route;
    uint8_t  path_stability;
} whart_neighbor_t;

typedef struct {
    hart_device_t          hart_dev;
    whart_device_role_t    role;
    whart_network_id_t     network;
    whart_phy_config_t     phy;
    whart_join_state_t     join_state;
    uint16_t               nickname;
    uint16_t               gateway_nickname;
    whart_neighbor_t       neighbors[WHART_MAX_NEIGHBORS];
    uint8_t                num_neighbors;
    whart_superframe_t     superframes[4];
    uint8_t                num_superframes;
    whart_link_t           links[200];
    uint16_t               num_links;
    uint32_t               asn;
    uint8_t                session_key[WHART_SESSION_KEY_LEN];
    uint8_t                join_key[WHART_JOIN_KEY_LEN];
    uint32_t               uptime_s;
    uint32_t               packets_sent;
    uint32_t               packets_received;
    uint32_t               packets_dropped;
} whart_device_t;

typedef struct {
    uint8_t  control_byte;
    uint8_t  sequence_number;
    uint16_t src_nickname;
    uint16_t dst_nickname;
    uint16_t final_dst_nickname;
    uint8_t  graph_id;
    uint8_t  time_to_live;
    uint8_t  security_level;
    uint8_t  mic[WHART_MIC_LEN];
    uint8_t  payload[WHART_DLPDU_MAX];
    uint8_t  payload_len;
    uint32_t crc32;
} whart_dlpdut;

typedef enum {
    WHART_JOIN_STEP_IDLE = 0,
    WHART_JOIN_STEP_SCAN,
    WHART_JOIN_STEP_SELECT_PARENT,
    WHART_JOIN_STEP_JOIN_REQUEST,
    WHART_JOIN_STEP_AUTHENTICATE,
    WHART_JOIN_STEP_RECEIVE_CONFIG,
    WHART_JOIN_STEP_COMPLETE,
    WHART_JOIN_STEP_FAILED
} whart_join_step_t;

typedef struct {
    whart_join_step_t step;
    whart_join_state_t state;
    uint16_t selected_parent_nickname;
    uint16_t assigned_nickname;
    uint8_t  retry_count;
    uint32_t join_start_time_s;
} whart_join_context_t;

typedef struct {
    uint32_t asn_at_sync;
    uint32_t local_time_us;
    int32_t  clock_skew_ppm;
    uint32_t last_sync_asn;
} whart_time_sync_t;

/* Core operations */
void whart_device_init(whart_device_t *dev, whart_device_role_t role);
bool whart_set_network_id(whart_device_t *dev, uint16_t network_id,
                           const uint8_t *tag);
bool whart_set_join_key(whart_device_t *dev, const uint8_t *key);
bool whart_set_session_key(whart_device_t *dev, const uint8_t *key);
void whart_phy_configure(whart_device_t *dev, uint8_t channel, int8_t tx_power);

/* Join procedure */
void whart_join_init(whart_join_context_t *ctx);
bool whart_join_process(whart_device_t *dev, whart_join_context_t *ctx);

/* Time sync */
void whart_time_sync_init(whart_time_sync_t *sync);
void whart_time_sync_update(whart_time_sync_t *sync, uint32_t received_asn,
                             uint32_t local_time_us);
uint32_t whart_asn_from_local_time(const whart_time_sync_t *sync,
                                    uint32_t local_time_us);

/* L4: Friis path loss */
double whart_friis_path_loss_db(double distance_m, double freq_mhz);
double whart_range_from_rssi(int8_t rssi_dbm, int8_t tx_power_dbm,
                              double freq_mhz);

/* Channel hopping */
uint8_t whart_channel_hop(uint32_t asn, uint16_t channel_offset,
                           const uint8_t *blacklist, uint8_t blacklist_len);

/* Neighbor management */
void whart_discover_neighbors(whart_device_t *dev);
bool whart_add_neighbor(whart_device_t *dev, uint16_t nickname,
                         const hart_unique_id_t *long_addr, int8_t rssi);
bool whart_elect_time_source(whart_device_t *dev);
void whart_prune_neighbors(whart_device_t *dev, uint32_t max_age_s);

/* Duocast */
bool whart_configure_duocast(whart_device_t *dev, uint16_t primary_nickname,
                              uint16_t secondary_nickname);

/* Channel blacklisting */
void whart_update_channel_blacklist(whart_device_t *dev, uint8_t *blacklist,
                                     uint8_t *blacklist_len);
double whart_channel_quality_score(uint8_t channel, const whart_device_t *dev);

/* DLPDU construction */
void whart_dlpdut_init(whart_dlpdut *pdu);
uint32_t whart_dlpdut_serialize(const whart_dlpdut *pdu, uint8_t *buf,
                                 uint32_t max_len);
bool whart_dlpdut_deserialize(const uint8_t *buf, uint32_t len,
                               whart_dlpdut *pdu);

#endif
