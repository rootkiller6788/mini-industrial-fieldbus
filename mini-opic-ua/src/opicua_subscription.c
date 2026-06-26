/**
 * opicua_subscription.c - OPC UA Subscription & MonitoredItem Implementation
 * (L2 Core Concepts, L3 Math Structures, L5 Algorithms)
 *
 * Implements the publish-subscribe notification mechanism per
 * IEC 62541-4 section 5.13.
 *
 * L8: Handles time-varying data streams with configurable sampling
 * rates. The deadband filter provides an adaptive policy for
 * suppressing noisy measurements — only significant changes
 * (exceeding absolute or percentage thresholds) trigger notifications.
 *
 * L5.5: Sampling-based publish loop with deadband filtering
 * L5.6: Deadband filter (absolute and percentage)
 * L5.7: Keep-alive and lifetime management
 * L3: Queue-based notification buffer with discard policy
 */

#include "opicua_subscription.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

/* ========================================================================
 * Subscription Manager Initialization
 * ========================================================================
 */
void opicua_subscription_manager_init(opicua_subscription_manager_t *mgr)
{
    if (!mgr) return;
    memset(mgr, 0, sizeof(*mgr));
    mgr->next_subscription_id = 1;
}

/* ========================================================================
 * L2.9 - Create Subscription
 * ========================================================================
 * Allocates a new subscription with the specified publishing parameters.
 *
 * Parameters (OPC UA Part 4 section 7.18):
 *   publishing_interval_ms: cycle time for notifications (ms)
 *   lifetime_count: number of publishing intervals before expiry
 *   max_keepalive_count: intervals before sending keep-alive
 *   priority: relative priority (1=highest)
 *
 * Returns: subscription_id (non-zero) on success, 0 on failure.
 */
uint32_t opicua_subscription_create(opicua_subscription_manager_t *mgr,
                                     uint32_t session_id,
                                     double publishing_interval_ms,
                                     uint32_t lifetime_count,
                                     uint32_t max_keepalive_count,
                                     uint8_t priority)
{
    if (!mgr) return 0;
    if (mgr->count >= OPICUA_MAX_SUBSCRIPTIONS) return 0;
    if (publishing_interval_ms <= 0.0) return 0;

    int32_t idx = mgr->count;
    opicua_subscription_t *sub = &mgr->subscriptions[idx];

    memset(sub, 0, sizeof(*sub));
    sub->subscription_id = mgr->next_subscription_id++;
    sub->session_id = session_id;
    sub->enabled = true;
    sub->publishing_interval_ms = publishing_interval_ms;
    sub->lifetime_count = lifetime_count > 0 ? lifetime_count : 10000;
    sub->max_keepalive_count = max_keepalive_count > 0 ? max_keepalive_count : 10;
    sub->max_notifications_per_publish = OPICUA_MAX_NOTIFICATIONS;
    sub->priority = priority;
    sub->sequence_number = 1;
    sub->last_publish_time = 0;

    mgr->count++;
    return sub->subscription_id;
}

/* Delete subscription */
opicua_statuscode_t opicua_subscription_delete(opicua_subscription_manager_t *mgr,
                                                uint32_t sub_id)
{
    if (!mgr) return OPICUA_STATUS_BAD_INTERNALERROR;

    for (int32_t i = 0; i < mgr->count; i++) {
        if (mgr->subscriptions[i].subscription_id == sub_id) {
            /* Remove by swapping with last */
            mgr->subscriptions[i] = mgr->subscriptions[mgr->count - 1];
            mgr->count--;
            return OPICUA_STATUS_GOOD;
        }
    }
    return OPICUA_STATUS_BAD_NODEIDUNKNOWN;
}

/* Enable/disable publishing */
opicua_statuscode_t opicua_subscription_set_publishing_mode(
    opicua_subscription_manager_t *mgr, uint32_t sub_id, bool enabled)
{
    opicua_subscription_t *sub = opicua_subscription_find(mgr, sub_id);
    if (!sub) return OPICUA_STATUS_BAD_NODEIDUNKNOWN;
    sub->enabled = enabled;
    if (enabled) {
        /* Reset publish timer to avoid burst */
        sub->last_publish_time = 0;
    }
    return OPICUA_STATUS_GOOD;
}

/* Find subscription */
opicua_subscription_t *opicua_subscription_find(
    opicua_subscription_manager_t *mgr, uint32_t sub_id)
{
    if (!mgr) return NULL;
    for (int32_t i = 0; i < mgr->count; i++) {
        if (mgr->subscriptions[i].subscription_id == sub_id)
            return &mgr->subscriptions[i];
    }
    return NULL;
}

/* ========================================================================
 * L2.10 - Create MonitoredItem
 * ========================================================================
 * Creates a MonitoredItem within a subscription. The item watches
 * a specific node attribute and generates notifications based on
 * the data change filter configuration.
 *
 * Parameters:
 *   sampling_interval_ms: -1 = use subscription publishing interval
 *   queue_size: max notifications queued between publishes
 *   trigger: what constitutes a "change" (status/value/timestamp)
 *   deadband_type/deadband_value: noise suppression filter
 *
 * Returns monitored_item_id (non-zero) on success.
 */
uint32_t opicua_monitoreditem_create(opicua_subscription_manager_t *mgr,
                                      uint32_t sub_id,
                                      const opicua_read_value_id_t *item,
                                      opicua_monitoring_mode_t mode,
                                      double sampling_interval_ms,
                                      uint32_t queue_size,
                                      opicua_data_change_trigger_t trigger,
                                      opicua_deadband_type_t deadband,
                                      double deadband_value)
{
    if (!mgr || !item) return 0;

    opicua_subscription_t *sub = opicua_subscription_find(mgr, sub_id);
    if (!sub) return 0;
    if (sub->monitored_item_count >= OPICUA_MAX_MONITOREDITEMS) return 0;

    int32_t idx = sub->monitored_item_count;
    opicua_monitored_item_t *mi = &sub->monitored_items[idx];

    memset(mi, 0, sizeof(*mi));
    /* Simple ID generation: offset in subscription + sub_id */
    mi->monitored_item_id = (sub_id << 16) | (uint32_t)(idx + 1);
    mi->subscription_id = sub_id;
    mi->item_to_monitor = *item;
    mi->monitoring_mode = mode;
    mi->sampling_interval_ms = (sampling_interval_ms < 0)
        ? sub->publishing_interval_ms : sampling_interval_ms;
    mi->queue_size = queue_size > 0 ? queue_size : 1;
    mi->discard_oldest = true;
    mi->trigger = trigger;
    mi->deadband_type = deadband;
    mi->deadband_value = deadband_value;

    sub->monitored_item_count++;
    return mi->monitored_item_id;
}

/* Delete monitored item */
opicua_statuscode_t opicua_monitoreditem_delete(opicua_subscription_manager_t *mgr,
                                                 uint32_t sub_id,
                                                 uint32_t mi_id)
{
    if (!mgr) return OPICUA_STATUS_BAD_INTERNALERROR;

    opicua_subscription_t *sub = opicua_subscription_find(mgr, sub_id);
    if (!sub) return OPICUA_STATUS_BAD_NODEIDUNKNOWN;

    for (int32_t i = 0; i < sub->monitored_item_count; i++) {
        if (sub->monitored_items[i].monitored_item_id == mi_id) {
            /* Swap with last */
            sub->monitored_items[i] = sub->monitored_items[sub->monitored_item_count - 1];
            sub->monitored_item_count--;
            return OPICUA_STATUS_GOOD;
        }
    }
    return OPICUA_STATUS_BAD_NODEIDUNKNOWN;
}

/* Set monitoring mode */
opicua_statuscode_t opicua_monitoreditem_set_monitoring_mode(
    opicua_subscription_manager_t *mgr, uint32_t sub_id,
    uint32_t mi_id, opicua_monitoring_mode_t mode)
{
    if (!mgr) return OPICUA_STATUS_BAD_INTERNALERROR;

    opicua_subscription_t *sub = opicua_subscription_find(mgr, sub_id);
    if (!sub) return OPICUA_STATUS_BAD_NODEIDUNKNOWN;

    for (int32_t i = 0; i < sub->monitored_item_count; i++) {
        if (sub->monitored_items[i].monitored_item_id == mi_id) {
            sub->monitored_items[i].monitoring_mode = mode;
            return OPICUA_STATUS_GOOD;
        }
    }
    return OPICUA_STATUS_BAD_NODEIDUNKNOWN;
}

/* ========================================================================
 * L5.6 - Deadband Filter Algorithm
 * ========================================================================
 * Determines whether a value change triggers a notification.
 *
 * Absolute deadband: |new - old| > absolute_value
 * Percent deadband:  |new - old| / EURange > percent/100
 *
 * Applies only to numeric Variant types. Non-numeric or status-only
 * triggers always pass through.
 *
 * Complexity: O(1) — simple arithmetic comparison.
 *
 * Reference: OPC UA Part 4 section 7.20.3 (DataChangeFilter)
 */
bool opicua_deadband_filter(const opicua_datavalue_t *old_val,
                             const opicua_datavalue_t *new_val,
                             opicua_deadband_type_t deadband_type,
                             double deadband_value,
                             opicua_data_change_trigger_t trigger)
{
    if (!old_val || !new_val) return true;

    /* Status-only trigger: check status change */
    if (trigger == OPICUA_DATACHANGE_STATUS) {
        return old_val->status != new_val->status;
    }

    /* No deadband: any change triggers */
    if (deadband_type == OPICUA_DEADBAND_NONE) {
        return !opicua_variant_equal(&old_val->value, &new_val->value);
    }

    /* Deadband only applies to numeric types */
    double old_num = 0.0, new_num = 0.0;
    bool have_old = false, have_new = false;

    if (old_val->value.type == OPICUA_VT_FLOAT) {
        old_num = (double)old_val->value.data.v_float;
        have_old = true;
    } else if (old_val->value.type == OPICUA_VT_DOUBLE) {
        old_num = old_val->value.data.v_double;
        have_old = true;
    } else if (old_val->value.type == OPICUA_VT_INT32) {
        old_num = (double)old_val->value.data.v_int32;
        have_old = true;
    }

    if (new_val->value.type == OPICUA_VT_FLOAT) {
        new_num = (double)new_val->value.data.v_float;
        have_new = true;
    } else if (new_val->value.type == OPICUA_VT_DOUBLE) {
        new_num = new_val->value.data.v_double;
        have_new = true;
    } else if (new_val->value.type == OPICUA_VT_INT32) {
        new_num = (double)new_val->value.data.v_int32;
        have_new = true;
    }

    if (!have_old || !have_new) {
        /* Non-numeric: fall through (always notify) */
        return !opicua_variant_equal(&old_val->value, &new_val->value);
    }

    double diff = fabs(new_num - old_num);

    if (deadband_type == OPICUA_DEADBAND_ABSOLUTE) {
        return diff > deadband_value;
    } else {
        /* Percent deadband: need EURange; use max(|old|, |new|) as proxy */
        double range = fmax(fabs(old_num), fabs(new_num));
        if (range < 1e-9) range = 1.0;
        double percent_change = (diff / range) * 100.0;
        return percent_change > deadband_value;
    }
}

/* ========================================================================
 * L5.5 - Publish Loop Algorithm
 * ========================================================================
 * Core subscription publish loop. For each enabled subscription, checks
 * if the publishing interval has elapsed. If so, samples all monitored
 * items, applies deadband filtering, and queues notifications.
 *
 * Algorithm:
 *   for each subscription S:
 *     if (current_time - S.last_publish) >= S.publishing_interval:
 *       for each monitored item I in S:
 *         sample I -> new_value (via read_fn callback)
 *         if deadband_filter(I.last_reported, new_value):
 *           queue new_value in subscription notification queue
 *       produce NotificationMessage with all queued notifications
 *       reset queue, increment sequence_number
 *
 * Complexity: O(S * M) per invocation.
 *
 * Theorem (L4.3): A MonitoredItem with sampling_interval = T_s and
 * publishing_interval = T_p generates at most ceil(T_p / T_s)
 * samples per publishing cycle.
 *
 * Returns: number of notification messages produced.
 */
int32_t opicua_subscription_publish(opicua_subscription_manager_t *mgr,
                                     opicua_notification_message_t *messages,
                                     int32_t max_messages,
                                     int64_t current_time,
                                     opicua_datavalue_t (*read_fn)(
                                         const opicua_read_value_id_t *, void *),
                                     void *ctx)
{
    if (!mgr || !messages || max_messages <= 0) return 0;

    int32_t msg_count = 0;

    for (int32_t s = 0; s < mgr->count && msg_count < max_messages; s++) {
        opicua_subscription_t *sub = &mgr->subscriptions[s];

        if (!sub->enabled) continue;
        if (sub->monitored_item_count == 0) continue;

        /* Check if publishing interval has elapsed */
        if (sub->last_publish_time > 0) {
            int64_t elapsed_ticks = current_time - sub->last_publish_time;
            int64_t interval_ticks = (int64_t)(sub->publishing_interval_ms * 10000.0);
            if (elapsed_ticks < interval_ticks) continue;
        }

        /* Sample all monitored items */
        sub->notification_count = 0;
        for (int32_t m = 0; m < sub->monitored_item_count; m++) {
            opicua_monitored_item_t *mi = &sub->monitored_items[m];

            if (mi->monitoring_mode == OPICUA_MONITORING_DISABLED) continue;

            /* Check sampling interval for this item */
            if (mi->last_sample_time > 0) {
                int64_t samp_elapsed = current_time - mi->last_sample_time;
                int64_t samp_ticks = (int64_t)(mi->sampling_interval_ms * 10000.0);
                if (samp_elapsed < samp_ticks) continue;
            }

            /* Read current value via callback */
            opicua_datavalue_t new_val;
            if (read_fn) {
                new_val = read_fn(&mi->item_to_monitor, ctx);
            } else {
                opicua_datavalue_init(&new_val);
            }

            mi->last_sample_time = current_time;

            /* Apply deadband filter */
            if (opicua_deadband_filter(&mi->last_reported_value, &new_val,
                                        mi->deadband_type, mi->deadband_value,
                                        mi->trigger)) {
                /* Queue notification */
                if (sub->notification_count < (int32_t)sub->max_notifications_per_publish) {
                    sub->notification_queue[sub->notification_count] = new_val;
                    sub->notification_count++;
                } else if (!mi->discard_oldest) {
                    /* Discard newest: queue is full, skip */
                } else {
                    /* Discard oldest: shift and append */
                    for (int32_t q = 0; q < (int32_t)sub->max_notifications_per_publish - 1; q++) {
                        sub->notification_queue[q] = sub->notification_queue[q + 1];
                    }
                    sub->notification_queue[sub->max_notifications_per_publish - 1] = new_val;
                }

                mi->last_reported_value = new_val;
                mi->last_report_time = current_time;
                mi->notification_count++;
            }
        }

        /* Produce notification message */
        sub->last_publish_time = current_time;
        opicua_notification_message_t *msg = &messages[msg_count];
        msg->subscription_id = sub->subscription_id;
        msg->sequence_number = sub->sequence_number++;
        msg->publish_time = current_time;
        msg->notification_count = sub->notification_count;
        msg->more_notifications = false;

        for (int32_t n = 0; n < sub->notification_count; n++) {
            if (n < OPICUA_MAX_NOTIFICATIONS) {
                msg->notifications[n] = sub->notification_queue[n];
            }
        }

        sub->keepalive_counter++;
        sub->publish_count++;
        msg_count++;
    }

    return msg_count;
}

/* ========================================================================
 * L5.7 - Keep-alive / Lifetime Management
 * ========================================================================
 */
bool opicua_subscription_is_expired(const opicua_subscription_t *sub,
                                     int64_t current_time)
{
    if (!sub) return true;
    if (sub->last_publish_time == 0) return false;

    int64_t elapsed = current_time - sub->last_publish_time;
    int64_t lifetime_ticks = (int64_t)(
        sub->publishing_interval_ms * sub->lifetime_count * 10000.0);
    return elapsed > lifetime_ticks;
}

bool opicua_subscription_needs_keepalive(const opicua_subscription_t *sub)
{
    if (!sub) return false;
    if (!sub->enabled) return false;
    if (sub->notification_count > 0) {
        /* Notifications were sent; reset counter */
        return false;
    }
    /* Need keepalive if counter has exceeded max_keepalive_count
     * and no notifications are pending */
    return (sub->keepalive_counter >= sub->max_keepalive_count)
        && (sub->notification_count == 0);
}

/* ========================================================================
 * Statistics
 * ========================================================================
 */
int32_t opicua_subscription_count(const opicua_subscription_manager_t *mgr)
{
    return mgr ? mgr->count : 0;
}

int32_t opicua_monitoreditem_count(const opicua_subscription_manager_t *mgr)
{
    if (!mgr) return 0;
    int32_t total = 0;
    for (int32_t i = 0; i < mgr->count; i++) {
        total += mgr->subscriptions[i].monitored_item_count;
    }
    return total;
}

void opicua_subscription_dump(const opicua_subscription_t *sub, char *buf, size_t bufsz)
{
    if (!sub || !buf || bufsz == 0) return;
    snprintf(buf, bufsz,
        "Subscription[%u] session=%u enabled=%d interval=%.0fms "
        "items=%d seq=%u lifetime=%u keepalive=%u/%u priority=%u",
        sub->subscription_id, sub->session_id, sub->enabled,
        sub->publishing_interval_ms, sub->monitored_item_count,
        sub->sequence_number, sub->lifetime_count,
        sub->keepalive_counter, sub->max_keepalive_count,
        sub->priority);
}
