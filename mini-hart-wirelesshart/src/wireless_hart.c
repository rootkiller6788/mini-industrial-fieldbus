/**
 * @file wireless_hart.c
 * @brief WirelessHART Device Implementation - L2, L4, L5, L6
 *
 * Implements WirelessHART device operations:
 *   - Device initialization and configuration
 *   - PHY setup (IEEE 802.15.4 channel, TX power)
 *   - Network join procedure
 *   - Time synchronization (ACK-based)
 *   - Channel hopping (ASN-based pseudo-random)
 *   - Neighbor discovery and management
 *   - Friis path loss and range estimation
 *
 * L4: Friis transmission equation for link budget
 * L5: Join state machine, channel hopping algorithm
 * L6: Neighbor table management, time source election
 *
 * Reference: IEC 62591:2016 (ISO international standard)
 * Industrial supplier deployments: Emerson Smart Wireless, Siemens Sitrans,
 *   ABB WirelessHART adapters, Yokogawa field wireless
 */

#include "wireless_hart.h"
#include <string.h>
#include <math.h>
#include <stdlib.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ============================================================
 * L2: Device Initialization
 * ============================================================ */

void whart_device_init(whart_device_t *dev, whart_device_role_t role) {
    if (!dev) return;

    memset(dev, 0, sizeof(whart_device_t));
    hart_device_init(&dev->hart_dev, 4);

    dev->role = role;
    dev->join_state = WHART_JOIN_IDLE;
    dev->nickname = 0xFFFF;  /* Unassigned */
    dev->gateway_nickname = 0x0000;

    /* Default PHY: channel 15 (2425 MHz), 0 dBm TX power */
    dev->phy.channel = 15;
    dev->phy.tx_power_dbm = 0;
    dev->phy.rx_sensitivity_dbm = -85;
    dev->phy.dsss_spreading = 8;

    dev->num_neighbors = 0;
    dev->num_superframes = 0;
    dev->num_links = 0;
    dev->asn = 0;
    dev->uptime_s = 0;
}

bool whart_set_network_id(whart_device_t *dev, uint16_t network_id,
                           const uint8_t *tag) {
    if (!dev) return false;

    dev->network.network_id = network_id;
    if (tag) {
        memcpy(dev->network.network_tag, tag,
               sizeof(dev->network.network_tag));
    }
    return true;
}

bool whart_set_join_key(whart_device_t *dev, const uint8_t *key) {
    if (!dev || !key) return false;
    memcpy(dev->join_key, key, WHART_JOIN_KEY_LEN);
    return true;
}

bool whart_set_session_key(whart_device_t *dev, const uint8_t *key) {
    if (!dev || !key) return false;
    memcpy(dev->session_key, key, WHART_SESSION_KEY_LEN);
    return true;
}

void whart_phy_configure(whart_device_t *dev, uint8_t channel, int8_t tx_power) {
    if (!dev) return;

    if (channel >= WHART_CHANNEL_MIN && channel <= WHART_CHANNEL_MAX) {
        dev->phy.channel = channel;
    }
    if (tx_power >= -20 && tx_power <= 10) {
        dev->phy.tx_power_dbm = tx_power;
    }
}

/* ============================================================
 * L5: Join Procedure State Machine
 * ============================================================ */

void whart_join_init(whart_join_context_t *ctx) {
    if (!ctx) return;
    memset(ctx, 0, sizeof(whart_join_context_t));
    ctx->step = WHART_JOIN_STEP_SCAN;
    ctx->state = WHART_JOIN_SCANNING;
    ctx->selected_parent_nickname = 0xFFFF;
    ctx->assigned_nickname = 0xFFFF;
    ctx->retry_count = 0;
    ctx->join_start_time_s = 0;
}

bool whart_join_process(whart_device_t *dev, whart_join_context_t *ctx) {
    if (!dev || !ctx) return false;

    switch (ctx->step) {
    case WHART_JOIN_STEP_SCAN:
        /* Scan for advertising networks on all 16 channels */
        /* In real implementation, this listens for advertisement DLPDUs */
        /* Simulated: scan completes immediately if we have a network ID */
        if (dev->network.network_id != 0) {
            ctx->step = WHART_JOIN_STEP_SELECT_PARENT;
        } else if (ctx->retry_count < 3) {
            ctx->retry_count++;
            return false;  /* Keep scanning */
        } else {
            ctx->step = WHART_JOIN_STEP_FAILED;
            ctx->state = WHART_JOIN_FAILED;
            return false;
        }
        break;

    case WHART_JOIN_STEP_SELECT_PARENT:
        /* Select neighbor with best RSSI as parent */
        if (dev->num_neighbors > 0) {
            int8_t best_rssi = -128;
            uint8_t i;
            ctx->selected_parent_nickname = dev->neighbors[0].nickname;
            best_rssi = dev->neighbors[0].rssi_dbm;
            for (i = 1; i < dev->num_neighbors; i++) {
                if (dev->neighbors[i].rssi_dbm > best_rssi) {
                    best_rssi = dev->neighbors[i].rssi_dbm;
                    ctx->selected_parent_nickname = dev->neighbors[i].nickname;
                }
            }
            ctx->step = WHART_JOIN_STEP_JOIN_REQUEST;
        } else {
            ctx->step = WHART_JOIN_STEP_SCAN;  /* Back to scanning */
        }
        break;

    case WHART_JOIN_STEP_JOIN_REQUEST:
        /* Send join request to selected parent */
        /* Simulated: join request accepted */
        ctx->assigned_nickname = (dev->nickname == 0xFFFF)
            ? (uint16_t)(0x8000 | (rand() & 0x7FFF))
            : dev->nickname;
        dev->nickname = ctx->assigned_nickname;
        ctx->step = WHART_JOIN_STEP_AUTHENTICATE;
        break;

    case WHART_JOIN_STEP_AUTHENTICATE:
        /* Authenticate with join key */
        /* In production, this involves a challenge-response exchange */
        ctx->step = WHART_JOIN_STEP_RECEIVE_CONFIG;
        break;

    case WHART_JOIN_STEP_RECEIVE_CONFIG:
        /* Receive network configuration (superframes, links, session key) */
        dev->join_state = WHART_JOIN_ACTIVE;
        dev->gateway_nickname = ctx->selected_parent_nickname;
        ctx->step = WHART_JOIN_STEP_COMPLETE;
        ctx->state = WHART_JOIN_ACTIVE;
        return true;

    case WHART_JOIN_STEP_COMPLETE:
    case WHART_JOIN_STEP_FAILED:
        return (ctx->step == WHART_JOIN_STEP_COMPLETE);

    default:
        break;
    }

    return false;
}

/* ============================================================
 * L5: Time Synchronization
 * ============================================================ */

void whart_time_sync_init(whart_time_sync_t *sync) {
    if (!sync) return;
    memset(sync, 0, sizeof(whart_time_sync_t));
    sync->clock_skew_ppm = 0;
}

void whart_time_sync_update(whart_time_sync_t *sync, uint32_t received_asn,
                             uint32_t local_time_us) {
    if (!sync) return;

    /* Estimate clock skew from ASN vs local time */
    if (sync->asn_at_sync > 0) {
        int32_t asn_diff = (int32_t)(received_asn - sync->asn_at_sync);
        int32_t time_diff_us = (int32_t)(local_time_us - sync->local_time_us);

        if (time_diff_us > 0 && asn_diff > 0) {
            /* Expected time per ASN tick = 10 ms = 10000 us */
            double expected_us = (double)asn_diff * 10000.0;
            double actual_us = (double)time_diff_us;
            double skew = (actual_us - expected_us) / expected_us;
            sync->clock_skew_ppm = (int32_t)(skew * 1000000.0);
        }
    }

    sync->asn_at_sync = received_asn;
    sync->local_time_us = local_time_us;
    sync->last_sync_asn = received_asn;
}

uint32_t whart_asn_from_local_time(const whart_time_sync_t *sync,
                                    uint32_t local_time_us) {
    if (!sync || sync->asn_at_sync == 0) return 0;

    int32_t elapsed_us = (int32_t)(local_time_us - sync->local_time_us);
    /* Compensate for clock skew */
    double skew_correction = 1.0 + (double)sync->clock_skew_ppm / 1000000.0;
    double elapsed_slots = (double)elapsed_us / 10000.0 * skew_correction;

    return sync->asn_at_sync + (uint32_t)elapsed_slots;
}

/* ============================================================
 * L4: Friis Transmission Equation
 * ============================================================ */

double whart_friis_path_loss_db(double distance_m, double freq_mhz) {
    /**
     * Friis Transmission Equation (free-space path loss):
     *   PL(dB) = 20*log10(4*pi*d / lambda)
     *           = 20*log10(4*pi*d*f / c)
     *           = 20*log10(d) + 20*log10(f) + 20*log10(4*pi/c)
     *
     * where:
     *   d = distance in meters
     *   f = frequency in Hz (converted from MHz)
     *   c = 3.0e8 m/s (speed of light)
     *
     * Simplified: PL(dB) = 20*log10(d_km) + 20*log10(f_mhz) + 32.44
     *
     * Reference: Balanis, Antenna Theory (2016) Eq. 4-74a
     */
    if (distance_m < 0.001) distance_m = 0.001;  /* Avoid log(0) */

    double c = 3.0e8;  /* Speed of light m/s */
    double lambda = c / (freq_mhz * 1.0e6);
    double pl = 20.0 * log10(4.0 * M_PI * distance_m / lambda);

    return pl;
}

double whart_range_from_rssi(int8_t rssi_dbm, int8_t tx_power_dbm,
                              double freq_mhz) {
    /**
     * Estimate range from RSSI using Friis equation:
     *   RSSI = Tx_power + G_tx + G_rx - PL(d)
     *
     * Assuming 0 dBi antenna gains (worst-case embedded antenna):
     *   RSSI = Tx_power - PL(d)
     *   PL(d) = Tx_power - RSSI
     *
     * Then: distance = (c / (4*pi*f)) * 10^(PL/20)
     *
     * Reference: Molisch, Wireless Communications (2011) Sec 4.4
     */
    double pl = (double)(tx_power_dbm - rssi_dbm);
    if (pl < 1.0) pl = 1.0;  /* Minimum path loss */

    double c = 3.0e8;
    double lambda = c / (freq_mhz * 1.0e6);
    double distance = (lambda / (4.0 * M_PI)) * pow(10.0, pl / 20.0);

    return distance;
}

/* ============================================================
 * L5: Channel Hopping
 * ============================================================ */

uint8_t whart_channel_hop(uint32_t asn, uint16_t channel_offset,
                           const uint8_t *blacklist, uint8_t blacklist_len) {
    /**
     * WirelessHART channel hopping uses a pseudo-random sequence
     * based on ASN and channel offset.
     *
     * The channel is selected from the set {11..26} excluding
     * blacklisted channels. The algorithm:
     *   channel = 11 + (asn + offset) mod 16
     *
     * But the actual WirelessHART uses a more sophisticated
     * algorithm that ensures uniform channel distribution
     * across the superframe.
     *
     * Reference: IEC 62591:2016 (ISO international standard)
 * Industrial supplier deployments: Emerson Smart Wireless, Siemens Sitrans,
 *   ABB WirelessHART adapters, Yokogawa field wireless Annex C
     */
    uint8_t candidate;
    uint8_t attempts = 0;
    /* LCG parameters for pseudo-random offset */
    uint32_t seed = asn ^ (uint32_t)(channel_offset << 16);
    uint32_t hop;

    do {
        /* Simple LCG: x_{n+1} = (1664525 * x_n + 1013904223) mod 2^32 */
        seed = seed * 1664525UL + 1013904223UL;
        hop = seed % WHART_CHANNEL_COUNT;
        candidate = WHART_CHANNEL_MIN + (uint8_t)hop;

        /* Check blacklist */
        bool blacklisted = false;
        uint8_t i;
        for (i = 0; i < blacklist_len; i++) {
            if (blacklist && blacklist[i] == candidate) {
                blacklisted = true;
                break;
            }
        }

        if (!blacklisted) return candidate;
        attempts++;
    } while (attempts < 20);

    /* Fallback: lowest non-blacklisted channel */
    for (candidate = WHART_CHANNEL_MIN; candidate <= WHART_CHANNEL_MAX; candidate++) {
        bool blacklisted = false;
        uint8_t i;
        for (i = 0; i < blacklist_len; i++) {
            if (blacklist && blacklist[i] == candidate) {
                blacklisted = true;
                break;
            }
        }
        if (!blacklisted) return candidate;
    }

    return WHART_CHANNEL_MIN;  /* Final fallback */
}

/* ============================================================
 * L6: Neighbor Management
 * ============================================================ */

void whart_discover_neighbors(whart_device_t *dev) {
    if (!dev) return;

    /* In real implementation: send discovery packets and listen
     * for responses on all channels. This is a simulation. */
    uint8_t i;
    for (i = 0; i < dev->num_neighbors; i++) {
        /* Age neighbors: decrement path stability for inactive ones */
        if (dev->neighbors[i].last_heard_s + 60 < dev->uptime_s) {
            if (dev->neighbors[i].path_stability > 0) {
                dev->neighbors[i].path_stability--;
            }
        }
    }
}

bool whart_add_neighbor(whart_device_t *dev, uint16_t nickname,
                         const hart_unique_id_t *long_addr, int8_t rssi) {
    if (!dev || !long_addr) return false;
    if (dev->num_neighbors >= WHART_MAX_NEIGHBORS) return false;

    /* Check if neighbor already exists */
    uint8_t i;
    for (i = 0; i < dev->num_neighbors; i++) {
        if (dev->neighbors[i].nickname == nickname) {
            /* Update existing entry */
            dev->neighbors[i].rssi_dbm = rssi;
            dev->neighbors[i].last_heard_s = dev->uptime_s;
            dev->neighbors[i].num_missed_acks = 0;
            return true;
        }
    }

    /* Add new neighbor */
    whart_neighbor_t *nb = &dev->neighbors[dev->num_neighbors];
    nb->nickname = nickname;
    nb->long_address = *long_addr;
    nb->rssi_dbm = rssi;
    nb->link_quality = 200;  /* Good default */
    nb->num_missed_acks = 0;
    nb->last_heard_s = dev->uptime_s;
    nb->is_time_source = false;
    nb->is_graph_route = false;
    nb->path_stability = 128;  /* Medium stability */

    dev->num_neighbors++;
    return true;
}

bool whart_elect_time_source(whart_device_t *dev) {
    if (!dev || dev->num_neighbors == 0) return false;

    /* Elect time source: neighbor with best link quality
     * and fewest missed ACKs */
    uint8_t best_idx = 0;
    uint8_t best_score = 0;
    uint8_t i;

    for (i = 0; i < dev->num_neighbors; i++) {
        /* Score: link_quality - 10 * num_missed_acks */
        uint8_t score = dev->neighbors[i].link_quality;
        if (dev->neighbors[i].num_missed_acks < 10) {
            score += (10 - dev->neighbors[i].num_missed_acks) * 10;
        }
        if (score > best_score) {
            best_score = score;
            best_idx = i;
        }
    }

    /* Clear previous time source flags */
    for (i = 0; i < dev->num_neighbors; i++) {
        dev->neighbors[i].is_time_source = false;
    }
    dev->neighbors[best_idx].is_time_source = true;
    return true;
}

void whart_prune_neighbors(whart_device_t *dev, uint32_t max_age_s) {
    if (!dev) return;

    uint8_t read_idx = 0;
    uint8_t write_idx = 0;

    for (read_idx = 0; read_idx < dev->num_neighbors; read_idx++) {
        uint32_t age = dev->uptime_s - dev->neighbors[read_idx].last_heard_s;
        if (age <= max_age_s && dev->neighbors[read_idx].path_stability > 10) {
            if (write_idx != read_idx) {
                dev->neighbors[write_idx] = dev->neighbors[read_idx];
            }
            write_idx++;
        }
    }
    dev->num_neighbors = write_idx;
}

/* ============================================================
 * L8: Duocast Configuration
 * ============================================================ */

bool whart_configure_duocast(whart_device_t *dev, uint16_t primary_nickname,
                              uint16_t secondary_nickname) {
    if (!dev) return false;

    /* Mark both neighbors as duocast-capable */
    bool primary_found = false, secondary_found = false;
    uint8_t i;

    for (i = 0; i < dev->num_neighbors; i++) {
        if (dev->neighbors[i].nickname == primary_nickname) {
            primary_found = true;
        }
        if (dev->neighbors[i].nickname == secondary_nickname) {
            secondary_found = true;
        }
    }

    return primary_found && secondary_found;
}

/* ============================================================
 * L8: Adaptive Channel Blacklisting
 * ============================================================ */

void whart_update_channel_blacklist(whart_device_t *dev, uint8_t *blacklist,
                                     uint8_t *blacklist_len) {
    if (!dev || !blacklist || !blacklist_len) return;

    *blacklist_len = 0;
    uint8_t channel;

    /* Blacklist channels with quality score below threshold */
    for (channel = WHART_CHANNEL_MIN; channel <= WHART_CHANNEL_MAX; channel++) {
        double score = whart_channel_quality_score(channel, dev);
        if (score < 0.3 && *blacklist_len < 16) {
            blacklist[*blacklist_len] = channel;
            (*blacklist_len)++;
        }
    }
}

double whart_channel_quality_score(uint8_t channel, const whart_device_t *dev) {
    if (!dev) return 0.0;
    (void)channel;

    /* Channel quality based on packet success from neighbors on this channel.
     * In a real implementation, this would track per-channel PER.
     * Here we use a simplified model based on RSSI of neighbors. */

    double total_score = 0.0;
    uint8_t count = 0;
    uint8_t i;

    for (i = 0; i < dev->num_neighbors; i++) {
        if (dev->neighbors[i].link_quality > 50) {
            /* Convert RSSI to quality: -85 dBm = 0, -40 dBm = 1 */
            double rssi_score = (double)(dev->neighbors[i].rssi_dbm + 85) / 45.0;
            if (rssi_score < 0.0) rssi_score = 0.0;
            if (rssi_score > 1.0) rssi_score = 1.0;
            total_score += rssi_score;
            count++;
        }
    }

    return (count > 0) ? (total_score / (double)count) : 0.5;
}

/* ============================================================
 * DLPDU Operations
 * ============================================================ */

void whart_dlpdut_init(whart_dlpdut *pdu) {
    if (!pdu) return;
    memset(pdu, 0, sizeof(whart_dlpdut));
    pdu->time_to_live = WHART_MAX_HOPS;
    pdu->graph_id = 0xFF;  /* No graph specified */
}

uint32_t whart_dlpdut_serialize(const whart_dlpdut *pdu, uint8_t *buf,
                                 uint32_t max_len) {
    if (!pdu || !buf || max_len < 10) return 0;

    uint32_t idx = 0;
    buf[idx++] = pdu->control_byte;
    buf[idx++] = pdu->sequence_number;
    buf[idx++] = (uint8_t)(pdu->src_nickname & 0xFF);
    buf[idx++] = (uint8_t)((pdu->src_nickname >> 8) & 0xFF);
    buf[idx++] = (uint8_t)(pdu->dst_nickname & 0xFF);
    buf[idx++] = (uint8_t)((pdu->dst_nickname >> 8) & 0xFF);
    buf[idx++] = pdu->graph_id;
    buf[idx++] = pdu->time_to_live;
    buf[idx++] = pdu->security_level;

    if (pdu->payload_len <= max_len - idx - 4) {
        memcpy(&buf[idx], pdu->payload, pdu->payload_len);
        idx += pdu->payload_len;
    }
    memcpy(&buf[idx], pdu->mic, WHART_MIC_LEN);
    idx += WHART_MIC_LEN;

    return idx;
}

bool whart_dlpdut_deserialize(const uint8_t *buf, uint32_t len,
                               whart_dlpdut *pdu) {
    if (!buf || !pdu || len < 10) return false;

    uint32_t idx = 0;
    pdu->control_byte    = buf[idx++];
    pdu->sequence_number = buf[idx++];
    pdu->src_nickname    = (uint16_t)buf[idx] | ((uint16_t)buf[idx+1] << 8); idx += 2;
    pdu->dst_nickname    = (uint16_t)buf[idx] | ((uint16_t)buf[idx+1] << 8); idx += 2;
    pdu->graph_id        = buf[idx++];
    pdu->time_to_live    = buf[idx++];
    pdu->security_level  = buf[idx++];

    /* Payload: everything between header end and MIC */
    uint32_t payload_len = len - idx - WHART_MIC_LEN;
    if (payload_len > WHART_DLPDU_MAX) {
        payload_len = WHART_DLPDU_MAX;
    }
    memcpy(pdu->payload, &buf[idx], payload_len);
    pdu->payload_len = (uint8_t)payload_len;
    idx += payload_len;

    memcpy(pdu->mic, &buf[idx], WHART_MIC_LEN);

    return true;
}
