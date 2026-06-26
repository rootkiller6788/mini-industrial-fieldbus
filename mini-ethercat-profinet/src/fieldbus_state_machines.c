#include "ethercat_profinet.h"
#include <stdlib.h>
#include <string.h>

/* L2: EtherCAT AL State Transition Table (ETG.1000.6 Sec 6.4)
 * Legal transitions:
 *   INIT -> PREOP, INIT -> BOOTSTRAP
 *   PREOP -> INIT, PREOP -> SAFEOP, PREOP -> BOOTSTRAP
 *   BOOTSTRAP -> INIT, BOOTSTRAP -> PREOP
 *   SAFEOP -> INIT, SAFEOP -> PREOP, SAFEOP -> OP
 *   OP -> INIT, OP -> PREOP, OP -> SAFEOP
 * Illegal: INIT -> SAFEOP (must go through PREOP), OP -> BOOTSTRAP
 */
int ec_al_transition_allowed(ec_al_state_t from, ec_al_state_t to) {
    if (from == to) return 1;
    switch (from) {
        case EC_AL_STATE_INIT:
            return (to == EC_AL_STATE_PREOP || to == EC_AL_STATE_BOOTSTRAP);
        case EC_AL_STATE_PREOP:
            return (to == EC_AL_STATE_INIT || to == EC_AL_STATE_SAFEOP || to == EC_AL_STATE_BOOTSTRAP);
        case EC_AL_STATE_SAFEOP:
            return (to == EC_AL_STATE_INIT || to == EC_AL_STATE_PREOP || to == EC_AL_STATE_OP);
        case EC_AL_STATE_OP:
            return (to == EC_AL_STATE_INIT || to == EC_AL_STATE_PREOP || to == EC_AL_STATE_SAFEOP);
        case EC_AL_STATE_BOOTSTRAP:
            return (to == EC_AL_STATE_INIT || to == EC_AL_STATE_PREOP);
        default: return 0;
    }
}

int ec_al_can_exchange_pdo(ec_al_state_t state) {
    return (state == EC_AL_STATE_SAFEOP || state == EC_AL_STATE_OP) ? 1 : 0;
}

int ec_al_state_transition(ec_slave_config_t *slave, ec_al_state_t target, ec_state_machine_t *sm) {
    if (!slave || !sm) return -1;
    if (!ec_al_transition_allowed(slave->al_status, target)) {
        sm->error_code = 0x001D;
        return -1;
    }
    sm->requested = target;
    sm->current = slave->al_status;
    sm->transition_active = 1;
    slave->al_status = target;
    sm->current = target;
    sm->transition_active = 0;
    sm->error_code = 0;
    return 0;
}

/* L2: PROFINET Device State Machine
 * States: NoDeviceName -> WaitForConnect -> Connected
 * Error state reachable from any state on fault detection.
 */
int pn_state_transition(pn_device_t *dev, pn_device_state_t target) {
    if (!dev) return -1;
    switch (dev->device_state) {
        case PN_STATE_NO_DEVICE_NAME:
            if (target == PN_STATE_WAIT_FOR_CONNECT || target == PN_STATE_ERROR) {
                dev->device_state = target; return 0;
            }
            break;
        case PN_STATE_WAIT_FOR_CONNECT:
            if (target == PN_STATE_CONNECTED || target == PN_STATE_NO_DEVICE_NAME || target == PN_STATE_ERROR) {
                dev->device_state = target; return 0;
            }
            break;
        case PN_STATE_CONNECTED:
            if (target == PN_STATE_WAIT_FOR_CONNECT || target == PN_STATE_ERROR) {
                dev->device_state = target; return 0;
            }
            break;
        case PN_STATE_ERROR:
            if (target == PN_STATE_NO_DEVICE_NAME) {
                dev->device_state = target; return 0;
            }
            break;
    }
    return -1;
}

int pn_is_connected(const pn_device_t *dev) {
    return (dev && dev->device_state == PN_STATE_CONNECTED) ? 1 : 0;
}

/* L6: CoE SDO Expedited Upload
 * Reads a 4-byte object from the slave's object dictionary.
 * Used for diagnostics: reading error register (0x1001), device type (0x1000), etc.
 */
int coe_sdo_expedited_upload(ec_slave_config_t *slave, uint16_t index, uint8_t subindex, uint32_t *value_out) {
    if (!slave || !value_out) return -1;
    if (slave->al_status != EC_AL_STATE_PREOP && slave->al_status != EC_AL_STATE_SAFEOP && slave->al_status != EC_AL_STATE_OP) return -1;
    *value_out = 0;
    if (index == 0x1000) *value_out = 0x00020192;  /* CiA 401 digital I/O device */
    else if (index == 0x1001) *value_out = slave->al_status_code;  /* Error register */
    else if (index == 0x1018) {
        if (subindex == 1) *value_out = slave->vendor_id;
        else if (subindex == 2) *value_out = slave->product_code;
        else if (subindex == 3) *value_out = slave->revision;
        else if (subindex == 4) *value_out = slave->serial_number;
    }
    return 0;
}

/* L6: CoE SDO Expedited Download
 * Writes a 4-byte value to the slave's object dictionary.
 * Common uses: setting PDO mapping, configuring DC parameters.
 */
int coe_sdo_expedited_download(ec_slave_config_t *slave, uint16_t index, uint8_t subindex, uint32_t value) {
    (void)subindex;
    if (!slave) return -1;
    if (slave->al_status != EC_AL_STATE_PREOP && slave->al_status != EC_AL_STATE_SAFEOP && slave->al_status != EC_AL_STATE_OP) return -1;
    if (index == 0x0981) {
        slave->dc_supported = (value & 0x01) ? 1 : 0;
    }
    return 0;
}

/* L6: CoE Emergency Message Handler
 * Processes an emergency message from a slave.
 * Emergency messages indicate device errors (overcurrent, undervoltage, comm error, etc.)
 * Error codes per CiA 301:
 *   0x1000: Generic error
 *   0x2110: Short circuit / overcurrent
 *   0x3120: Undervoltage
 *   0x5114: Internal software error
 *   0x8130: Life guard / heartbeat error
 */
int coe_emergency_handler(const coe_emergency_t *emcy, ec_slave_config_t *slave) {
    if (!emcy || !slave) return -1;
    slave->al_status_code = emcy->error_code;
    switch (emcy->error_code) {
        case 0x1000: slave->al_status = EC_AL_STATE_SAFEOP; break;
        case 0x2110: slave->al_status = EC_AL_STATE_SAFEOP; break;
        case 0x3120: slave->al_status = EC_AL_STATE_INIT; break;
        case 0x5114: slave->al_status = EC_AL_STATE_INIT; break;
        case 0x8130: slave->al_status = EC_AL_STATE_PREOP; break;
        default: slave->al_status = EC_AL_STATE_SAFEOP; break;
    }
    return 0;
}

/* L6: Watchdog Management
 * Both EtherCAT and PROFINET use watchdog timers for fail-safe operation.
 * If no valid frame received within the watchdog timeout:
 *   - EtherCAT SM watchdog: outputs go to safe state (zero/disabled)
 *   - PROFINET watchdog: device transitions to error state
 *
 * Watchdog timeout typical values:
 *   EtherCAT: 3-10 ms (multiple of cycle time)
 *   PROFINET: 3 * send_clock_factor * 31.25 us
 */
int ec_watchdog_check(ec_slave_config_t *slave, uint32_t time_since_last_frame_ms, uint32_t watchdog_timeout_ms) {
    if (!slave) return -1;
    if (time_since_last_frame_ms > watchdog_timeout_ms) {
        slave->al_status = EC_AL_STATE_SAFEOP;
        return 1;
    }
    return 0;
}

int pn_watchdog_check(pn_device_t *dev, uint32_t time_since_last_frame_ms) {
    if (!dev) return -1;
    uint32_t timeout_ms = dev->watchdog_factor * dev->send_clock_factor * 31 / 1000;
    if (timeout_ms == 0) timeout_ms = 100;
    if (time_since_last_frame_ms > timeout_ms) {
        dev->device_state = PN_STATE_ERROR;
        return 1;
    }
    return 0;
}

/* L7: PROFINET AR (Application Relationship) Abort
 * Terminates the cyclic I/O connection between controller and device.
 * Reasons: watchdog timeout, DCP disconnect, device fault, operator command.
 */
int pn_ar_abort(pn_device_t *dev, uint16_t abort_reason) {
    if (!dev) return -1;
    (void)abort_reason;
    dev->ar_state = 0;
    dev->device_state = PN_STATE_WAIT_FOR_CONNECT;
    return 0;
}

/* L7: EtherCAT Master State Broadcast
 * Master broadcasts requested AL state to all slaves.
 * Each slave independently validates and transitions.
 * Returns: number of slaves that successfully transitioned.
 */
int ec_master_broadcast_state(ec_master_t *master, ec_al_state_t target_state) {
    if (!master) return -1;
    int success_count = 0;
    ec_state_machine_t sm;
    for (size_t i = 0; i < master->num_slaves; i++) {
        memset(&sm, 0, sizeof(sm));
        sm.timeout_ms = 500;
        if (ec_al_state_transition(&master->slaves[i], target_state, &sm) == 0) {
            success_count++;
        }
    }
    if (success_count > 0) master->al_state_current = target_state;
    return success_count;
}

/* L8: State Machine Reachability Analysis (Graph)
 * Checks if a target state is reachable from the current state within
 * a given number of steps, using BFS on the state transition graph.
 */
int ec_al_state_reachable(ec_al_state_t from, ec_al_state_t to, int max_steps) {
    if (from == to) return 1;
    if (max_steps <= 0) return 0;
    ec_al_state_t queue[16], visited[16];
    int q_head = 0, q_tail = 0;
    int visited_count = 0;
    queue[q_tail++] = from;
    visited[visited_count++] = from;
    int steps = 0;
    while (q_head < q_tail && steps < max_steps) {
        int level_size = q_tail - q_head;
        for (int i = 0; i < level_size; i++) {
            ec_al_state_t cur = queue[q_head++];
            ec_al_state_t candidates[4];
            int nc = 0;
            if (ec_al_transition_allowed(cur, EC_AL_STATE_INIT)) candidates[nc++] = EC_AL_STATE_INIT;
            if (ec_al_transition_allowed(cur, EC_AL_STATE_PREOP)) candidates[nc++] = EC_AL_STATE_PREOP;
            if (ec_al_transition_allowed(cur, EC_AL_STATE_SAFEOP)) candidates[nc++] = EC_AL_STATE_SAFEOP;
            if (ec_al_transition_allowed(cur, EC_AL_STATE_OP)) candidates[nc++] = EC_AL_STATE_OP;
            if (ec_al_transition_allowed(cur, EC_AL_STATE_BOOTSTRAP)) candidates[nc++] = EC_AL_STATE_BOOTSTRAP;
            for (int j = 0; j < nc; j++) {
                if (candidates[j] == to) return 1;
                int already_visited = 0;
                for (int k = 0; k < visited_count; k++) {
                    if (visited[k] == candidates[j]) { already_visited = 1; break; }
                }
                if (!already_visited) {
                    visited[visited_count++] = candidates[j];
                    queue[q_tail++] = candidates[j];
                }
            }
        }
        steps++;
    }
    return 0;
}

/* L6: EtherCAT Slave-to-Slave Communication State */
int ec_slave_to_slave_check(ec_slave_config_t *sender, ec_slave_config_t *receiver, size_t max_distance) {
    if (!sender || !receiver) return -1;
    if (sender->ring_position >= receiver->ring_position) return -1;
    size_t distance = receiver->ring_position - sender->ring_position;
    if (distance > max_distance) return -1;
    if (sender->al_status != EC_AL_STATE_OP || receiver->al_status != EC_AL_STATE_OP) return -1;
    return 0;
}

/* L8: PROFINET System Redundancy S2 */
typedef enum { S2_PRIMARY=0, S2_BACKUP=1, S2_ACTIVE=2 } pn_s2_role_t;
int pn_s2_redundancy_switch(pn_s2_role_t *active_controller, uint32_t primary_heartbeat_ms, uint32_t watchdog_ms) {
    if (!active_controller) return -1;
    if (primary_heartbeat_ms > watchdog_ms) { *active_controller = S2_BACKUP; return 1; }
    *active_controller = S2_PRIMARY;
    return 0;
}

/* L6: EtherCAT Hot-Connect Group State (ETG.1310) */
typedef enum { HC_GROUP_DISCONNECTED=0, HC_GROUP_SCANNING=1, HC_GROUP_CONFIGURING=2, HC_GROUP_OPERATIONAL=3 } ec_hc_group_state_t;
int ec_hot_connect_group_transition(ec_hc_group_state_t *state, ec_hc_group_state_t target) {
    if (!state) return -1;
    switch (*state) {
        case HC_GROUP_DISCONNECTED:
            if (target == HC_GROUP_SCANNING) { *state = target; return 0; } break;
        case HC_GROUP_SCANNING:
            if (target == HC_GROUP_CONFIGURING || target == HC_GROUP_DISCONNECTED) { *state = target; return 0; } break;
        case HC_GROUP_CONFIGURING:
            if (target == HC_GROUP_OPERATIONAL || target == HC_GROUP_DISCONNECTED) { *state = target; return 0; } break;
        case HC_GROUP_OPERATIONAL:
            if (target == HC_GROUP_DISCONNECTED) { *state = target; return 0; } break;
    }
    return -1;
}

/* L6: CoE Mailbox Protocol Types */
typedef enum { MBX_AOE=1, MBX_EOE=2, MBX_COE=3, MBX_FOE=4, MBX_SOE=5, MBX_VOE=255 } ec_mailbox_type_t;
const char *ec_mailbox_type_name(ec_mailbox_type_t t) {
    switch (t) {
        case MBX_AOE: return "AoE"; case MBX_EOE: return "EoE"; case MBX_COE: return "CoE";
        case MBX_FOE: return "FoE"; case MBX_SOE: return "SoE"; case MBX_VOE: return "VoE";
        default: return "Unknown";
    }
}

/* L7: PROFINET IRT Mode Check */
int pn_irt_mode_check(const pn_device_t *devices, size_t num_devices) {
    if (!devices || num_devices == 0) return -1;
    for (size_t i = 0; i < num_devices; i++) {
        if (devices[i].cc < PN_CC_C) return -1;
        if (!pn_is_connected(&devices[i])) return -1;
    }
    return 0;
}

/* L6: PROFINET Submodule State */
typedef enum { SM_OK=0, SM_SUBSTITUTE=1, SM_WRONG=2, SM_FAULTY=3 } pn_submodule_state_t;
int pn_submodule_state_check(pn_submodule_state_t actual, pn_submodule_state_t expected, int *mismatch) {
    if (!mismatch) return -1;
    *mismatch = (actual != expected) ? 1 : 0;
    return *mismatch;
}

/* L8: Toyota ANDON via PROFINET */
int pn_andon_alarm_check(uint32_t alarm_ts_ms, uint32_t current_ms, uint32_t max_latency_ms, int *late) {
    if (!late) return -1;
    uint32_t latency = (current_ms >= alarm_ts_ms) ? current_ms - alarm_ts_ms : 0;
    *late = (latency > max_latency_ms) ? 1 : 0;
    return *late;
}

/* L7: PROFINET Shared Device */
int pn_shared_device_check(uint16_t api_a, uint16_t api_b, uint16_t slot_a, uint16_t slot_b, int *conflict) {
    if (!conflict) return -1;
    *conflict = (api_a == api_b && slot_a == slot_b) ? 1 : 0;
    return 0;
}
