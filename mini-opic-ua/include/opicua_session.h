/**
 * opicua_session.h - OPC UA Session Management (L2 Concepts, L4 Laws)
 *
 * A Session is a long-lived logical connection between client and server.
 * It maintains authentication state, negotiated parameters, and namespace
 * table. Sessions are independent of the underlying secure channel.
 *
 * Session Lifecycle (OPC UA Part 4 section 5.6):
 *   1. CreateSession  - client requests session
 *   2. ActivateSession - client authenticates
 *   3. ... service calls ...
 *   4. CloseSession    - client or server terminates
 *
 * L4: Session Timeout Invariant:
 *   A session shall be closed if no service request is received within
 *   the revisedSessionTimeout (ms). Server may revoke at any time
 *   after timeout expiration.
 *
 * Reference: IEC 62541-4:2020 "Services"
 */

#ifndef OPICUA_SESSION_H
#define OPICUA_SESSION_H

#include "opicua_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPICUA_MAX_SESSIONS          16
#define OPICUA_SESSION_ID_LEN        32
#define OPICUA_AUTH_TOKEN_LEN        64
#define OPICUA_MAX_ENDPOINTS         8

/* Session state machine states */
typedef enum {
    OPICUA_SESSION_CLOSED      = 0,
    OPICUA_SESSION_CREATING    = 1,
    OPICUA_SESSION_CREATED     = 2,
    OPICUA_SESSION_ACTIVATING  = 3,
    OPICUA_SESSION_ACTIVE      = 4,
    OPICUA_SESSION_CLOSING     = 5
} opicua_session_state_t;

/* Session structure */
typedef struct {
    uint32_t session_id;
    opicua_session_state_t state;
    uint8_t session_token[OPICUA_SESSION_ID_LEN];
    uint8_t authentication_token[OPICUA_AUTH_TOKEN_LEN];

    double revised_session_timeout_ms;
    double max_response_message_size;
    uint32_t max_request_age_ms;

    opicua_app_description_t client_description;
    char session_name[OPICUA_MAX_STRING_LEN];
    opicua_user_token_type_t user_token_type;

    int64_t created_at;
    int64_t activated_at;
    int64_t last_activity_at;

    char namespace_uris[16][OPICUA_MAX_STRING_LEN];
    int32_t num_namespaces;

    uint32_t last_request_handle;
} opicua_session_t;

/* Server configuration */
typedef struct {
    opicua_app_description_t server_description;
    opicua_endpoint_t endpoints[OPICUA_MAX_ENDPOINTS];
    int32_t num_endpoints;
    double default_session_timeout_ms;
    uint32_t max_session_count;
    uint32_t max_request_age_ms;
    bool allow_anonymous;
    bool allow_username_password;
} opicua_server_config_t;

/* Server instance */
typedef struct {
    opicua_server_config_t config;
    opicua_session_t sessions[OPICUA_MAX_SESSIONS];
    int32_t session_count;
    uint32_t next_session_id;
    int64_t startup_time;
    bool running;
} opicua_server_t;

/* ---- API ---- */

void opicua_server_init(opicua_server_t *server, const opicua_server_config_t *config);
void opicua_server_shutdown(opicua_server_t *server);
bool opicua_server_is_running(const opicua_server_t *server);

/* Session lifecycle: OPC UA Part 4 section 5.6.2 */
uint32_t opicua_server_create_session(opicua_server_t *server,
                                       const opicua_app_description_t *client_desc,
                                       const char *session_name,
                                       double requested_timeout_ms,
                                       opicua_statuscode_t *out_status);

opicua_statuscode_t opicua_server_activate_session(opicua_server_t *server,
                                                    uint32_t session_id,
                                                    opicua_user_token_type_t token_type,
                                                    const uint8_t *auth_proof,
                                                    size_t proof_len);

opicua_statuscode_t opicua_server_close_session(opicua_server_t *server,
                                                 uint32_t session_id);

opicua_session_t *opicua_server_find_session(opicua_server_t *server, uint32_t session_id);

/* L4.2 - Session Timeout Management */
bool opicua_session_is_valid(const opicua_session_t *session, int64_t now_ticks);
int32_t opicua_server_purge_expired_sessions(opicua_server_t *server, int64_t now_ticks);
void opicua_session_touch(opicua_session_t *session, int64_t now_ticks);

/* Request handle allocation */
uint32_t opicua_session_alloc_request_handle(opicua_session_t *session);

/* Endpoint management */
int32_t opicua_server_add_endpoint(opicua_server_t *server, const opicua_endpoint_t *ep);
const opicua_endpoint_t *opicua_server_find_endpoint(const opicua_server_t *server,
                                                      const char *url);

/* Debug dump */
void opicua_session_dump(const opicua_session_t *session, char *buf, size_t bufsz);

#ifdef __cplusplus
}
#endif

#endif /* OPICUA_SESSION_H */
