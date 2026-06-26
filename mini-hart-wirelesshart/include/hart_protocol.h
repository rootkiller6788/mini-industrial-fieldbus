#ifndef HART_PROTOCOL_H
#define HART_PROTOCOL_H

/**
 * @file hart_protocol.h
 * @brief HART Protocol Layer - Command Handling, Sessions, Multidrop - L1, L2, L5
 *
 * Implements the HART application layer protocol:
 *   - Command classification (Universal, Common Practice, Device-Specific)
 *   - Request/response state machine
 *   - Burst mode management
 *   - Multidrop bus scanning
 *   - Unit code lookup and conversion
 */

#include "hart_core.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef enum {
    HART_CMD_CAT_UNIVERSAL = 0,
    HART_CMD_CAT_COMMON_PRACTICE = 1,
    HART_CMD_CAT_DEVICE_SPECIFIC = 2
} hart_command_category_t;

typedef struct {
    uint8_t command_number;
    hart_command_category_t category;
    uint8_t min_request_len;
    uint8_t max_request_len;
    uint8_t min_response_len;
    uint8_t max_response_len;
    bool requires_write_protect_check;
} hart_command_info_t;

typedef enum {
    HART_SESSION_IDLE,
    HART_SESSION_ACTIVE,
    HART_SESSION_BURST,
    HART_SESSION_ERROR
} hart_session_state_t;

typedef struct {
    hart_device_t device;
    hart_session_state_t session_state;
    hart_frame_t last_request;
    hart_frame_t last_response;
    uint32_t transaction_count;
    uint32_t error_count;
    uint32_t burst_interval_ms;
    bool burst_enabled;
    uint8_t burst_trigger_mode;
    double burst_trigger_value;
} hart_device_session_t;

typedef struct {
    uint8_t trigger_mode;
    uint8_t command_to_send;
    double trigger_level;
    uint32_t min_update_period_ms;
    uint32_t max_update_period_ms;
} hart_burst_config_t;

typedef struct {
    uint8_t unit_code;
    char unit_name[16];
    char unit_abbrev[8];
    double scale_factor;
    double offset;
} hart_unit_entry_t;

/* L2: Session management */
void hart_session_init(hart_device_session_t *session);
void hart_session_set_burst(hart_device_session_t *session,
                             const hart_burst_config_t *config);
bool hart_session_is_bursting(const hart_device_session_t *session);

/* L2: Command dispatch - process a request, generate response */
uint8_t hart_dispatch_command(hart_device_session_t *session,
                               const hart_frame_t *request,
                               hart_frame_t *response);
const hart_command_info_t *hart_lookup_command(uint8_t command_number);

/* L2: Frame construction helpers */
void hart_build_request_master(hart_frame_t *frame, uint8_t poll_addr,
                                uint8_t command, const uint8_t *data,
                                uint8_t data_len, bool primary_master);
void hart_build_response_slave(hart_frame_t *frame, const hart_unique_id_t *uid,
                                uint8_t command, const uint8_t *data,
                                uint8_t data_len, uint8_t rc0, uint8_t rc1);

/* L5: Frame serialization to/from wire format */
uint32_t hart_serialize_frame(const hart_frame_t *frame, uint8_t *wire_buf,
                               uint32_t max_len);
bool hart_deserialize_frame(const uint8_t *wire_buf, uint32_t wire_len,
                             hart_frame_t *frame);

/* L4: Frame timing constraints (per HART spec) */
double hart_min_response_time_ms(void);
double hart_max_response_time_ms(void);
double hart_frame_duration_ms(const hart_frame_t *frame);

/* L5: Address filtering */
bool hart_address_match_short(const hart_frame_t *frame, uint8_t poll_addr);
bool hart_address_match_long(const hart_frame_t *frame,
                              const hart_unique_id_t *uid);
bool hart_is_broadcast(const hart_frame_t *frame);

/* L6: Multidrop bus scanning */
typedef void (*hart_scan_callback_t)(uint8_t poll_addr,
                                      const hart_unique_id_t *uid,
                                      void *user_data);
uint32_t hart_scan_multidrop(hart_device_session_t *master,
                              hart_scan_callback_t callback, void *user_data);

/* L2: Burst mode listener */
typedef void (*hart_burst_callback_t)(const hart_frame_t *burst_frame,
                                       void *user_data);
void hart_burst_listener_register(hart_burst_callback_t callback,
                                   void *user_data);

/* L1: Engineering unit code table */
const hart_unit_entry_t *hart_lookup_unit(uint8_t unit_code);
double hart_convert_units(double value, uint8_t from_unit, uint8_t to_unit);

#endif
