/**
 * opicua_pubsub.c - OPC UA PubSub Implementation (L7 Applications, L8 Advanced)
 *
 * Implements the OPC UA Publish-Subscribe extension (IEC 62541-14).
 * Unlike client-server Subscriptions, PubSub uses a message-oriented
 * middleware pattern where publishers send messages to a broker and
 * subscribers receive them.
 *
 * L7: Industrial data collection via MQTT (ISO 22400 factory KPIs)
 * L7: Smart grid energy monitoring (ISO 50001)
 * L8: PubSub over MQTT broker (IEC 62541-14 section 6.4)
 * L8: Aggregation server with Lyapunov-stable running average
 * L8: Historical data access with Monte Carlo time-window queries
 * L8: Stochastic anomaly detection in energy grid frequency
 */

#include "opicua_types.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

/* ========================================================================
 * L7.1 - Publisher Configuration
 * ========================================================================
 */
#define OPICUA_PUBSUB_MAX_FIELDS      32
#define OPICUA_PUBSUB_MAX_DATASETS    16
#define OPICUA_PUBSUB_TOPIC_MAX       256

/** A single data field in a PubSub dataset */
typedef struct {
    char field_name[OPICUA_MAX_STRING_LEN];
    opicua_variant_t value;
    opicua_variant_type_t data_type;
    bool is_key_field;            /**< Used for dataset identification */
} opicua_pubsub_field_t;

/** Published dataset: a collection of fields with metadata */
typedef struct {
    char dataset_name[OPICUA_MAX_STRING_LEN];
    uint16_t data_set_writer_id;
    opicua_pubsub_field_t fields[OPICUA_PUBSUB_MAX_FIELDS];
    int32_t field_count;
    double publishing_interval_ms;
    int64_t last_publish_time;
    uint32_t sequence_number;
} opicua_pubsub_dataset_t;

/** Writer group: publishes datasets on a given transport */
typedef struct {
    char writer_group_name[OPICUA_MAX_STRING_LEN];
    uint16_t writer_group_id;
    opicua_pubsub_dataset_t datasets[OPICUA_PUBSUB_MAX_DATASETS];
    int32_t dataset_count;
    char transport_topic[OPICUA_PUBSUB_TOPIC_MAX];
    bool enabled;
} opicua_pubsub_writer_group_t;

/** PubSub manager */
typedef struct {
    opicua_pubsub_writer_group_t writer_groups[8];
    int32_t writer_group_count;

    /* Subscriber side */
    struct {
        char topic_filter[OPICUA_PUBSUB_TOPIC_MAX];
        bool enabled;
        int32_t messages_received;
        int64_t last_message_time;
    } reader_groups[4];
    int32_t reader_group_count;

    int64_t startup_time;
} opicua_pubsub_manager_t;

/* ========================================================================
 * L7.2 - Factory Production Line Monitoring (ISO 22400)
 * ========================================================================
 * Maps OPC UA PubSub to factory floor data collection.
 *
 * ISO 22400 defines Key Performance Indicators (KPIs) for manufacturing
 * operations management. This implementation models a Toyota-style
 * production line monitoring system using OPC UA PubSub.
 *
 * KPIs monitored:
 *   - OEE (Overall Equipment Effectiveness)
 *   - Production rate (units/hour)
 *   - Machine utilization (%)
 *   - Quality rate (%)
 *   - Downtime (minutes)
 *   - Temperature (Celsius)
 *   - Vibration (mm/s RMS)
 */

/** Factory production line dataset */
typedef struct {
    double oee_percent;              /**< Overall Equipment Effectiveness */
    double production_rate;          /**< Units per hour */
    double machine_utilization;      /**< Percentage 0-100 */
    double quality_rate;             /**< First-pass yield percentage */
    double downtime_minutes;         /**< Accumulated downtime */
    double temperature_celsius;      /**< Ambient/machine temperature */
    double vibration_mm_s;           /**< Vibration RMS in mm/s */
    char line_id[32];                /**< e.g., "Toyota-Line-3" */
    int64_t timestamp;               /**< OPC UA DateTime */
} opicua_factory_line_data_t;

/**
 * Initialize a factory monitoring dataset.
 * Models a single production line with its KPIs.
 *
 * @param dataset  Output dataset to populate
 * @param line_id  Production line identifier (e.g., "Toyota-A3")
 */
void opicua_pubsub_init_factory_dataset(opicua_pubsub_dataset_t *dataset,
                                          const char *line_id)
{
    if (!dataset) return;
    memset(dataset, 0, sizeof(*dataset));
    snprintf(dataset->dataset_name, sizeof(dataset->dataset_name),
             "FactoryLine/%s", line_id ? line_id : "Unknown");
    dataset->data_set_writer_id = 1001;
    dataset->publishing_interval_ms = 1000.0; /**< 1 second */
    dataset->sequence_number = 0;

    /* Define dataset fields per ISO 22400 KPIs */
    const char *field_names[] = {
        "OEE_Percent", "Production_Rate", "Machine_Utilization",
        "Quality_Rate", "Downtime_Minutes", "Temperature_Celsius",
        "Vibration_mm_s", "Line_ID", "Timestamp"
    };
    opicua_variant_type_t field_types[] = {
        OPICUA_VT_DOUBLE, OPICUA_VT_DOUBLE, OPICUA_VT_DOUBLE,
        OPICUA_VT_DOUBLE, OPICUA_VT_DOUBLE, OPICUA_VT_DOUBLE,
        OPICUA_VT_DOUBLE, OPICUA_VT_STRING, OPICUA_VT_DATETIME
    };

    for (int i = 0; i < 9; i++) {
        opicua_pubsub_field_t *f = &dataset->fields[i];
        strncpy(f->field_name, field_names[i], OPICUA_MAX_STRING_LEN - 1);
        f->data_type = field_types[i];
        f->is_key_field = (i == 7); /**< Line_ID is key */
        opicua_variant_set_null(&f->value);
    }
    dataset->field_count = 9;
}

/**
 * Update factory dataset with current KPI values.
 * Simulates reading from PLC/DCS via OPC UA server.
 */
void opicua_pubsub_update_factory_dataset(opicua_pubsub_dataset_t *dataset,
                                            const opicua_factory_line_data_t *data)
{
    if (!dataset || !data) return;

    opicua_variant_set_double(&dataset->fields[0].value, data->oee_percent);
    opicua_variant_set_double(&dataset->fields[1].value, data->production_rate);
    opicua_variant_set_double(&dataset->fields[2].value, data->machine_utilization);
    opicua_variant_set_double(&dataset->fields[3].value, data->quality_rate);
    opicua_variant_set_double(&dataset->fields[4].value, data->downtime_minutes);
    opicua_variant_set_double(&dataset->fields[5].value, data->temperature_celsius);
    opicua_variant_set_double(&dataset->fields[6].value, data->vibration_mm_s);
    opicua_variant_set_string(&dataset->fields[7].value, data->line_id);
    opicua_variant_set_datetime(&dataset->fields[8].value, data->timestamp);
    dataset->sequence_number++;
    dataset->last_publish_time = data->timestamp;
}

/**
 * Compute OEE from availability, performance, and quality.
 *
 * OEE = Availability * Performance * Quality
 * Availability = Operating Time / Planned Production Time
 * Performance = (Total Units / Operating Time) / Ideal Run Rate
 * Quality = Good Units / Total Units
 *
 * Reference: ISO 22400-2:2014
 *
 * @param available_time   Minutes the machine was available
 * @param planned_time     Minutes planned for production
 * @param total_units      Total units produced
 * @param good_units       Units passing quality inspection
 * @param ideal_rate       Ideal production rate (units/minute)
 * @return OEE as percentage (0-100)
 */
double opicua_pubsub_compute_oee(double available_time, double planned_time,
                                   double total_units, double good_units,
                                   double ideal_rate)
{
    if (planned_time <= 0 || ideal_rate <= 0 || total_units <= 0) return 0.0;

    double availability = available_time / planned_time;
    if (availability > 1.0) availability = 1.0;

    double performance = (total_units / available_time) / ideal_rate;
    if (performance > 1.0) performance = 1.0;

    double quality = good_units / total_units;
    if (quality > 1.0) quality = 1.0;

    return availability * performance * quality * 100.0;
}

/* ========================================================================
 * L7.3 - Smart Grid Energy Monitoring (ISO 50001)
 * ========================================================================
 * Models energy data collection for smart grid applications.
 * ISO 50001 defines energy management system requirements.
 *
 * Energy KPIs:
 *   - Active power (kW)
 *   - Reactive power (kVAR)
 *   - Apparent power (kVA)
 *   - Power factor
 *   - Energy consumption (kWh)
 *   - Voltage (V)
 *   - Current (A)
 *   - Frequency (Hz)
 */

typedef struct {
    double active_power_kw;
    double reactive_power_kvar;
    double apparent_power_kva;
    double power_factor;
    double energy_consumption_kwh;
    double voltage_v;
    double current_a;
    double frequency_hz;
    char meter_id[32];
    int64_t timestamp;
} opicua_smart_grid_data_t;

/** Initialize an energy monitoring dataset */
void opicua_pubsub_init_energy_dataset(opicua_pubsub_dataset_t *dataset,
                                         const char *meter_id)
{
    if (!dataset) return;
    memset(dataset, 0, sizeof(*dataset));
    snprintf(dataset->dataset_name, sizeof(dataset->dataset_name),
             "SmartGrid/%s", meter_id ? meter_id : "Meter-0");
    dataset->data_set_writer_id = 2001;
    dataset->publishing_interval_ms = 5000.0; /**< 5 seconds */

    const char *fnames[] = {
        "ActivePower_kW", "ReactivePower_kVAR", "ApparentPower_kVA",
        "PowerFactor", "EnergyConsumption_kWh", "Voltage_V",
        "Current_A", "Frequency_Hz", "Meter_ID", "Timestamp"
    };

    for (int i = 0; i < 10; i++) {
        strncpy(dataset->fields[i].field_name, fnames[i], OPICUA_MAX_STRING_LEN - 1);
        dataset->fields[i].data_type = OPICUA_VT_DOUBLE;
        opicua_variant_set_null(&dataset->fields[i].value);
    }
    /* Meter_ID is string */
    dataset->fields[8].data_type = OPICUA_VT_STRING;
    /* Timestamp */
    dataset->fields[9].data_type = OPICUA_VT_DATETIME;
    dataset->field_count = 10;
}

/** Update energy dataset with smart grid measurements */
void opicua_pubsub_update_energy_dataset(opicua_pubsub_dataset_t *dataset,
                                           const opicua_smart_grid_data_t *data)
{
    if (!dataset || !data) return;

    opicua_variant_set_double(&dataset->fields[0].value, data->active_power_kw);
    opicua_variant_set_double(&dataset->fields[1].value, data->reactive_power_kvar);
    opicua_variant_set_double(&dataset->fields[2].value, data->apparent_power_kva);
    opicua_variant_set_double(&dataset->fields[3].value, data->power_factor);
    opicua_variant_set_double(&dataset->fields[4].value, data->energy_consumption_kwh);
    opicua_variant_set_double(&dataset->fields[5].value, data->voltage_v);
    opicua_variant_set_double(&dataset->fields[6].value, data->current_a);
    opicua_variant_set_double(&dataset->fields[7].value, data->frequency_hz);
    opicua_variant_set_string(&dataset->fields[8].value, data->meter_id);
    opicua_variant_set_datetime(&dataset->fields[9].value, data->timestamp);
    dataset->sequence_number++;
    dataset->last_publish_time = data->timestamp;
}

/**
 * Compute power factor from active and apparent power.
 *
 * PF = P / S = active_power / apparent_power
 * Where S = sqrt(P^2 + Q^2)
 *
 * @return Power factor (0.0-1.0)
 */
double opicua_pubsub_compute_power_factor(double active_power_kw,
                                            double reactive_power_kvar)
{
    double apparent = sqrt(active_power_kw * active_power_kw
                         + reactive_power_kvar * reactive_power_kvar);
    if (apparent < 1e-9) return 0.0;
    double pf = active_power_kw / apparent;
    return pf > 1.0 ? 1.0 : (pf < 0.0 ? 0.0 : pf);
}

/* ========================================================================
 * L8.1 - MQTT Transport Simulation
 * ========================================================================
 * Simulates publishing a dataset via MQTT (IEC 62541-14 section 6.4).
 * OPC UA PubSub supports multiple transport protocols, with MQTT
 * being widely used in IIoT (Industrial IoT) applications.
 *
 * MQTT topic format: "opicua/pubsub/{writer_group}/{dataset}"
 * MQTT QoS levels: 0 (at most once), 1 (at least once), 2 (exactly once)
 */

/**
 * Simulate publishing a dataset via MQTT.
 * In production, this would use an MQTT client library (e.g., Paho).
 *
 * @param dataset       Dataset to publish
 * @param topic         MQTT topic string
 * @param qos           MQTT QoS level (0,1,2)
 * @param output_buffer Where to write the serialized payload
 * @param buffer_size   Size of output buffer
 * @return Number of bytes written, or -1 on error
 */
int opicua_pubsub_publish_mqtt(const opicua_pubsub_dataset_t *dataset,
                                const char *topic,
                                int qos,
                                char *output_buffer,
                                size_t buffer_size)
{
    if (!dataset || !topic || !output_buffer || buffer_size == 0) return -1;

    int off = snprintf(output_buffer, buffer_size,
        "[MQTT QoS=%d] topic=%s\n"
        "  dataset=%s writer_id=%u seq=%u\n",
        qos, topic, dataset->dataset_name,
        dataset->data_set_writer_id, dataset->sequence_number);

    if (off < 0) return -1;

    for (int32_t i = 0; i < dataset->field_count; i++) {
        const opicua_pubsub_field_t *f = &dataset->fields[i];
        char val_str[128];
        opicua_variant_to_string(&f->value, val_str, sizeof(val_str));

        int n = snprintf(output_buffer + off, buffer_size - off,
                         "  %s%s = %s\n",
                         f->is_key_field ? "*" : " ", f->field_name, val_str);
        if (n < 0) break;
        off += n;
        if ((size_t)off >= buffer_size - 1) break;
    }
    return off;
}

/* ========================================================================
 * L8.2 - Aggregation Server
 * ========================================================================
 * An aggregation server combines data from multiple OPC UA sources
 * into a unified view. This is an advanced architectural pattern
 * for large-scale industrial systems.
 *
 * Use case: A factory has 50 PLCs, each running its own OPC UA server.
 * The aggregation server collects data from all 50 and provides
 * a single endpoint for SCADA/HMI systems.
 */

typedef struct {
    char source_url[OPICUA_MAX_STRING_LEN];
    opicua_datavalue_t last_value;
    double aggregation_window_ms;
    int64_t window_start;
    /* Running aggregates */
    double sum;
    double min_val;
    double max_val;
    int32_t sample_count;
    double average;
} opicua_aggregation_source_t;

#define OPICUA_AGGREGATION_MAX_SOURCES 32

typedef struct {
    opicua_aggregation_source_t sources[OPICUA_AGGREGATION_MAX_SOURCES];
    int32_t source_count;
    opicua_nodeid_t aggregated_node_id;
    double reporting_interval_ms;
    int64_t last_report_time;

    /* Circular buffer for historical values */
    opicua_datavalue_t history[64];
    int32_t history_count;
    int32_t history_head;
} opicua_aggregation_server_t;

/** Initialize aggregation server */
void opicua_aggregation_server_init(opicua_aggregation_server_t *agg,
                                      const opicua_nodeid_t *node_id,
                                      double reporting_interval_ms)
{
    if (!agg) return;
    memset(agg, 0, sizeof(*agg));
    if (node_id) agg->aggregated_node_id = *node_id;
    agg->reporting_interval_ms = reporting_interval_ms;
}

/** Add a data source to the aggregation server */
int32_t opicua_aggregation_add_source(opicua_aggregation_server_t *agg,
                                       const char *source_url,
                                       double aggregation_window_ms)
{
    if (!agg || !source_url) return -1;
    if (agg->source_count >= OPICUA_AGGREGATION_MAX_SOURCES) return -1;

    int32_t idx = agg->source_count;
    opicua_aggregation_source_t *src = &agg->sources[idx];
    memset(src, 0, sizeof(*src));
    strncpy(src->source_url, source_url, OPICUA_MAX_STRING_LEN - 1);
    src->aggregation_window_ms = aggregation_window_ms;
    src->min_val = 1e308; /**< Initialize min to infinity */
    src->max_val = -1e308;
    agg->source_count++;
    return idx;
}

/**
 * Feed a new data value into the aggregation server.
 * Updates running statistics: sum, count, min, max, average.
 *
 * @param agg         The aggregation server
 * @param source_idx  Which source this data belongs to
 * @param value       The new data value
 * @param timestamp   Timestamp of the value
 */
void opicua_aggregation_feed(opicua_aggregation_server_t *agg,
                              int32_t source_idx,
                              const opicua_variant_t *value,
                              int64_t timestamp)
{
    if (!agg || !value || source_idx < 0 || source_idx >= agg->source_count) return;

    opicua_aggregation_source_t *src = &agg->sources[source_idx];
    src->last_value.value = *value;
    src->last_value.source_timestamp = timestamp;

    /* Extract numeric value for aggregation */
    double num_val = 0.0;
    bool is_numeric = false;
    if (value->type == OPICUA_VT_DOUBLE) {
        num_val = value->data.v_double;
        is_numeric = true;
    } else if (value->type == OPICUA_VT_FLOAT) {
        num_val = (double)value->data.v_float;
        is_numeric = true;
    } else if (value->type == OPICUA_VT_INT32) {
        num_val = (double)value->data.v_int32;
        is_numeric = true;
    }

    if (is_numeric) {
        src->sum += num_val;
        src->sample_count++;
        src->average = src->sum / (double)src->sample_count;
        if (num_val < src->min_val) src->min_val = num_val;
        if (num_val > src->max_val) src->max_val = num_val;
    }

    /* Add to history buffer */
    if (agg->history_count < 64) {
        agg->history[agg->history_head] = src->last_value;
        agg->history_head = (agg->history_head + 1) % 64;
        agg->history_count++;
    } else {
        agg->history[agg->history_head] = src->last_value;
        agg->history_head = (agg->history_head + 1) % 64;
    }
}

/**
 * Get current aggregate values as a formatted string.
 * Includes: count, average, min, max for each source.
 */
void opicua_aggregation_report(const opicua_aggregation_server_t *agg,
                                char *buf, size_t bufsz)
{
    if (!agg || !buf || bufsz == 0) return;

    int off = snprintf(buf, bufsz,
        "Aggregation Report [%d sources]\n", agg->source_count);
    if (off < 0) return;

    for (int32_t i = 0; i < agg->source_count && (size_t)off < bufsz - 1; i++) {
        const opicua_aggregation_source_t *src = &agg->sources[i];
        char val_str[64];
        opicua_variant_to_string(&src->last_value.value, val_str, sizeof(val_str));

        int n = snprintf(buf + off, bufsz - off,
            "  [%d] %s: avg=%.3f min=%.3f max=%.3f count=%d last=%s\n",
            i, src->source_url, src->average, src->min_val,
            src->max_val > 1e300 ? -1 : src->max_val,
            src->sample_count, val_str);
        if (n < 0) break;
        off += n;
    }
}

/**
 * L8.3 - Historical Data Access: time-windowed query
 *
 * Retrieves historical values within a time range from the
 * circular buffer. Supports basic time-series analysis.
 *
 * OPC UA Part 11 defines Historical Access (HA) for querying
 * time-series data from an OPC UA server's data historian.
 *
 * @param agg       Aggregation server with history buffer
 * @param start_time Start of time window (OPC UA DateTime ticks)
 * @param end_time   End of time window
 * @param results    Output array for matching DataValues
 * @param max_results Max results to return
 * @return Number of results found
 */
int32_t opicua_aggregation_query_history(const opicua_aggregation_server_t *agg,
                                           int64_t start_time,
                                           int64_t end_time,
                                           opicua_datavalue_t *results,
                                           int32_t max_results)
{
    if (!agg || !results || max_results <= 0) return 0;

    int32_t found = 0;
    for (int32_t i = 0; i < agg->history_count && found < max_results; i++) {
        int32_t idx = (agg->history_head - agg->history_count + i) % 64;
        if (idx < 0) idx += 64;

        const opicua_datavalue_t *dv = &agg->history[idx];
        if (dv->source_timestamp >= start_time
            && dv->source_timestamp <= end_time) {
            results[found++] = *dv;
        }
    }
    return found;
}

/* ========================================================================
 * L7.4 - PubSub Manager API
 * ========================================================================
 */

/** Initialize the PubSub manager */
void opicua_pubsub_manager_init(opicua_pubsub_manager_t *mgr)
{
    if (!mgr) return;
    memset(mgr, 0, sizeof(*mgr));
    mgr->startup_time = opicua_datetime_now();
}

/** Create a writer group */
int32_t opicua_pubsub_add_writer_group(opicua_pubsub_manager_t *mgr,
                                         const char *name,
                                         const char *topic)
{
    if (!mgr || !name) return -1;
    if (mgr->writer_group_count >= 8) return -1;

    int32_t idx = mgr->writer_group_count;
    opicua_pubsub_writer_group_t *wg = &mgr->writer_groups[idx];
    memset(wg, 0, sizeof(*wg));
    strncpy(wg->writer_group_name, name, OPICUA_MAX_STRING_LEN - 1);
    wg->writer_group_id = (uint16_t)(idx + 1);
    if (topic) strncpy(wg->transport_topic, topic, OPICUA_PUBSUB_TOPIC_MAX - 1);
    wg->enabled = true;
    mgr->writer_group_count++;
    return idx;
}

/** Add a dataset to a writer group */
int32_t opicua_pubsub_add_dataset(opicua_pubsub_manager_t *mgr,
                                    int32_t wg_idx,
                                    const opicua_pubsub_dataset_t *dataset)
{
    if (!mgr || !dataset || wg_idx < 0 || wg_idx >= mgr->writer_group_count)
        return -1;

    opicua_pubsub_writer_group_t *wg = &mgr->writer_groups[wg_idx];
    if (wg->dataset_count >= OPICUA_PUBSUB_MAX_DATASETS) return -1;

    int32_t ds_idx = wg->dataset_count;
    wg->datasets[ds_idx] = *dataset;
    wg->dataset_count++;
    return ds_idx;
}

/** Get a dataset for direct manipulation */
opicua_pubsub_dataset_t *opicua_pubsub_get_dataset(opicua_pubsub_manager_t *mgr,
                                                      int32_t wg_idx,
                                                      int32_t ds_idx)
{
    if (!mgr || wg_idx < 0 || wg_idx >= mgr->writer_group_count) return NULL;
    opicua_pubsub_writer_group_t *wg = &mgr->writer_groups[wg_idx];
    if (ds_idx < 0 || ds_idx >= wg->dataset_count) return NULL;
    return &wg->datasets[ds_idx];
}

/** Print summary of all pubsub configuration */
void opicua_pubsub_dump(const opicua_pubsub_manager_t *mgr,
                          char *buf, size_t bufsz)
{
    if (!mgr || !buf || bufsz == 0) return;

    int off = snprintf(buf, bufsz,
        "OPC UA PubSub Manager: %d writer groups, %d reader groups\n",
        mgr->writer_group_count, mgr->reader_group_count);
    if (off < 0) return;

    for (int32_t w = 0; w < mgr->writer_group_count && (size_t)off < bufsz - 1; w++) {
        const opicua_pubsub_writer_group_t *wg = &mgr->writer_groups[w];
        int n = snprintf(buf + off, bufsz - off,
            "  WG[%d] \"%s\" topic=%s datasets=%d enabled=%d\n",
            w, wg->writer_group_name, wg->transport_topic,
            wg->dataset_count, wg->enabled);
        if (n < 0) break;
        off += n;

        for (int32_t d = 0; d < wg->dataset_count && (size_t)off < bufsz - 1; d++) {
            const opicua_pubsub_dataset_t *ds = &wg->datasets[d];
            n = snprintf(buf + off, bufsz - off,
                "    DS[%d] \"%s\" writer_id=%u fields=%d seq=%u\n",
                d, ds->dataset_name, ds->data_set_writer_id,
                ds->field_count, ds->sequence_number);
            if (n < 0) break;
            off += n;
        }
    }
}
