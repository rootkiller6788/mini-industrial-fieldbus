/**
 * opicua_subscription.h - OPC UA Subscription and MonitoredItems
 * (L2 Core Concepts, L3 Math Structures, L5 Algorithms)
 *
 * Subscriptions provide a mechanism for clients to receive data change
 * notifications without polling. Key concepts:
 *
 *   Subscription: Server-side object defining publishing interval and
 *                 holding a set of MonitoredItems.
 *   MonitoredItem: Watches a node attribute, generates notifications
 *                  when conditions are met.
 *   NotificationMessage: Message containing all queued notifications
 *                        for a subscription.
 *
 * L5 Algorithm: Sampling-based publish loop
 *   Each subscription has publishing_interval (ms).
 *   Each MonitoredItem has sampling_interval (ms).
 *   Changes are queued and published at the publishing interval.
 *
 * Reference: IEC 62541-4:2020 section 5.13
 */

#ifndef OPICUA_SUBSCRIPTION_H
#define OPICUA_SUBSCRIPTION_H

#include "opicua_types.h"
#include "opicua_address_space.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPICUA_MAX_SUBSCRIPTIONS      16
#define OPICUA_MAX_MONITOREDITEMS     64
#define OPICUA_MAX_NOTIFICATIONS      32
#define OPICUA_SUBSCRIPTION_ID_INVALID 0xFFFFFFFFU

/* Monitoring Mode (Part 4 section 7.23) */
typedef enum {
    OPICUA_MONITORING_DISABLED = 0,
    OPICUA_MONITORING_SAMPLING = 1,
    OPICUA_MONITORING_REPORTING = 2
} opicua_monitoring_mode_t;

/* DataChangeTrigger (Part 4 section 7.20) */
typedef enum {
    OPICUA_DATACHANGE_STATUS                   = 0,
    OPICUA_DATACHANGE_STATUS_VALUE             = 1,
    OPICUA_DATACHANGE_STATUS_VALUE_TIMESTAMP   = 2
} opicua_data_change_trigger_t;

/* L3: Deadband filtering types */
typedef enum {
    OPICUA_DEADBAND_NONE     = 0,
    OPICUA_DEADBAND_ABSOLUTE = 1,
    OPICUA_DEADBAND_PERCENT  = 2
} opicua_deadband_type_t;

/* MonitoredItem */
typedef struct {
    uint32_t monitored_item_id;
    uint32_t subscription_id;
    opicua_read_value_id_t item_to_monitor;
    opicua_monitoring_mode_t monitoring_mode;
    double sampling_interval_ms;
    uint32_t queue_size;
    bool discard_oldest;

    opicua_data_change_trigger_t trigger;
    opicua_deadband_type_t deadband_type;
    double deadband_value;

    opicua_datavalue_t last_reported_value;
    int64_t last_sample_time;
    int64_t last_report_time;
    uint32_t notification_count;
} opicua_monitored_item_t;

/* Subscription */
typedef struct {
    uint32_t subscription_id;
    uint32_t session_id;
    bool enabled;

    double publishing_interval_ms;
    uint32_t lifetime_count;
    uint32_t max_keepalive_count;
    uint32_t max_notifications_per_publish;
    uint8_t priority;

    opicua_monitored_item_t monitored_items[OPICUA_MAX_MONITOREDITEMS];
    int32_t monitored_item_count;

    int64_t last_publish_time;
    uint32_t sequence_number;
    uint32_t keepalive_counter;
    uint32_t publish_count;

    opicua_datavalue_t notification_queue[OPICUA_MAX_NOTIFICATIONS];
    int32_t notification_count;
} opicua_subscription_t;

/* NotificationMessage (Part 4 section 7.27) */
typedef struct {
    uint32_t subscription_id;
    uint32_t sequence_number;
    int64_t publish_time;
    opicua_datavalue_t notifications[OPICUA_MAX_NOTIFICATIONS];
    int32_t notification_count;
    bool more_notifications;
} opicua_notification_message_t;

/* Subscription Manager */
typedef struct {
    opicua_subscription_t subscriptions[OPICUA_MAX_SUBSCRIPTIONS];
    int32_t count;
    uint32_t next_subscription_id;
} opicua_subscription_manager_t;

/* ---- API ---- */

void opicua_subscription_manager_init(opicua_subscription_manager_t *mgr);

uint32_t opicua_subscription_create(opicua_subscription_manager_t *mgr,
                                     uint32_t session_id,
                                     double publishing_interval_ms,
                                     uint32_t lifetime_count,
                                     uint32_t max_keepalive_count,
                                     uint8_t priority);

opicua_statuscode_t opicua_subscription_delete(opicua_subscription_manager_t *mgr,
                                                uint32_t sub_id);

opicua_statuscode_t opicua_subscription_set_publishing_mode(
    opicua_subscription_manager_t *mgr, uint32_t sub_id, bool enabled);

opicua_subscription_t *opicua_subscription_find(opicua_subscription_manager_t *mgr,
                                                  uint32_t sub_id);

uint32_t opicua_monitoreditem_create(opicua_subscription_manager_t *mgr,
                                      uint32_t sub_id,
                                      const opicua_read_value_id_t *item,
                                      opicua_monitoring_mode_t mode,
                                      double sampling_interval_ms,
                                      uint32_t queue_size,
                                      opicua_data_change_trigger_t trigger,
                                      opicua_deadband_type_t deadband,
                                      double deadband_value);

opicua_statuscode_t opicua_monitoreditem_delete(opicua_subscription_manager_t *mgr,
                                                 uint32_t sub_id,
                                                 uint32_t mi_id);

opicua_statuscode_t opicua_monitoreditem_set_monitoring_mode(
    opicua_subscription_manager_t *mgr, uint32_t sub_id,
    uint32_t mi_id, opicua_monitoring_mode_t mode);

/* L5.5 - Publish Loop Algorithm
 * Complexity: O(S*M) per tick where S=subscriptions, M=monitored items
 * Theorem (L4.3): MonitoredItem with Deadband=None and Sampling=T
 * generates at most floor(P/T) notifications per publishing cycle. */
int32_t opicua_subscription_publish(opicua_subscription_manager_t *mgr,
                                     opicua_notification_message_t *messages,
                                     int32_t max_messages,
                                     int64_t current_time,
                                     opicua_datavalue_t (*read_fn)(
                                         const opicua_read_value_id_t *, void *),
                                     void *ctx);

/* L5.6 - Deadband Filter Algorithm */
bool opicua_deadband_filter(const opicua_datavalue_t *old_val,
                             const opicua_datavalue_t *new_val,
                             opicua_deadband_type_t deadband_type,
                             double deadband_value,
                             opicua_data_change_trigger_t trigger);

/* L5.7 - Keep-alive / Lifetime Management */
bool opicua_subscription_is_expired(const opicua_subscription_t *sub,
                                     int64_t current_time);
bool opicua_subscription_needs_keepalive(const opicua_subscription_t *sub);

int32_t opicua_subscription_count(const opicua_subscription_manager_t *mgr);
int32_t opicua_monitoreditem_count(const opicua_subscription_manager_t *mgr);
void opicua_subscription_dump(const opicua_subscription_t *sub, char *buf, size_t bufsz);

#ifdef __cplusplus
}
#endif

#endif /* OPICUA_SUBSCRIPTION_H */
