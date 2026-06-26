/**
 * opicua_types.h - OPC UA Core Type Definitions (L1: Definitions)
 *
 * Implements the OPC UA built-in type system per IEC 62541 Part 6.
 * OPC UA defines 25 built-in types; this header covers the subset essential
 * for address space operations, data encoding, and session management.
 *
 * Reference: Mahnke, Leitner, Damm "OPC Unified Architecture" (2009)
 *            IEC 62541-6:2020 "Mappings"
 */

#ifndef OPICUA_TYPES_H
#define OPICUA_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================
 * L1.1 - NodeId Type (OPC UA Part 3 section 8.2)
 * ========================================================================
 * A NodeId uniquely identifies a node in the OPC UA address space.
 * Two forms: numeric (namespace+id) and string (namespace+text).
 * Encoding byte flag specifies the wire format (see opicua_encoding.h).
 */

#define OPICUA_NODEID_MAX_STRING    128
#define OPICUA_NODEID_MAX_OPAQUE    64
#define OPICUA_NAMESPACE_MAX        65535
#define OPICUA_NODEID_NUMERIC_MAX   0xFFFFFFFFU

typedef enum {
    OPICUA_IDTYPE_NUMERIC = 0,
    OPICUA_IDTYPE_STRING  = 1,
    OPICUA_IDTYPE_GUID    = 2,
    OPICUA_IDTYPE_OPAQUE  = 3
} opicua_idtype_t;

typedef struct {
    uint16_t namespace_index;
    opicua_idtype_t id_type;
    union {
        uint32_t numeric;
        char string[OPICUA_NODEID_MAX_STRING];
        uint8_t guid[16];
        struct {
            uint8_t data[OPICUA_NODEID_MAX_OPAQUE];
            size_t length;
        } opaque;
    } identifier;
} opicua_nodeid_t;

/* ========================================================================
 * L1.2 - NodeClass (OPC UA Part 3 section 8.30)
 * ========================================================================
 * OPC UA defines 8 NodeClass values. Each node belongs to exactly one class.
 */
typedef enum {
    OPICUA_NODECLASS_OBJECT         = 1,
    OPICUA_NODECLASS_VARIABLE       = 2,
    OPICUA_NODECLASS_METHOD         = 4,
    OPICUA_NODECLASS_OBJECTTYPE     = 8,
    OPICUA_NODECLASS_VARIABLETYPE   = 16,
    OPICUA_NODECLASS_REFERENCETYPE  = 32,
    OPICUA_NODECLASS_DATATYPE       = 64,
    OPICUA_NODECLASS_VIEW           = 128
} opicua_nodeclass_t;

/* ========================================================================
 * L1.3 - StatusCode (OPC UA Part 4 section 7.40)
 * ========================================================================
 * Every service result carries a StatusCode.
 * Bit layout: 2-bit severity + 14-bit code + 16-bit flags.
 */
typedef uint32_t opicua_statuscode_t;

#define OPICUA_STATUS_GOOD                      0x00000000U
#define OPICUA_STATUS_GOOD_COMPLETESASYNCH      0x00200000U
#define OPICUA_STATUS_BAD_UNEXPECTEDERROR      0x80010000U
#define OPICUA_STATUS_BAD_INTERNALERROR        0x80020000U
#define OPICUA_STATUS_BAD_OUTOFMEMORY          0x80030000U
#define OPICUA_STATUS_BAD_NODEIDUNKNOWN        0x80340000U
#define OPICUA_STATUS_BAD_ATTRIBUTEIDINVALID   0x80350000U
#define OPICUA_STATUS_BAD_TYPEMISMATCH         0x80740000U
#define OPICUA_STATUS_BAD_TIMEOUT              0x800A0000U
#define OPICUA_STATUS_BAD_SESSIONIDINVALID     0x80250000U
#define OPICUA_STATUS_BAD_SESSIONCLOSED        0x80260000U
#define OPICUA_STATUS_BAD_SECURECHANNELCLOSED  0x80860000U
#define OPICUA_STATUS_BAD_CERTIFICATEINVALID   0x80160000U
#define OPICUA_STATUS_UNCERTAIN                 0x40000000U

/* ========================================================================
 * L1.4 - Variant: Discriminated Union of Built-in Types
 * ========================================================================
 * The Variant type can hold any OPC UA built-in type value
 * (IEC 62541-6 section 5.2.2.16). Tagged union representation.
 */
typedef enum {
    OPICUA_VT_NULL        = 0,
    OPICUA_VT_BOOLEAN     = 1,
    OPICUA_VT_SBYTE       = 2,
    OPICUA_VT_BYTE        = 3,
    OPICUA_VT_INT16       = 4,
    OPICUA_VT_UINT16      = 5,
    OPICUA_VT_INT32       = 6,
    OPICUA_VT_UINT32      = 7,
    OPICUA_VT_INT64       = 8,
    OPICUA_VT_UINT64      = 9,
    OPICUA_VT_FLOAT       = 10,
    OPICUA_VT_DOUBLE      = 11,
    OPICUA_VT_STRING      = 12,
    OPICUA_VT_DATETIME    = 13,
    OPICUA_VT_GUID        = 14,
    OPICUA_VT_BYTESTRING  = 15,
    OPICUA_VT_XMLELEMENT  = 16,
    OPICUA_VT_NODEID      = 17,
    OPICUA_VT_STATUSCODE  = 19,
    OPICUA_VT_QUALIFIEDNAME = 20,
    OPICUA_VT_LOCALIZEDTEXT = 21,
    OPICUA_VT_DATAVALUE   = 23,
    OPICUA_VT_ARRAY_BOOL  = 101,
    OPICUA_VT_ARRAY_INT32 = 102,
    OPICUA_VT_ARRAY_DOUBLE= 103
} opicua_variant_type_t;

typedef struct opicua_variant_t opicua_variant_t;
typedef struct opicua_datavalue_t opicua_datavalue_t;

#define OPICUA_MAX_STRING_LEN   256
#define OPICUA_MAX_ARRAY_LEN    64

struct opicua_variant_t {
    opicua_variant_type_t type;
    int32_t array_length;
    union {
        bool                    v_bool;
        int8_t                  v_sbyte;
        uint8_t                 v_byte;
        int16_t                 v_int16;
        uint16_t                v_uint16;
        int32_t                 v_int32;
        uint32_t                v_uint32;
        int64_t                 v_int64;
        uint64_t                v_uint64;
        float                   v_float;
        double                  v_double;
        char                    v_string[OPICUA_MAX_STRING_LEN];
        int64_t                 v_datetime;
        uint8_t                 v_guid[16];
        struct { uint8_t data[OPICUA_MAX_STRING_LEN]; size_t len; } v_bytestring;
        opicua_nodeid_t         v_nodeid;
        opicua_statuscode_t     v_statuscode;
        bool                    v_bool_array[OPICUA_MAX_ARRAY_LEN];
        int32_t                 v_int32_array[OPICUA_MAX_ARRAY_LEN];
        double                  v_double_array[OPICUA_MAX_ARRAY_LEN];
    } data;
};

/* ========================================================================
 * L1.5 - DataValue (OPC UA Part 4 section 7.11)
 * ========================================================================
 * Encapsulates a Variant value with status and timestamps.
 * SourceTimestamp: when the data source measured/sampled the value.
 * ServerTimestamp: when the server received/processed it.
 */
struct opicua_datavalue_t {
    opicua_variant_t value;
    opicua_statuscode_t status;
    int64_t source_timestamp;
    int64_t server_timestamp;
    uint16_t source_picoseconds;
    uint16_t server_picoseconds;
};

/* ========================================================================
 * L1.6 - QualifiedName and LocalizedText
 * ========================================================================
 * QualifiedName: namespace-qualified name for BrowseName attribute.
 * LocalizedText: text with locale for DisplayName and Description.
 */
typedef struct {
    uint16_t namespace_index;
    char name[OPICUA_MAX_STRING_LEN];
} opicua_qualifiedname_t;

typedef struct {
    char locale[8];
    char text[OPICUA_MAX_STRING_LEN];
} opicua_localizedtext_t;

/* ========================================================================
 * L1.7 - Node: Core Address Space Element
 * ========================================================================
 * Every node has NodeId, NodeClass, BrowseName, DisplayName, Description.
 * Variable nodes additionally hold a DataValue. References connect nodes.
 */
#define OPICUA_MAX_REFERENCES    32
#define OPICUA_MAX_DESCRIPTION  256

typedef struct {
    opicua_nodeid_t source_id;
    opicua_nodeid_t target_id;
    opicua_nodeid_t reference_type_id;
    bool is_forward;
} opicua_reference_t;

typedef struct {
    opicua_nodeid_t node_id;
    opicua_nodeclass_t node_class;
    opicua_qualifiedname_t browse_name;
    opicua_localizedtext_t display_name;
    char description[OPICUA_MAX_DESCRIPTION];
    opicua_nodeid_t type_definition;
    bool has_value;
    opicua_datavalue_t data_value;
    int32_t value_rank;
    opicua_nodeid_t data_type;
    int32_t num_references;
    opicua_reference_t references[OPICUA_MAX_REFERENCES];
} opicua_node_t;

/* ========================================================================
 * L1.8 - Security and Session Types
 * ========================================================================
 */
typedef enum {
    OPICUA_SECURITY_NONE               = 0,
    OPICUA_SECURITY_SIGN               = 1,
    OPICUA_SECURITY_SIGNANDENCRYPT     = 2
} opicua_message_security_mode_t;

typedef enum {
    OPICUA_SECPOL_NONE                    = 0,
    OPICUA_SECPOL_BASIC128RSA15           = 1,
    OPICUA_SECPOL_BASIC256                = 2,
    OPICUA_SECPOL_BASIC256SHA256          = 3,
    OPICUA_SECPOL_AES128_SHA256_RSAOAEP   = 4,
    OPICUA_SECPOL_AES256_SHA256_RSAPSS    = 5
} opicua_security_policy_t;

typedef enum {
    OPICUA_USERTOKEN_ANONYMOUS   = 0,
    OPICUA_USERTOKEN_USERNAME    = 1,
    OPICUA_USERTOKEN_CERTIFICATE = 2,
    OPICUA_USERTOKEN_ISSUEDTOKEN = 3
} opicua_user_token_type_t;

typedef struct {
    char application_uri[OPICUA_MAX_STRING_LEN];
    char product_uri[OPICUA_MAX_STRING_LEN];
    opicua_localizedtext_t application_name;
    char discovery_url[OPICUA_MAX_STRING_LEN];
} opicua_app_description_t;

/* ========================================================================
 * L1.9 - EndpointDescription
 * ========================================================================
 * Describes a server endpoint for client discovery (Part 4 section 7.14).
 */
typedef struct {
    char endpoint_url[OPICUA_MAX_STRING_LEN];
    opicua_app_description_t server;
    opicua_message_security_mode_t security_mode;
    opicua_security_policy_t security_policy_uri;
    opicua_user_token_type_t user_token_types[4];
    int32_t num_user_tokens;
    char transport_profile_uri[OPICUA_MAX_STRING_LEN];
} opicua_endpoint_t;

/* ========================================================================
 * L1.10 - Function Declarations
 * ======================================================================== */

/* NodeId operations */
bool opicua_nodeid_equal(const opicua_nodeid_t *a, const opicua_nodeid_t *b);
uint32_t opicua_nodeid_hash(const opicua_nodeid_t *nid);
int opicua_nodeid_to_string(const opicua_nodeid_t *nid, char *buf, size_t bufsz);
void opicua_nodeid_copy(opicua_nodeid_t *dst, const opicua_nodeid_t *src);
bool opicua_nodeid_is_null(const opicua_nodeid_t *nid);

/* Variant operations */
void opicua_variant_set_bool(opicua_variant_t *v, bool val);
void opicua_variant_set_int32(opicua_variant_t *v, int32_t val);
void opicua_variant_set_double(opicua_variant_t *v, double val);
void opicua_variant_set_string(opicua_variant_t *v, const char *str);
void opicua_variant_set_datetime(opicua_variant_t *v, int64_t ticks);
void opicua_variant_set_nodeid(opicua_variant_t *v, const opicua_nodeid_t *nid);
void opicua_variant_set_null(opicua_variant_t *v);
void opicua_variant_set_statuscode(opicua_variant_t *v, opicua_statuscode_t sc);
void opicua_variant_set_float(opicua_variant_t *v, float val);
void opicua_variant_set_uint32(opicua_variant_t *v, uint32_t val);
void opicua_variant_set_int64(opicua_variant_t *v, int64_t val);

bool opicua_variant_get_bool(const opicua_variant_t *v, bool *out);
bool opicua_variant_get_int32(const opicua_variant_t *v, int32_t *out);
bool opicua_variant_get_double(const opicua_variant_t *v, double *out);
bool opicua_variant_get_string(const opicua_variant_t *v, const char **out);
bool opicua_variant_get_datetime(const opicua_variant_t *v, int64_t *out);
bool opicua_variant_get_float(const opicua_variant_t *v, float *out);
bool opicua_variant_get_uint32(const opicua_variant_t *v, uint32_t *out);
bool opicua_variant_equal(const opicua_variant_t *a, const opicua_variant_t *b);
int opicua_variant_to_string(const opicua_variant_t *v, char *buf, size_t bufsz);

/* DataValue operations */
void opicua_datavalue_init(opicua_datavalue_t *dv);
void opicua_datavalue_set(opicua_datavalue_t *dv, const opicua_variant_t *value,
                           opicua_statuscode_t status, int64_t source_ts, int64_t server_ts);
bool opicua_datavalue_is_source_older_than(const opicua_datavalue_t *dv, int64_t ticks);
int64_t opicua_datavalue_age_ms(const opicua_datavalue_t *dv, int64_t now_ticks);

/* Timestamp / DateTime utilities */
int64_t opicua_datetime_now(void);
int64_t opicua_datetime_from_unix(int64_t unix_seconds);
int64_t opicua_datetime_to_unix(int64_t ticks);
void opicua_datetime_to_string(int64_t ticks, char *buf, size_t bufsz);

/* StatusCode utilities */
static inline bool opicua_status_is_good(opicua_statuscode_t sc) {
    return (sc & 0xC0000000U) == 0;
}
static inline bool opicua_status_is_bad(opicua_statuscode_t sc) {
    return (sc & 0xC0000000U) == 0x80000000U;
}
static inline bool opicua_status_is_uncertain(opicua_statuscode_t sc) {
    return (sc & 0xC0000000U) == 0x40000000U;
}

/* Constructor macros */
#define opicua_make_numeric_id(ns, id) \
    ((opicua_nodeid_t){.namespace_index=(ns), .id_type=OPICUA_IDTYPE_NUMERIC, \
     .identifier.numeric=(id)})

#ifdef __cplusplus
}
#endif

#endif /* OPICUA_TYPES_H */
