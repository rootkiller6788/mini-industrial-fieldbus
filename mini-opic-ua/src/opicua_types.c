/**
 * opicua_types.c - OPC UA Type Operations (L1 Definitions, L3 Math Structures)
 *
 * Implements comparison, hashing, string conversion, and manipulation
 * functions for all core OPC UA types defined in opicua_types.h.
 *
 * Each function implements exactly one independent knowledge point:
 *   - NodeId comparison: namespace + identifier type + identifier value
 *   - NodeId hashing: Jenkins OAAT for hash table use
 *   - Variant get/set: type-safe tagged union access
 *   - Variant equality: deep comparison across all built-in types
 *   - DateTime: Windows FILETIME epoch conversion
 *   - StatusCode: severity bitfield extraction
 *   - DataValue: timestamp management and age calculation
 */

#include "opicua_types.h"
#include <string.h>
#include <stdio.h>
#include <time.h>

/* ========================================================================
 * L1.1 - NodeId Equality (OPC UA Part 3 section 8.2.3)
 * ========================================================================
 * Two NodeIds are equal iff they share the same namespace_index,
 * id_type, and identifier value. Opaque identifiers additionally
 * compare the length field. Implements value-type equality.
 *
 * Complexity: O(1) for numeric, O(n) for string/opaque.
 */
bool opicua_nodeid_equal(const opicua_nodeid_t *a, const opicua_nodeid_t *b)
{
    if (!a || !b) return false;
    if (a->namespace_index != b->namespace_index) return false;
    if (a->id_type != b->id_type) return false;

    switch (a->id_type) {
    case OPICUA_IDTYPE_NUMERIC:
        return a->identifier.numeric == b->identifier.numeric;
    case OPICUA_IDTYPE_STRING:
        return strncmp(a->identifier.string, b->identifier.string,
                       OPICUA_NODEID_MAX_STRING) == 0;
    case OPICUA_IDTYPE_GUID:
        return memcmp(a->identifier.guid, b->identifier.guid, 16) == 0;
    case OPICUA_IDTYPE_OPAQUE:
        if (a->identifier.opaque.length != b->identifier.opaque.length)
            return false;
        return memcmp(a->identifier.opaque.data, b->identifier.opaque.data,
                      a->identifier.opaque.length) == 0;
    default:
        return false;
    }
}

/* ========================================================================
 * L1.2 - NodeId Hash (Jenkins one-at-a-time, Bob Jenkins 1997)
 * ========================================================================
 * Produces a 32-bit hash with good avalanche properties for
 * hash-table-based node lookup. Complexity: O(n) byte-length.
 */
uint32_t opicua_nodeid_hash(const opicua_nodeid_t *nid)
{
    if (!nid) return 0;
    uint32_t hash = 0;
    size_t i;

    hash += nid->namespace_index;
    hash += (hash << 10); hash ^= (hash >> 6);

    hash += (uint32_t)nid->id_type;
    hash += (hash << 10); hash ^= (hash >> 6);

    switch (nid->id_type) {
    case OPICUA_IDTYPE_NUMERIC:
        hash += nid->identifier.numeric;
        break;
    case OPICUA_IDTYPE_STRING: {
        const char *s = nid->identifier.string;
        while (*s) {
            hash += (uint8_t)*s;
            hash += (hash << 10); hash ^= (hash >> 6);
            s++;
        }
        break;
    }
    case OPICUA_IDTYPE_GUID:
        for (i = 0; i < 16; i++) {
            hash += nid->identifier.guid[i];
            hash += (hash << 10); hash ^= (hash >> 6);
        }
        break;
    case OPICUA_IDTYPE_OPAQUE:
        for (i = 0; i < nid->identifier.opaque.length; i++) {
            hash += nid->identifier.opaque.data[i];
            hash += (hash << 10); hash ^= (hash >> 6);
        }
        break;
    default:
        break;
    }
    hash += (hash << 3);  hash ^= (hash >> 11);
    hash += (hash << 15);
    return hash;
}

/* ========================================================================
 * L1.3 - NodeId to String (Debug Representation)
 * ========================================================================
 * Formats: "ns=N;i=ID", "ns=N;s=NAME", "ns=N;g=HEX", "ns=N;b=<N bytes>".
 * Returns chars written (excluding null terminator), -1 on overflow.
 */
int opicua_nodeid_to_string(const opicua_nodeid_t *nid, char *buf, size_t bufsz)
{
    if (!nid || !buf || bufsz == 0) return -1;
    switch (nid->id_type) {
    case OPICUA_IDTYPE_NUMERIC:
        return snprintf(buf, bufsz, "ns=%u;i=%lu",
                        nid->namespace_index,
                        (unsigned long)nid->identifier.numeric);
    case OPICUA_IDTYPE_STRING:
        return snprintf(buf, bufsz, "ns=%u;s=%s",
                        nid->namespace_index, nid->identifier.string);
    case OPICUA_IDTYPE_GUID:
        return snprintf(buf, bufsz,
            "ns=%u;g=%02x%02x%02x%02x-%02x%02x-%02x%02x-"
            "%02x%02x-%02x%02x%02x%02x%02x%02x",
            nid->namespace_index,
            nid->identifier.guid[0],  nid->identifier.guid[1],
            nid->identifier.guid[2],  nid->identifier.guid[3],
            nid->identifier.guid[4],  nid->identifier.guid[5],
            nid->identifier.guid[6],  nid->identifier.guid[7],
            nid->identifier.guid[8],  nid->identifier.guid[9],
            nid->identifier.guid[10], nid->identifier.guid[11],
            nid->identifier.guid[12], nid->identifier.guid[13],
            nid->identifier.guid[14], nid->identifier.guid[15]);
    case OPICUA_IDTYPE_OPAQUE:
        return snprintf(buf, bufsz, "ns=%u;b=<%zu bytes>",
                        nid->namespace_index,
                        nid->identifier.opaque.length);
    default:
        return snprintf(buf, bufsz, "ns=%u;?invalid", nid->namespace_index);
    }
}

/* NodeId deep copy */
void opicua_nodeid_copy(opicua_nodeid_t *dst, const opicua_nodeid_t *src)
{
    if (!dst || !src) return;
    memcpy(dst, src, sizeof(opicua_nodeid_t));
}

/* OPC UA null identifier convention: NodeId(0,0) */
bool opicua_nodeid_is_null(const opicua_nodeid_t *nid)
{
    if (!nid) return true;
    return nid->namespace_index == 0
        && nid->id_type == OPICUA_IDTYPE_NUMERIC
        && nid->identifier.numeric == 0;
}

/* ========================================================================
 * L1.4 - Variant Setters (Type-Safe Tagged Union Assignment)
 * ========================================================================
 * Each setter zeroes the Variant, sets the type tag and array_length=1,
 * then copies the value into the correct union member.
 */
void opicua_variant_set_bool(opicua_variant_t *v, bool val)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_BOOLEAN;
    v->array_length = 1;
    v->data.v_bool = val;
}

void opicua_variant_set_int32(opicua_variant_t *v, int32_t val)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_INT32;
    v->array_length = 1;
    v->data.v_int32 = val;
}

void opicua_variant_set_double(opicua_variant_t *v, double val)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_DOUBLE;
    v->array_length = 1;
    v->data.v_double = val;
}

void opicua_variant_set_string(opicua_variant_t *v, const char *str)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_STRING;
    v->array_length = 1;
    if (str) {
        strncpy(v->data.v_string, str, OPICUA_MAX_STRING_LEN - 1);
        v->data.v_string[OPICUA_MAX_STRING_LEN - 1] = 0;
    }
}

void opicua_variant_set_datetime(opicua_variant_t *v, int64_t ticks)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_DATETIME;
    v->array_length = 1;
    v->data.v_datetime = ticks;
}

void opicua_variant_set_nodeid(opicua_variant_t *v, const opicua_nodeid_t *nid)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_NODEID;
    v->array_length = 1;
    if (nid) memcpy(&v->data.v_nodeid, nid, sizeof(opicua_nodeid_t));
}

void opicua_variant_set_null(opicua_variant_t *v)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_NULL;
    v->array_length = 0;
}

void opicua_variant_set_statuscode(opicua_variant_t *v, opicua_statuscode_t sc)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_STATUSCODE;
    v->array_length = 1;
    v->data.v_statuscode = sc;
}

void opicua_variant_set_float(opicua_variant_t *v, float val)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_FLOAT;
    v->array_length = 1;
    v->data.v_float = val;
}

void opicua_variant_set_uint32(opicua_variant_t *v, uint32_t val)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_UINT32;
    v->array_length = 1;
    v->data.v_uint32 = val;
}

void opicua_variant_set_int64(opicua_variant_t *v, int64_t val)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    v->type = OPICUA_VT_INT64;
    v->array_length = 1;
    v->data.v_int64 = val;
}

/* ========================================================================
 * L1.5 - Variant Getters (Type-Safe Extraction)
 * ========================================================================
 * Returns false on type mismatch, null variant, or array_length < 1.
 * Enforces OPC UA strong typing per IEC 62541-6.
 */
bool opicua_variant_get_bool(const opicua_variant_t *v, bool *out)
{
    if (!v || !out) return false;
    if (v->type != OPICUA_VT_BOOLEAN || v->array_length < 1) return false;
    *out = v->data.v_bool;
    return true;
}

bool opicua_variant_get_int32(const opicua_variant_t *v, int32_t *out)
{
    if (!v || !out) return false;
    if (v->type != OPICUA_VT_INT32 || v->array_length < 1) return false;
    *out = v->data.v_int32;
    return true;
}

bool opicua_variant_get_double(const opicua_variant_t *v, double *out)
{
    if (!v || !out) return false;
    if (v->type != OPICUA_VT_DOUBLE || v->array_length < 1) return false;
    *out = v->data.v_double;
    return true;
}

bool opicua_variant_get_string(const opicua_variant_t *v, const char **out)
{
    if (!v || !out) return false;
    if (v->type != OPICUA_VT_STRING || v->array_length < 1) return false;
    *out = v->data.v_string;
    return true;
}

bool opicua_variant_get_datetime(const opicua_variant_t *v, int64_t *out)
{
    if (!v || !out) return false;
    if (v->type != OPICUA_VT_DATETIME || v->array_length < 1) return false;
    *out = v->data.v_datetime;
    return true;
}

bool opicua_variant_get_float(const opicua_variant_t *v, float *out)
{
    if (!v || !out) return false;
    if (v->type != OPICUA_VT_FLOAT || v->array_length < 1) return false;
    *out = v->data.v_float;
    return true;
}

bool opicua_variant_get_uint32(const opicua_variant_t *v, uint32_t *out)
{
    if (!v || !out) return false;
    if (v->type != OPICUA_VT_UINT32 || v->array_length < 1) return false;
    *out = v->data.v_uint32;
    return true;
}

/* ========================================================================
 * L1.6 - Variant Equality (Deep Comparison)
 * ========================================================================
 * Two variants are equal iff same type, same array_length, same value.
 * Null pointers: both NULL => equal.
 */
bool opicua_variant_equal(const opicua_variant_t *a, const opicua_variant_t *b)
{
    if (!a || !b) return (!a && !b);
    if (a->type != b->type) return false;
    if (a->array_length != b->array_length) return false;
    if (a->array_length == 0) return true;

    switch (a->type) {
    case OPICUA_VT_BOOLEAN:  return a->data.v_bool == b->data.v_bool;
    case OPICUA_VT_SBYTE:    return a->data.v_sbyte == b->data.v_sbyte;
    case OPICUA_VT_BYTE:     return a->data.v_byte == b->data.v_byte;
    case OPICUA_VT_INT16:    return a->data.v_int16 == b->data.v_int16;
    case OPICUA_VT_UINT16:   return a->data.v_uint16 == b->data.v_uint16;
    case OPICUA_VT_INT32:    return a->data.v_int32 == b->data.v_int32;
    case OPICUA_VT_UINT32:   return a->data.v_uint32 == b->data.v_uint32;
    case OPICUA_VT_INT64:    return a->data.v_int64 == b->data.v_int64;
    case OPICUA_VT_UINT64:   return a->data.v_uint64 == b->data.v_uint64;
    case OPICUA_VT_FLOAT:    return a->data.v_float == b->data.v_float;
    case OPICUA_VT_DOUBLE:   return a->data.v_double == b->data.v_double;
    case OPICUA_VT_STRING:
        return strncmp(a->data.v_string, b->data.v_string,
                       OPICUA_MAX_STRING_LEN) == 0;
    case OPICUA_VT_DATETIME: return a->data.v_datetime == b->data.v_datetime;
    case OPICUA_VT_GUID:     return memcmp(a->data.v_guid, b->data.v_guid, 16) == 0;
    case OPICUA_VT_NODEID:
        return opicua_nodeid_equal(&a->data.v_nodeid, &b->data.v_nodeid);
    case OPICUA_VT_STATUSCODE:
        return a->data.v_statuscode == b->data.v_statuscode;
    default:
        return false;
    }
}

/* ========================================================================
 * L1.7 - Variant to String (Debug Representation)
 * ========================================================================
 */
int opicua_variant_to_string(const opicua_variant_t *v, char *buf, size_t bufsz)
{
    if (!v || !buf || bufsz == 0) return -1;
    if (v->array_length == 0) return snprintf(buf, bufsz, "<null>");

    switch (v->type) {
    case OPICUA_VT_BOOLEAN:
        return snprintf(buf, bufsz, "%s", v->data.v_bool ? "true" : "false");
    case OPICUA_VT_INT32:
        return snprintf(buf, bufsz, "%d", v->data.v_int32);
    case OPICUA_VT_DOUBLE:
        return snprintf(buf, bufsz, "%g", v->data.v_double);
    case OPICUA_VT_FLOAT:
        return snprintf(buf, bufsz, "%g", (double)v->data.v_float);
    case OPICUA_VT_UINT32:
        return snprintf(buf, bufsz, "%u", v->data.v_uint32);
    case OPICUA_VT_INT64:
        return snprintf(buf, bufsz, "%lld", (long long)v->data.v_int64);
    case OPICUA_VT_STRING:
        return snprintf(buf, bufsz, "\"%s\"", v->data.v_string);
    case OPICUA_VT_DATETIME: {
        char ts[64];
        opicua_datetime_to_string(v->data.v_datetime, ts, sizeof(ts));
        return snprintf(buf, bufsz, "%s", ts);
    }
    case OPICUA_VT_NODEID:
        return opicua_nodeid_to_string(&v->data.v_nodeid, buf, bufsz);
    case OPICUA_VT_STATUSCODE:
        return snprintf(buf, bufsz, "0x%08X", v->data.v_statuscode);
    default:
        return snprintf(buf, bufsz, "<type=%d>", (int)v->type);
    }
}

/* ========================================================================
 * L1.8 - DataValue Operations (OPC UA Part 4 section 7.11)
 * ========================================================================
 * DataValue = Variant value + StatusCode + source/server timestamps.
 */
void opicua_datavalue_init(opicua_datavalue_t *dv)
{
    if (!dv) return;
    memset(dv, 0, sizeof(*dv));
    dv->value.type = OPICUA_VT_NULL;
    dv->value.array_length = 0;
    dv->status = OPICUA_STATUS_GOOD;
}

void opicua_datavalue_set(opicua_datavalue_t *dv,
                           const opicua_variant_t *value,
                           opicua_statuscode_t status,
                           int64_t source_ts, int64_t server_ts)
{
    if (!dv) return;
    if (value) dv->value = *value;
    dv->status = status;
    dv->source_timestamp = source_ts;
    dv->server_timestamp = server_ts;
    dv->source_picoseconds = 0;
    dv->server_picoseconds = 0;
}

bool opicua_datavalue_is_source_older_than(const opicua_datavalue_t *dv,
                                            int64_t ticks)
{
    if (!dv) return true;
    return dv->source_timestamp < ticks;
}

/* Age in milliseconds: (now - source_timestamp) / 10,000 */
int64_t opicua_datavalue_age_ms(const opicua_datavalue_t *dv, int64_t now_ticks)
{
    if (!dv || dv->source_timestamp == 0) return -1;
    return (now_ticks - dv->source_timestamp) / 10000LL;
}

/* ========================================================================
 * L1.9 - DateTime Utilities (OPC UA Windows FILETIME Epoch)
 * ========================================================================
 * OPC UA DateTime: 64-bit signed int, 100ns ticks since 1601-01-01.
 * Unix epoch offset: 116444736000000000 ticks.
 * Conversion between OPC UA DateTime and Unix time (with optional
 * nanosecond precision from timespec_get).
 */
#define OPICUA_DATETIME_EPOCH_OFFSET 116444736000000000LL

int64_t opicua_datetime_now(void)
{
    /* Use time() for portability; returns seconds since Unix epoch */
    int64_t unix_seconds = (int64_t)time(NULL);
    return unix_seconds * 10000000LL + OPICUA_DATETIME_EPOCH_OFFSET;
}

int64_t opicua_datetime_from_unix(int64_t unix_seconds)
{
    return unix_seconds * 10000000LL + OPICUA_DATETIME_EPOCH_OFFSET;
}

int64_t opicua_datetime_to_unix(int64_t ticks)
{
    return (ticks - OPICUA_DATETIME_EPOCH_OFFSET) / 10000000LL;
}

void opicua_datetime_to_string(int64_t ticks, char *buf, size_t bufsz)
{
    if (!buf || bufsz < 20) return;
    if (ticks <= 0) {
        snprintf(buf, bufsz, "0001-01-01T00:00:00Z");
        return;
    }

    int64_t unix_sec = (ticks - OPICUA_DATETIME_EPOCH_OFFSET) / 10000000LL;
    if (unix_sec < 0 || unix_sec > 4102444800LL) {
        snprintf(buf, bufsz, "<out-of-range>");
        return;
    }

    time_t t = (time_t)unix_sec;
    struct tm *utc_tm = gmtime(&t);
    if (!utc_tm) {
        snprintf(buf, bufsz, "<invalid>");
        return;
    }
    strftime(buf, bufsz, "%Y-%m-%dT%H:%M:%SZ", utc_tm);
}
