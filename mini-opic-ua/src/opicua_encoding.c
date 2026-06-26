/**
 * opicua_encoding.c - OPC UA Binary Encoding/Decoding
 * (L3 Math Structures, L4 Fundamental Laws, L5 Algorithms)
 *
 * Implements the OPC UA binary encoding per IEC 62541-6.
 * All multi-byte integers are little-endian. Each built-in type
 * has a specific encoding rule.
 *
 * L4.4: NodeId encoding bytes: 0x00=TwoByte, 0x01=FourByte, 0x02=Numeric,
 *       0x03=String, 0x04=GUID, 0x05=Opaque.
 * L4.8: Variant encoding: type byte + array flag + encoded value.
 * L4.9: String encoding: int32 length prefix + UTF-8 bytes.
 * L5.9: LE encode/decode for all primitive types.
 * L5.10: Composite type encode/decode (NodeId, Variant, DataValue).
 */

#include "opicua_encoding.h"
#include <string.h>
#include <math.h>

/* ========================================================================
 * Encoder/Decoder Lifecycle
 * ========================================================================
 */
void opicua_encoder_init(opicua_encoder_t *enc, uint8_t *buf, size_t capacity)
{
    if (!enc) return;
    enc->buf = buf;
    enc->capacity = capacity;
    enc->position = 0;
    enc->status = OPICUA_STATUS_GOOD;
}

void opicua_decoder_init(opicua_decoder_t *dec, const uint8_t *buf, size_t length)
{
    if (!dec) return;
    dec->buf = buf;
    dec->length = length;
    dec->position = 0;
    dec->status = OPICUA_STATUS_GOOD;
}

bool opicua_encoder_ok(const opicua_encoder_t *enc)
{
    return enc && opicua_status_is_good(enc->status);
}

bool opicua_decoder_ok(const opicua_decoder_t *dec)
{
    return dec && opicua_status_is_good(dec->status);
}

size_t opicua_encoder_written(const opicua_encoder_t *enc)
{
    return enc ? enc->position : 0;
}

size_t opicua_decoder_remaining(const opicua_decoder_t *dec)
{
    if (!dec || dec->position > dec->length) return 0;
    return dec->length - dec->position;
}

/* ========================================================================
 * L5.9 - Encode Primitive Types (Little-Endian)
 * ========================================================================
 * Each function writes bytes in LE order and advances enc->position.
 * Returns false on buffer overflow (status set to BAD).
 */

static bool encoder_check_space(opicua_encoder_t *enc, size_t needed)
{
    if (enc->position + needed > enc->capacity) {
        enc->status = OPICUA_STATUS_BAD_OUTOFMEMORY;
        return false;
    }
    return true;
}

bool opicua_encode_uint8(opicua_encoder_t *enc, uint8_t val)
{
    if (!encoder_check_space(enc, 1)) return false;
    enc->buf[enc->position++] = val;
    return true;
}

bool opicua_encode_uint16(opicua_encoder_t *enc, uint16_t val)
{
    if (!encoder_check_space(enc, 2)) return false;
    enc->buf[enc->position++] = (uint8_t)(val & 0xFF);
    enc->buf[enc->position++] = (uint8_t)((val >> 8) & 0xFF);
    return true;
}

bool opicua_encode_uint32(opicua_encoder_t *enc, uint32_t val)
{
    if (!encoder_check_space(enc, 4)) return false;
    enc->buf[enc->position++] = (uint8_t)(val & 0xFF);
    enc->buf[enc->position++] = (uint8_t)((val >> 8) & 0xFF);
    enc->buf[enc->position++] = (uint8_t)((val >> 16) & 0xFF);
    enc->buf[enc->position++] = (uint8_t)((val >> 24) & 0xFF);
    return true;
}

bool opicua_encode_uint64(opicua_encoder_t *enc, uint64_t val)
{
    if (!encoder_check_space(enc, 8)) return false;
    for (int i = 0; i < 8; i++) {
        enc->buf[enc->position++] = (uint8_t)((val >> (i * 8)) & 0xFF);
    }
    return true;
}

bool opicua_encode_int16(opicua_encoder_t *enc, int16_t val)
{
    return opicua_encode_uint16(enc, (uint16_t)val);
}

bool opicua_encode_int32(opicua_encoder_t *enc, int32_t val)
{
    return opicua_encode_uint32(enc, (uint32_t)val);
}

bool opicua_encode_int64(opicua_encoder_t *enc, int64_t val)
{
    return opicua_encode_uint64(enc, (uint64_t)val);
}

bool opicua_encode_float(opicua_encoder_t *enc, float val)
{
    /* IEEE 754 single-precision, 4 bytes LE */
    union { float f; uint32_t u; } conv;
    conv.f = val;
    return opicua_encode_uint32(enc, conv.u);
}

bool opicua_encode_double(opicua_encoder_t *enc, double val)
{
    /* IEEE 754 double-precision, 8 bytes LE */
    union { double d; uint64_t u; } conv;
    conv.d = val;
    return opicua_encode_uint64(enc, conv.u);
}

bool opicua_encode_bool(opicua_encoder_t *enc, bool val)
{
    return opicua_encode_uint8(enc, val ? 1 : 0);
}

bool opicua_encode_bytes(opicua_encoder_t *enc, const uint8_t *data, size_t len)
{
    if (!data && len > 0) return false;
    for (size_t i = 0; i < len; i++) {
        if (!opicua_encode_uint8(enc, data[i])) return false;
    }
    return true;
}

/* ========================================================================
 * L5.9 - Decode Primitive Types (Little-Endian)
 * ========================================================================
 */

static bool decoder_check_space(opicua_decoder_t *dec, size_t needed)
{
    if (dec->position + needed > dec->length) {
        dec->status = OPICUA_STATUS_BAD_UNEXPECTEDERROR;
        return false;
    }
    return true;
}

bool opicua_decode_uint8(opicua_decoder_t *dec, uint8_t *val)
{
    if (!decoder_check_space(dec, 1)) return false;
    *val = dec->buf[dec->position++];
    return true;
}

bool opicua_decode_uint16(opicua_decoder_t *dec, uint16_t *val)
{
    if (!decoder_check_space(dec, 2)) return false;
    *val = (uint16_t)dec->buf[dec->position]
        | ((uint16_t)dec->buf[dec->position + 1] << 8);
    dec->position += 2;
    return true;
}

bool opicua_decode_uint32(opicua_decoder_t *dec, uint32_t *val)
{
    if (!decoder_check_space(dec, 4)) return false;
    *val = (uint32_t)dec->buf[dec->position]
        | ((uint32_t)dec->buf[dec->position + 1] << 8)
        | ((uint32_t)dec->buf[dec->position + 2] << 16)
        | ((uint32_t)dec->buf[dec->position + 3] << 24);
    dec->position += 4;
    return true;
}

bool opicua_decode_uint64(opicua_decoder_t *dec, uint64_t *val)
{
    if (!decoder_check_space(dec, 8)) return false;
    *val = 0;
    for (int i = 0; i < 8; i++) {
        *val |= ((uint64_t)dec->buf[dec->position + i]) << (i * 8);
    }
    dec->position += 8;
    return true;
}

bool opicua_decode_int16(opicua_decoder_t *dec, int16_t *val)
{
    uint16_t u;
    if (!opicua_decode_uint16(dec, &u)) return false;
    *val = (int16_t)u;
    return true;
}

bool opicua_decode_int32(opicua_decoder_t *dec, int32_t *val)
{
    uint32_t u;
    if (!opicua_decode_uint32(dec, &u)) return false;
    *val = (int32_t)u;
    return true;
}

bool opicua_decode_int64(opicua_decoder_t *dec, int64_t *val)
{
    uint64_t u;
    if (!opicua_decode_uint64(dec, &u)) return false;
    *val = (int64_t)u;
    return true;
}

bool opicua_decode_float(opicua_decoder_t *dec, float *val)
{
    uint32_t u;
    if (!opicua_decode_uint32(dec, &u)) return false;
    union { uint32_t u; float f; } conv;
    conv.u = u;
    *val = conv.f;
    return true;
}

bool opicua_decode_double(opicua_decoder_t *dec, double *val)
{
    uint64_t u;
    if (!opicua_decode_uint64(dec, &u)) return false;
    union { uint64_t u; double d; } conv;
    conv.u = u;
    *val = conv.d;
    return true;
}

bool opicua_decode_bool(opicua_decoder_t *dec, bool *val)
{
    uint8_t u;
    if (!opicua_decode_uint8(dec, &u)) return false;
    *val = (u != 0);
    return true;
}

bool opicua_decode_bytes(opicua_decoder_t *dec, uint8_t *data,
                          size_t max_len, size_t *out_len)
{
    if (!out_len) return false;
    size_t remaining = opicua_decoder_remaining(dec);
    size_t to_copy = remaining < max_len ? remaining : max_len;
    if (data) {
        memcpy(data, dec->buf + dec->position, to_copy);
    }
    dec->position += to_copy;
    *out_len = to_copy;
    return true;
}

/* ========================================================================
 * L5.10 - Encode OPC UA Built-in Types
 * ======================================================================== */

/* String: int32 length prefix + UTF-8 bytes (no null terminator) */
bool opicua_encode_string(opicua_encoder_t *enc, const char *str)
{
    if (!str) {
        return opicua_encode_int32(enc, -1); /* null string */
    }
    int32_t len = (int32_t)strlen(str);
    if (!opicua_encode_int32(enc, len)) return false;
    return opicua_encode_bytes(enc, (const uint8_t *)str, (size_t)len);
}

bool opicua_decode_string(opicua_decoder_t *dec, char *buf, size_t max_len)
{
    int32_t len;
    if (!opicua_decode_int32(dec, &len)) return false;
    if (len < 0) {
        if (buf && max_len > 0) buf[0] = 0;
        return true; /* null string */
    }
    if (len > (int32_t)(max_len - 1)) {
        dec->status = OPICUA_STATUS_BAD_UNEXPECTEDERROR;
        return false;
    }
    if (!decoder_check_space(dec, (size_t)len)) return false;

    if (buf) {
        memcpy(buf, dec->buf + dec->position, (size_t)len);
        buf[len] = 0;
    }
    dec->position += (size_t)len;
    return true;
}

/* NodeId encoding (IEC 62541-6 section 5.2.2.9) */
bool opicua_encode_nodeid(opicua_encoder_t *enc, const opicua_nodeid_t *nid)
{
    if (!nid) return false;

    switch (nid->id_type) {
    case OPICUA_IDTYPE_NUMERIC: {
        /* Try optimized forms first */
        if (nid->namespace_index == 0 && nid->identifier.numeric < 256) {
            /* Two-byte: encoding byte 0x00 + numeric */
            if (!opicua_encode_uint8(enc, 0x00)) return false;
            return opicua_encode_uint8(enc, (uint8_t)nid->identifier.numeric);
        }
        if (nid->namespace_index == 0 && nid->identifier.numeric < 65536) {
            /* Four-byte: encoding byte 0x01 + uint16 numeric */
            if (!opicua_encode_uint8(enc, 0x01)) return false;
            return opicua_encode_uint16(enc, (uint16_t)nid->identifier.numeric);
        }
        /* Full numeric: encoding byte 0x02 + uint16 ns + uint32 id */
        if (!opicua_encode_uint8(enc, 0x02)) return false;
        if (!opicua_encode_uint16(enc, nid->namespace_index)) return false;
        return opicua_encode_uint32(enc, nid->identifier.numeric);
    }
    case OPICUA_IDTYPE_STRING: {
        if (!opicua_encode_uint8(enc, 0x03)) return false;
        if (!opicua_encode_uint16(enc, nid->namespace_index)) return false;
        return opicua_encode_string(enc, nid->identifier.string);
    }
    case OPICUA_IDTYPE_GUID: {
        if (!opicua_encode_uint8(enc, 0x04)) return false;
        if (!opicua_encode_uint16(enc, nid->namespace_index)) return false;
        return opicua_encode_bytes(enc, nid->identifier.guid, 16);
    }
    case OPICUA_IDTYPE_OPAQUE: {
        if (!opicua_encode_uint8(enc, 0x05)) return false;
        if (!opicua_encode_uint16(enc, nid->namespace_index)) return false;
        if (!opicua_encode_int32(enc, (int32_t)nid->identifier.opaque.length)) return false;
        return opicua_encode_bytes(enc, nid->identifier.opaque.data,
                                    nid->identifier.opaque.length);
    }
    default:
        enc->status = OPICUA_STATUS_BAD_UNEXPECTEDERROR;
        return false;
    }
}

bool opicua_decode_nodeid(opicua_decoder_t *dec, opicua_nodeid_t *nid)
{
    if (!nid) return false;
    memset(nid, 0, sizeof(*nid));

    uint8_t encoding;
    if (!opicua_decode_uint8(dec, &encoding)) return false;

    switch (encoding) {
    case 0x00: /* Two-byte */
        nid->namespace_index = 0;
        nid->id_type = OPICUA_IDTYPE_NUMERIC;
        {
            uint8_t val;
            if (!opicua_decode_uint8(dec, &val)) return false;
            nid->identifier.numeric = val;
        }
        return true;
    case 0x01: /* Four-byte */
        nid->namespace_index = 0;
        nid->id_type = OPICUA_IDTYPE_NUMERIC;
        {
            uint16_t val;
            if (!opicua_decode_uint16(dec, &val)) return false;
            nid->identifier.numeric = val;
        }
        return true;
    case 0x02: /* Numeric */
        nid->id_type = OPICUA_IDTYPE_NUMERIC;
        if (!opicua_decode_uint16(dec, &nid->namespace_index)) return false;
        return opicua_decode_uint32(dec, &nid->identifier.numeric);
    case 0x03: /* String */
        nid->id_type = OPICUA_IDTYPE_STRING;
        if (!opicua_decode_uint16(dec, &nid->namespace_index)) return false;
        return opicua_decode_string(dec, nid->identifier.string,
                                     OPICUA_NODEID_MAX_STRING);
    case 0x04: /* GUID */
        nid->id_type = OPICUA_IDTYPE_GUID;
        if (!opicua_decode_uint16(dec, &nid->namespace_index)) return false;
        return opicua_decode_bytes(dec, nid->identifier.guid, 16, NULL);
    case 0x05: /* Opaque */
        nid->id_type = OPICUA_IDTYPE_OPAQUE;
        if (!opicua_decode_uint16(dec, &nid->namespace_index)) return false;
        {
            int32_t len;
            if (!opicua_decode_int32(dec, &len)) return false;
            if (len < 0 || len > OPICUA_NODEID_MAX_OPAQUE) {
                dec->status = OPICUA_STATUS_BAD_UNEXPECTEDERROR;
                return false;
            }
            return opicua_decode_bytes(dec, nid->identifier.opaque.data,
                                        (size_t)len,
                                        &nid->identifier.opaque.length);
        }
    default:
        dec->status = OPICUA_STATUS_BAD_UNEXPECTEDERROR;
        return false;
    }
}

/* Variant encoding (IEC 62541-6 section 5.2.2.16) */
bool opicua_encode_variant(opicua_encoder_t *enc, const opicua_variant_t *var)
{
    if (!var) return false;

    /* Encoding mask byte: bit 0-5 = type, bit 7 = array flag */
    uint8_t encoding_mask = (uint8_t)(var->type & 0x3F);
    if (var->array_length > 1) {
        encoding_mask |= 0x80; /* Array flag */
        if (!opicua_encode_uint8(enc, encoding_mask)) return false;
        if (!opicua_encode_int32(enc, var->array_length)) return false;
    } else {
        if (!opicua_encode_uint8(enc, encoding_mask)) return false;
    }

    /* Encode value(s) based on type */
    switch (var->type) {
    case OPICUA_VT_BOOLEAN:
        return opicua_encode_bool(enc, var->data.v_bool);
    case OPICUA_VT_SBYTE:
        return opicua_encode_uint8(enc, (uint8_t)var->data.v_sbyte);
    case OPICUA_VT_BYTE:
        return opicua_encode_uint8(enc, var->data.v_byte);
    case OPICUA_VT_INT16:
        return opicua_encode_int16(enc, var->data.v_int16);
    case OPICUA_VT_UINT16:
        return opicua_encode_uint16(enc, var->data.v_uint16);
    case OPICUA_VT_INT32:
        return opicua_encode_int32(enc, var->data.v_int32);
    case OPICUA_VT_UINT32:
        return opicua_encode_uint32(enc, var->data.v_uint32);
    case OPICUA_VT_INT64:
        return opicua_encode_int64(enc, var->data.v_int64);
    case OPICUA_VT_UINT64:
        return opicua_encode_uint64(enc, var->data.v_uint64);
    case OPICUA_VT_FLOAT:
        return opicua_encode_float(enc, var->data.v_float);
    case OPICUA_VT_DOUBLE:
        return opicua_encode_double(enc, var->data.v_double);
    case OPICUA_VT_STRING:
        return opicua_encode_string(enc, var->data.v_string);
    case OPICUA_VT_DATETIME:
        return opicua_encode_int64(enc, var->data.v_datetime);
    case OPICUA_VT_GUID:
        return opicua_encode_bytes(enc, var->data.v_guid, 16);
    case OPICUA_VT_NODEID:
        return opicua_encode_nodeid(enc, &var->data.v_nodeid);
    case OPICUA_VT_STATUSCODE:
        return opicua_encode_uint32(enc, var->data.v_statuscode);
    case OPICUA_VT_NULL:
        return true; /* No value to encode */
    default:
        enc->status = OPICUA_STATUS_BAD_TYPEMISMATCH;
        return false;
    }
}

bool opicua_decode_variant(opicua_decoder_t *dec, opicua_variant_t *var)
{
    if (!var) return false;
    memset(var, 0, sizeof(*var));

    uint8_t encoding_mask;
    if (!opicua_decode_uint8(dec, &encoding_mask)) return false;

    var->type = (opicua_variant_type_t)(encoding_mask & 0x3F);
    bool is_array = (encoding_mask & 0x80) != 0;

    if (is_array) {
        int32_t arr_len;
        if (!opicua_decode_int32(dec, &arr_len)) return false;
        var->array_length = arr_len;
    } else {
        var->array_length = 1;
    }

    if (var->type == OPICUA_VT_NULL) {
        var->array_length = 0;
        return true;
    }

    /* Decode value based on type */
    switch (var->type) {
    case OPICUA_VT_BOOLEAN:
        return opicua_decode_bool(dec, &var->data.v_bool);
    case OPICUA_VT_INT32: {
        int32_t val;
        if (!opicua_decode_int32(dec, &val)) return false;
        var->data.v_int32 = val;
        return true;
    }
    case OPICUA_VT_UINT32: {
        uint32_t val;
        if (!opicua_decode_uint32(dec, &val)) return false;
        var->data.v_uint32 = val;
        return true;
    }
    case OPICUA_VT_DOUBLE: {
        double val;
        if (!opicua_decode_double(dec, &val)) return false;
        var->data.v_double = val;
        return true;
    }
    case OPICUA_VT_FLOAT: {
        float val;
        if (!opicua_decode_float(dec, &val)) return false;
        var->data.v_float = val;
        return true;
    }
    case OPICUA_VT_STRING:
        return opicua_decode_string(dec, var->data.v_string, OPICUA_MAX_STRING_LEN);
    case OPICUA_VT_DATETIME: {
        int64_t val;
        if (!opicua_decode_int64(dec, &val)) return false;
        var->data.v_datetime = val;
        return true;
    }
    case OPICUA_VT_NODEID:
        return opicua_decode_nodeid(dec, &var->data.v_nodeid);
    case OPICUA_VT_STATUSCODE: {
        uint32_t val;
        if (!opicua_decode_uint32(dec, &val)) return false;
        var->data.v_statuscode = val;
        return true;
    }
    default:
        /* For unsupported types in this implementation, skip value */
        dec->status = OPICUA_STATUS_BAD_TYPEMISMATCH;
        return false;
    }
}

/* DataValue encoding (IEC 62541-6 section 5.2.2.17) */
bool opicua_encode_datavalue(opicua_encoder_t *enc, const opicua_datavalue_t *dv)
{
    if (!dv) return false;

    /* Encoding mask: determines which optional fields are present */
    uint8_t mask = 0;
    if (dv->value.type != OPICUA_VT_NULL) mask |= 0x01; /* Value present */
    if (dv->status != 0)                 mask |= 0x02; /* StatusCode present */
    if (dv->source_timestamp != 0)      mask |= 0x04; /* SourceTimestamp */
    if (dv->source_picoseconds != 0)    mask |= 0x10;
    if (dv->server_timestamp != 0)      mask |= 0x08; /* ServerTimestamp */
    if (dv->server_picoseconds != 0)    mask |= 0x20;

    if (!opicua_encode_uint8(enc, mask)) return false;

    if (mask & 0x01) {
        if (!opicua_encode_variant(enc, &dv->value)) return false;
    }
    if (mask & 0x02) {
        if (!opicua_encode_uint32(enc, dv->status)) return false;
    }
    if (mask & 0x04) {
        if (!opicua_encode_int64(enc, dv->source_timestamp)) return false;
    }
    if (mask & 0x08) {
        if (!opicua_encode_int64(enc, dv->server_timestamp)) return false;
    }
    if (mask & 0x10) {
        if (!opicua_encode_uint16(enc, dv->source_picoseconds)) return false;
    }
    if (mask & 0x20) {
        if (!opicua_encode_uint16(enc, dv->server_picoseconds)) return false;
    }
    return true;
}

bool opicua_decode_datavalue(opicua_decoder_t *dec, opicua_datavalue_t *dv)
{
    if (!dv) return false;
    memset(dv, 0, sizeof(*dv));

    uint8_t mask;
    if (!opicua_decode_uint8(dec, &mask)) return false;

    if (mask & 0x01) {
        if (!opicua_decode_variant(dec, &dv->value)) return false;
    }
    if (mask & 0x02) {
        if (!opicua_decode_uint32(dec, &dv->status)) return false;
    }
    if (mask & 0x04) {
        int64_t ts;
        if (!opicua_decode_int64(dec, &ts)) return false;
        dv->source_timestamp = ts;
    }
    if (mask & 0x08) {
        int64_t ts;
        if (!opicua_decode_int64(dec, &ts)) return false;
        dv->server_timestamp = ts;
    }
    if (mask & 0x10) {
        if (!opicua_decode_uint16(dec, &dv->source_picoseconds)) return false;
    }
    if (mask & 0x20) {
        if (!opicua_decode_uint16(dec, &dv->server_picoseconds)) return false;
    }
    return true;
}

/* QualifiedName encoding: uint16 namespace + string name */
bool opicua_encode_qualifiedname(opicua_encoder_t *enc,
                                  const opicua_qualifiedname_t *qn)
{
    if (!qn) return false;
    if (!opicua_encode_uint16(enc, qn->namespace_index)) return false;
    return opicua_encode_string(enc, qn->name);
}

bool opicua_decode_qualifiedname(opicua_decoder_t *dec, opicua_qualifiedname_t *qn)
{
    if (!qn) return false;
    memset(qn, 0, sizeof(*qn));
    if (!opicua_decode_uint16(dec, &qn->namespace_index)) return false;
    return opicua_decode_string(dec, qn->name, OPICUA_MAX_STRING_LEN);
}

/* LocalizedText encoding: encoding mask + locale + text */
bool opicua_encode_localizedtext(opicua_encoder_t *enc,
                                  const opicua_localizedtext_t *lt)
{
    if (!lt) return false;
    uint8_t mask = 0;
    if (lt->locale[0] != 0) mask |= 0x01;
    if (lt->text[0] != 0)   mask |= 0x02;
    if (!opicua_encode_uint8(enc, mask)) return false;
    if (mask & 0x01) {
        if (!opicua_encode_string(enc, lt->locale)) return false;
    }
    if (mask & 0x02) {
        if (!opicua_encode_string(enc, lt->text)) return false;
    }
    return true;
}

bool opicua_decode_localizedtext(opicua_decoder_t *dec, opicua_localizedtext_t *lt)
{
    if (!lt) return false;
    memset(lt, 0, sizeof(*lt));

    uint8_t mask;
    if (!opicua_decode_uint8(dec, &mask)) return false;
    if (mask & 0x01) {
        if (!opicua_decode_string(dec, lt->locale, sizeof(lt->locale))) return false;
    }
    if (mask & 0x02) {
        if (!opicua_decode_string(dec, lt->text, sizeof(lt->text))) return false;
    }
    return true;
}

/* StatusCode: uint32 on wire */
bool opicua_encode_statuscode(opicua_encoder_t *enc, opicua_statuscode_t sc)
{
    return opicua_encode_uint32(enc, sc);
}

bool opicua_decode_statuscode(opicua_decoder_t *dec, opicua_statuscode_t *sc)
{
    return opicua_decode_uint32(dec, sc);
}

/* GUID: 16 bytes */
bool opicua_encode_guid(opicua_encoder_t *enc, const uint8_t guid[16])
{
    return opicua_encode_bytes(enc, guid, 16);
}

bool opicua_decode_guid(opicua_decoder_t *dec, uint8_t guid[16])
{
    return opicua_decode_bytes(dec, guid, 16, NULL);
}

/* ByteString: int32 length + bytes */
bool opicua_encode_byte_string(opicua_encoder_t *enc, const uint8_t *data, size_t len)
{
    if (!data && len > 0) {
        if (!opicua_encode_int32(enc, -1)) return false; /* null */
        return true;
    }
    if (!opicua_encode_int32(enc, (int32_t)len)) return false;
    return opicua_encode_bytes(enc, data, len);
}
