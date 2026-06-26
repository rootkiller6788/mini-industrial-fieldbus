/**
 * opicua_encoding.h - OPC UA Binary Encoding (L3 Math Structures, L5 Algorithms)
 *
 * OPC UA defines a binary encoding for network transport (IEC 62541-6).
 * All multi-byte integers are little-endian. Each built-in type has a
 * specific encoding rule.
 *
 * L3: Byte-level serialization of algebraic data types (tagged unions,
 *     discriminated variants, graph structures).
 * L4: OPC UA encoding rules - mandatory type prefix byte for Variant,
 *     length-prefixed strings/arrays, namespace-encoded NodeIds.
 * L5: Binary encode/decode algorithms for all 25 built-in types.
 *
 * Reference: IEC 62541-6:2020 "Mappings - Data Encoding"
 */

#ifndef OPICUA_ENCODING_H
#define OPICUA_ENCODING_H

#include "opicua_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPICUA_ENCODE_BUFFER_SIZE 4096

/* L4.4 - NodeId encoding byte flags (Part 6 section 5.2.2.9) */
typedef enum {
    OPICUA_NODEID_ENCODING_TWO_BYTE  = 0,
    OPICUA_NODEID_ENCODING_FOUR_BYTE = 1,
    OPICUA_NODEID_ENCODING_NUMERIC   = 2,
    OPICUA_NODEID_ENCODING_STRING    = 3,
    OPICUA_NODEID_ENCODING_GUID      = 4,
    OPICUA_NODEID_ENCODING_OPAQUE    = 5
} opicua_nodeid_encoding_t;

/* Encoder context */
typedef struct {
    uint8_t *buf;
    size_t capacity;
    size_t position;
    opicua_statuscode_t status;
} opicua_encoder_t;

/* Decoder context */
typedef struct {
    const uint8_t *buf;
    size_t length;
    size_t position;
    opicua_statuscode_t status;
} opicua_decoder_t;

/* ---- Encoder/Decoder lifecycle ---- */
void opicua_encoder_init(opicua_encoder_t *enc, uint8_t *buf, size_t capacity);
void opicua_decoder_init(opicua_decoder_t *dec, const uint8_t *buf, size_t length);
bool opicua_encoder_ok(const opicua_encoder_t *enc);
bool opicua_decoder_ok(const opicua_decoder_t *dec);
size_t opicua_encoder_written(const opicua_encoder_t *enc);
size_t opicua_decoder_remaining(const opicua_decoder_t *dec);

/* ---- L5.9 - Encode/Decode Primitive Types (LE) ---- */
bool opicua_encode_uint8(opicua_encoder_t *enc, uint8_t val);
bool opicua_encode_uint16(opicua_encoder_t *enc, uint16_t val);
bool opicua_encode_uint32(opicua_encoder_t *enc, uint32_t val);
bool opicua_encode_uint64(opicua_encoder_t *enc, uint64_t val);
bool opicua_encode_int16(opicua_encoder_t *enc, int16_t val);
bool opicua_encode_int32(opicua_encoder_t *enc, int32_t val);
bool opicua_encode_int64(opicua_encoder_t *enc, int64_t val);
bool opicua_encode_float(opicua_encoder_t *enc, float val);
bool opicua_encode_double(opicua_encoder_t *enc, double val);
bool opicua_encode_bool(opicua_encoder_t *enc, bool val);
bool opicua_encode_bytes(opicua_encoder_t *enc, const uint8_t *data, size_t len);

bool opicua_decode_uint8(opicua_decoder_t *dec, uint8_t *val);
bool opicua_decode_uint16(opicua_decoder_t *dec, uint16_t *val);
bool opicua_decode_uint32(opicua_decoder_t *dec, uint32_t *val);
bool opicua_decode_uint64(opicua_decoder_t *dec, uint64_t *val);
bool opicua_decode_int16(opicua_decoder_t *dec, int16_t *val);
bool opicua_decode_int32(opicua_decoder_t *dec, int32_t *val);
bool opicua_decode_int64(opicua_decoder_t *dec, int64_t *val);
bool opicua_decode_float(opicua_decoder_t *dec, float *val);
bool opicua_decode_double(opicua_decoder_t *dec, double *val);
bool opicua_decode_bool(opicua_decoder_t *dec, bool *val);
bool opicua_decode_bytes(opicua_decoder_t *dec, uint8_t *data, size_t max_len,
                          size_t *out_len);

/* ---- L5.10 - Encode/Decode OPC UA Built-in Types ---- */
bool opicua_encode_string(opicua_encoder_t *enc, const char *str);
bool opicua_decode_string(opicua_decoder_t *dec, char *buf, size_t max_len);
bool opicua_encode_nodeid(opicua_encoder_t *enc, const opicua_nodeid_t *nid);
bool opicua_decode_nodeid(opicua_decoder_t *dec, opicua_nodeid_t *nid);
bool opicua_encode_variant(opicua_encoder_t *enc, const opicua_variant_t *var);
bool opicua_decode_variant(opicua_decoder_t *dec, opicua_variant_t *var);
bool opicua_encode_datavalue(opicua_encoder_t *enc, const opicua_datavalue_t *dv);
bool opicua_decode_datavalue(opicua_decoder_t *dec, opicua_datavalue_t *dv);
bool opicua_encode_qualifiedname(opicua_encoder_t *enc,
                                  const opicua_qualifiedname_t *qn);
bool opicua_decode_qualifiedname(opicua_decoder_t *dec, opicua_qualifiedname_t *qn);
bool opicua_encode_localizedtext(opicua_encoder_t *enc,
                                  const opicua_localizedtext_t *lt);
bool opicua_decode_localizedtext(opicua_decoder_t *dec, opicua_localizedtext_t *lt);
bool opicua_encode_statuscode(opicua_encoder_t *enc, opicua_statuscode_t sc);
bool opicua_decode_statuscode(opicua_decoder_t *dec, opicua_statuscode_t *sc);
bool opicua_encode_guid(opicua_encoder_t *enc, const uint8_t guid[16]);
bool opicua_decode_guid(opicua_decoder_t *dec, uint8_t guid[16]);
bool opicua_encode_byte_string(opicua_encoder_t *enc, const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* OPICUA_ENCODING_H */
