/**
 * opicua_session.c - OPC UA Session Management
 * (L2 Core Concepts, L4 Fundamental Laws)
 *
 * Implements the session lifecycle state machine per IEC 62541-4.
 *
 * Session states: CLOSED -> CREATING -> CREATED -> ACTIVATING -> ACTIVE -> CLOSING -> CLOSED
 *
 * L4.2: Session timeout invariant — a session MUST be closed if no service
 * request is received within the negotiated revisedSessionTimeout.
 *
 * L4.7: Session uniqueness invariant — no two active sessions may share
 * the same session_id.
 */

#include "opicua_session.h"
#include "opicua_types.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* ========================================================================
 * L2.5 - Server Initialization
 * ========================================================================
 */
void opicua_server_init(opicua_server_t *server, const opicua_server_config_t *config)
{
    if (!server) return;
    memset(server, 0, sizeof(*server));
    if (config) {
        server->config = *config;
    }
    server->next_session_id = 1;
    server->startup_time = opicua_datetime_now();
    server->running = true;
}

void opicua_server_shutdown(opicua_server_t *server)
{
    if (!server) return;
    /* Close all active sessions */
    for (int32_t i = 0; i < server->session_count; i++) {
        if (server->sessions[i].state == OPICUA_SESSION_ACTIVE) {
            server->sessions[i].state = OPICUA_SESSION_CLOSED;
        }
    }
    server->running = false;
}

bool opicua_server_is_running(const opicua_server_t *server)
{
    return server && server->running;
}

/* ========================================================================
 * L2.6 - Create Session (OPC UA Part 4 section 5.6.2.2)
 * ========================================================================
 * Creates a new session in CREATED state. Client must subsequently
 * call ActivateSession to transition to ACTIVE.
 *
 * Negotiated parameters:
 *   session_timeout: min(requested_timeout, server_max_timeout)
 *   max_response_message_size: server's configured maximum
 *
 * Returns: session_id on success (non-zero), 0 on failure.
 * out_status: OPICUA_STATUS_GOOD or error code.
 */
uint32_t opicua_server_create_session(opicua_server_t *server,
                                       const opicua_app_description_t *client_desc,
                                       const char *session_name,
                                       double requested_timeout_ms,
                                       opicua_statuscode_t *out_status)
{
    if (!server || !client_desc) {
        if (out_status) *out_status = OPICUA_STATUS_BAD_INTERNALERROR;
        return 0;
    }

    if (server->session_count >= OPICUA_MAX_SESSIONS) {
        if (out_status) *out_status = OPICUA_STATUS_BAD_OUTOFMEMORY;
        return 0;
    }

    /* Allocate new session */
    int32_t idx = server->session_count;
    opicua_session_t *session = &server->sessions[idx];

    memset(session, 0, sizeof(*session));
    session->session_id = server->next_session_id++;
    session->state = OPICUA_SESSION_CREATING;

    /* Generate random session token (simplified: deterministic for testing) */
    for (int i = 0; i < OPICUA_SESSION_ID_LEN; i++) {
        session->session_token[i] = (uint8_t)((session->session_id * 31 + i * 7) & 0xFF);
    }

    /* Copy client description */
    session->client_description = *client_desc;

    if (session_name) {
        strncpy(session->session_name, session_name, OPICUA_MAX_STRING_LEN - 1);
    }

    /* Negotiate timeout */
    if (requested_timeout_ms <= 0) {
        requested_timeout_ms = server->config.default_session_timeout_ms;
    }
    if (requested_timeout_ms > server->config.default_session_timeout_ms) {
        session->revised_session_timeout_ms = server->config.default_session_timeout_ms;
    } else {
        session->revised_session_timeout_ms = requested_timeout_ms;
    }

    session->max_response_message_size = 16777216; /* 16 MB default */
    session->max_request_age_ms = server->config.max_request_age_ms;
    session->created_at = opicua_datetime_now();
    session->last_activity_at = session->created_at;

    session->state = OPICUA_SESSION_CREATED;
    server->session_count++;

    if (out_status) *out_status = OPICUA_STATUS_GOOD;
    return session->session_id;
}

/* ========================================================================
 * L2.7 - Activate Session (OPC UA Part 4 section 5.6.2.3)
 * ========================================================================
 * Transitions session from CREATED to ACTIVE after client authentication.
 * In a real OPC UA server, this would validate the client certificate
 * and user identity token against the server's trust list.
 */
opicua_statuscode_t opicua_server_activate_session(opicua_server_t *server,
                                                    uint32_t session_id,
                                                    opicua_user_token_type_t token_type,
                                                    const uint8_t *auth_proof,
                                                    size_t proof_len)
{
    if (!server) return OPICUA_STATUS_BAD_INTERNALERROR;

    opicua_session_t *session = opicua_server_find_session(server, session_id);
    if (!session) return OPICUA_STATUS_BAD_SESSIONIDINVALID;

    if (session->state != OPICUA_SESSION_CREATED) {
        return OPICUA_STATUS_BAD_INTERNALERROR;
    }

    session->state = OPICUA_SESSION_ACTIVATING;

    /* Authentication policy check */
    if (token_type == OPICUA_USERTOKEN_ANONYMOUS && !server->config.allow_anonymous) {
        session->state = OPICUA_SESSION_CREATED;
        return OPICUA_STATUS_BAD_CERTIFICATEINVALID;
    }

    if (token_type == OPICUA_USERTOKEN_USERNAME && !server->config.allow_username_password) {
        session->state = OPICUA_SESSION_CREATED;
        return OPICUA_STATUS_BAD_CERTIFICATEINVALID;
    }

    /* Simplified authentication: store a hash of the proof token */
    if (auth_proof && proof_len > 0) {
        /* Simple hash into auth token buffer; real impl uses SHA-256 */
        size_t copy_len = proof_len < OPICUA_AUTH_TOKEN_LEN ? proof_len : OPICUA_AUTH_TOKEN_LEN;
        memcpy(session->authentication_token, auth_proof, copy_len);
        for (size_t i = copy_len; i < OPICUA_AUTH_TOKEN_LEN; i++) {
            session->authentication_token[i] = (uint8_t)(i * 41 + copy_len);
        }
    }

    session->user_token_type = token_type;
    session->activated_at = opicua_datetime_now();
    session->last_activity_at = session->activated_at;
    session->state = OPICUA_SESSION_ACTIVE;

    return OPICUA_STATUS_GOOD;
}

/* ========================================================================
 * L2.8 - Close Session (OPC UA Part 4 section 5.6.2.4)
 * ========================================================================
 */
opicua_statuscode_t opicua_server_close_session(opicua_server_t *server,
                                                 uint32_t session_id)
{
    if (!server) return OPICUA_STATUS_BAD_INTERNALERROR;

    opicua_session_t *session = opicua_server_find_session(server, session_id);
    if (!session) return OPICUA_STATUS_BAD_SESSIONIDINVALID;

    if (session->state != OPICUA_SESSION_ACTIVE &&
        session->state != OPICUA_SESSION_CREATED) {
        return OPICUA_STATUS_BAD_SESSIONCLOSED;
    }

    session->state = OPICUA_SESSION_CLOSING;
    session->state = OPICUA_SESSION_CLOSED;
    return OPICUA_STATUS_GOOD;
}

/* ========================================================================
 * Find Session by ID
 * ========================================================================
 */
opicua_session_t *opicua_server_find_session(opicua_server_t *server,
                                              uint32_t session_id)
{
    if (!server || session_id == 0) return NULL;
    for (int32_t i = 0; i < server->session_count; i++) {
        if (server->sessions[i].session_id == session_id &&
            server->sessions[i].state != OPICUA_SESSION_CLOSED) {
            return &server->sessions[i];
        }
    }
    return NULL;
}

/* ========================================================================
 * L4.2 - Session Timeout Management
 * ========================================================================
 * Theorem: A session is valid <=>
 *   (state == ACTIVE) AND (now - last_activity) < revised_session_timeout_ms.
 *
 * Timeout is checked in 100ns ticks: 1 ms = 10,000 ticks.
 */
bool opicua_session_is_valid(const opicua_session_t *session, int64_t now_ticks)
{
    if (!session) return false;
    if (session->state != OPICUA_SESSION_ACTIVE) return false;

    int64_t elapsed_ticks = now_ticks - session->last_activity_at;
    int64_t timeout_ticks = (int64_t)(session->revised_session_timeout_ms * 10000.0);
    return elapsed_ticks < timeout_ticks;
}

/* Purge expired sessions: close and compact the session array.
 * Returns number of sessions purged. */
int32_t opicua_server_purge_expired_sessions(opicua_server_t *server,
                                              int64_t now_ticks)
{
    if (!server) return 0;
    int32_t purged = 0;

    for (int32_t i = 0; i < server->session_count; ) {
        opicua_session_t *session = &server->sessions[i];
        if (session->state == OPICUA_SESSION_CLOSED) {
            /* Remove closed sessions immediately */
            server->sessions[i] = server->sessions[server->session_count - 1];
            server->session_count--;
            purged++;
            continue;
        }
        if (session->state == OPICUA_SESSION_ACTIVE &&
            !opicua_session_is_valid(session, now_ticks)) {
            session->state = OPICUA_SESSION_CLOSED;
            server->sessions[i] = server->sessions[server->session_count - 1];
            server->session_count--;
            purged++;
            continue;
        }
        i++;
    }
    return purged;
}

/* Update last_activity_at timestamp (called on every service request) */
void opicua_session_touch(opicua_session_t *session, int64_t now_ticks)
{
    if (!session) return;
    session->last_activity_at = now_ticks;
}

/* ========================================================================
 * Request Handle Allocation
 * ========================================================================
 * Monotonically increasing handle for request/response correlation.
 * In a real server, this would use atomic operations for thread safety.
 */
uint32_t opicua_session_alloc_request_handle(opicua_session_t *session)
{
    if (!session) return 0;
    return ++session->last_request_handle;
}

/* ========================================================================
 * Endpoint Management
 * ========================================================================
 */
int32_t opicua_server_add_endpoint(opicua_server_t *server,
                                    const opicua_endpoint_t *ep)
{
    if (!server || !ep) return -1;
    if (server->config.num_endpoints >= OPICUA_MAX_ENDPOINTS) return -1;

    server->config.endpoints[server->config.num_endpoints] = *ep;
    return server->config.num_endpoints++;
}

const opicua_endpoint_t *opicua_server_find_endpoint(
    const opicua_server_t *server, const char *url)
{
    if (!server || !url) return NULL;
    for (int32_t i = 0; i < server->config.num_endpoints; i++) {
        if (strncmp(server->config.endpoints[i].endpoint_url, url,
                    OPICUA_MAX_STRING_LEN) == 0) {
            return &server->config.endpoints[i];
        }
    }
    return NULL;
}

/* ========================================================================
 * Session Dump (Debug)
 * ========================================================================
 */
void opicua_session_dump(const opicua_session_t *session, char *buf, size_t bufsz)
{
    if (!session || !buf || bufsz == 0) return;

    const char *state_names[] = {
        "CLOSED", "CREATING", "CREATED", "ACTIVATING", "ACTIVE", "CLOSING"
    };
    const char *sname = (session->state <= OPICUA_SESSION_CLOSING)
        ? state_names[session->state] : "UNKNOWN";

    char created_str[64], active_str[64];
    opicua_datetime_to_string(session->created_at, created_str, sizeof(created_str));
    opicua_datetime_to_string(session->last_activity_at, active_str, sizeof(active_str));

    snprintf(buf, bufsz,
        "Session[%u] state=%s name=%s timeout=%.0fms\n"
        "  created=%s last_activity=%s user_type=%d",
        session->session_id, sname, session->session_name,
        session->revised_session_timeout_ms,
        created_str, active_str, (int)session->user_token_type);
}
