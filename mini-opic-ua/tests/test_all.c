/**
 * test_all.c - Comprehensive test suite for mini-opic-ua
 *
 * Tests cover L1-L8 knowledge levels with assert-based verification.
 */

#include "opicua_types.h"
#include "opicua_address_space.h"
#include "opicua_session.h"
#include "opicua_subscription.h"
#include "opicua_encoding.h"
#include "opicua_security.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>

static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) do { tests_run++; printf("  TEST %s... ", name); } while(0)
#define PASS() do { tests_passed++; printf("PASS\n"); } while(0)

/* ---- L1: Types ---- */
static void test_nodeid_numeric(void) {
    TEST("NodeId numeric equality");
    opicua_nodeid_t a = opicua_make_numeric_id(2, 1234);
    opicua_nodeid_t b = opicua_make_numeric_id(2, 1234);
    opicua_nodeid_t c = opicua_make_numeric_id(2, 5678);
    assert(opicua_nodeid_equal(&a, &b));
    assert(!opicua_nodeid_equal(&a, &c));
    PASS();
}
static void test_nodeid_string(void) {
    TEST("NodeId string equality");
    opicua_nodeid_t a; memset(&a, 0, sizeof(a));
    a.id_type = OPICUA_IDTYPE_STRING;
    strcpy(a.identifier.string, "TemperatureSensor1");
    opicua_nodeid_t b; memset(&b, 0, sizeof(b));
    b.id_type = OPICUA_IDTYPE_STRING;
    strcpy(b.identifier.string, "TemperatureSensor1");
    assert(opicua_nodeid_equal(&a, &b));
    PASS();
}
static void test_nodeid_hash(void) {
    TEST("NodeId hash");
    opicua_nodeid_t a = opicua_make_numeric_id(0, 2258);
    uint32_t h1 = opicua_nodeid_hash(&a);
    assert(h1 != 0);
    opicua_nodeid_t b = opicua_make_numeric_id(0, 2258);
    assert(opicua_nodeid_hash(&b) == h1);
    PASS();
}
static void test_nodeid_to_string(void) {
    TEST("NodeId to string");
    opicua_nodeid_t nid = opicua_make_numeric_id(2, 1234);
    char buf[64];
    int len = opicua_nodeid_to_string(&nid, buf, sizeof(buf));
    assert(len > 0);
    assert(strstr(buf, "ns=2") != NULL);
    PASS();
}
static void test_variant_bool(void) {
    TEST("Variant Boolean");
    opicua_variant_t v;
    opicua_variant_set_bool(&v, true);
    bool out = false;
    assert(opicua_variant_get_bool(&v, &out));
    assert(out == true);
    PASS();
}
static void test_variant_int32(void) {
    TEST("Variant Int32");
    opicua_variant_t v;
    opicua_variant_set_int32(&v, -42);
    int32_t out = 0;
    assert(opicua_variant_get_int32(&v, &out));
    assert(out == -42);
    PASS();
}
static void test_variant_double(void) {
    TEST("Variant Double");
    opicua_variant_t v;
    opicua_variant_set_double(&v, 3.14159);
    double out = 0.0;
    assert(opicua_variant_get_double(&v, &out));
    assert(fabs(out - 3.14159) < 1e-9);
    PASS();
}
static void test_variant_equal(void) {
    TEST("Variant equality");
    opicua_variant_t a, b;
    opicua_variant_set_double(&a, 2.5);
    opicua_variant_set_double(&b, 2.5);
    assert(opicua_variant_equal(&a, &b));
    opicua_variant_set_double(&b, 3.0);
    assert(!opicua_variant_equal(&a, &b));
    PASS();
}
static void test_variant_null(void) {
    TEST("Variant null");
    opicua_variant_t v;
    opicua_variant_set_null(&v);
    assert(v.type == OPICUA_VT_NULL);
    assert(v.array_length == 0);
    PASS();
}
static void test_datavalue_init(void) {
    TEST("DataValue init");
    opicua_datavalue_t dv;
    opicua_datavalue_init(&dv);
    assert(opicua_status_is_good(dv.status));
    PASS();
}
static void test_datavalue_set(void) {
    TEST("DataValue set");
    opicua_datavalue_t dv;
    opicua_variant_t val;
    opicua_variant_set_int32(&val, 100);
    opicua_datavalue_set(&dv, &val, OPICUA_STATUS_GOOD, 10000, 10001);
    assert(dv.value.data.v_int32 == 100);
    assert(dv.source_timestamp == 10000);
    PASS();
}
static void test_datetime_conversion(void) {
    TEST("DateTime conversion");
    int64_t unix = 1609459200;
    int64_t ticks = opicua_datetime_from_unix(unix);
    int64_t back = opicua_datetime_to_unix(ticks);
    assert(back == unix);
    PASS();
}
static void test_datetime_now(void) {
    TEST("DateTime now");
    int64_t now = opicua_datetime_now();
    assert(now > 0);
    int64_t unix_now = opicua_datetime_to_unix(now);
    assert(unix_now > 1577836800); /* 2020-01-01 */
    PASS();
}
static void test_statuscode(void) {
    TEST("StatusCode checks");
    assert(opicua_status_is_good(OPICUA_STATUS_GOOD));
    assert(opicua_status_is_bad(OPICUA_STATUS_BAD_NODEIDUNKNOWN));
    assert(opicua_status_is_uncertain(OPICUA_STATUS_UNCERTAIN));
    PASS();
}

/* ---- Address Space ---- */
static void test_as_init(void) {
    TEST("Address space init");
    opicua_address_space_t as;
    opicua_address_space_init(&as);
    assert(opicua_address_space_node_count(&as) == 0);
    PASS();
}
static void test_as_add_node(void) {
    TEST("Address space add/find node");
    opicua_address_space_t as;
    opicua_address_space_init(&as);
    opicua_node_t node;
    memset(&node, 0, sizeof(node));
    node.node_id = opicua_make_numeric_id(1, 1000);
    node.node_class = OPICUA_NODECLASS_OBJECT;
    strcpy(node.browse_name.name, "Test");
    int32_t idx = opicua_address_space_add_node(&as, &node);
    assert(idx >= 0);
    assert(opicua_address_space_node_count(&as) == 1);
    opicua_node_t *found = opicua_address_space_find_node(&as, &node.node_id);
    assert(found != NULL);
    PASS();
}
static void test_as_reference(void) {
    TEST("Address space references");
    opicua_address_space_t as;
    opicua_address_space_init(&as);
    opicua_node_t n1, n2;
    memset(&n1, 0, sizeof(n1)); memset(&n2, 0, sizeof(n2));
    n1.node_id = opicua_make_numeric_id(1, 1);
    n1.node_class = OPICUA_NODECLASS_OBJECT;
    n2.node_id = opicua_make_numeric_id(1, 2);
    n2.node_class = OPICUA_NODECLASS_VARIABLE;
    n2.has_value = true;
    opicua_address_space_add_node(&as, &n1);
    opicua_address_space_add_node(&as, &n2);
    opicua_nodeid_t ref_id = opicua_make_numeric_id(0, 35);
    bool ok = opicua_address_space_add_reference(&as, &n1.node_id,
        &n2.node_id, &ref_id, true);
    assert(ok);
    assert(opicua_address_space_reference_count(&as) == 1);
    PASS();
}
static void test_as_browse(void) {
    TEST("Browse service");
    opicua_address_space_t as;
    opicua_address_space_init(&as);
    opicua_node_t root, child;
    memset(&root, 0, sizeof(root));
    root.node_id = opicua_make_numeric_id(1, 0);
    root.node_class = OPICUA_NODECLASS_OBJECT;
    opicua_address_space_add_node(&as, &root);
    memset(&child, 0, sizeof(child));
    child.node_id = opicua_make_numeric_id(1, 1);
    child.node_class = OPICUA_NODECLASS_OBJECT;
    opicua_address_space_add_node(&as, &child);
    opicua_nodeid_t ref_id = opicua_make_numeric_id(0, 35);
    opicua_address_space_add_reference(&as, &root.node_id,
        &child.node_id, &ref_id, true);
    opicua_browse_description_t desc;
    memset(&desc, 0, sizeof(desc));
    desc.starting_node = root.node_id;
    desc.browse_forward = true;
    opicua_browse_response_t resp = opicua_address_space_browse(&as, &desc);
    assert(opicua_status_is_good(resp.status));
    assert(resp.count == 1);
    PASS();
}
static void test_as_read_write(void) {
    TEST("Read/Write value");
    opicua_address_space_t as;
    opicua_address_space_init(&as);
    opicua_node_t var;
    memset(&var, 0, sizeof(var));
    var.node_id = opicua_make_numeric_id(1, 100);
    var.node_class = OPICUA_NODECLASS_VARIABLE;
    var.has_value = true;
    opicua_variant_set_double(&var.data_value.value, 25.0);
    var.data_type = opicua_make_numeric_id(0, 11);
    opicua_address_space_add_node(&as, &var);
    opicua_read_value_id_t rid;
    memset(&rid, 0, sizeof(rid));
    rid.node_id = var.node_id;
    rid.attribute_id = OPICUA_ATTR_VALUE;
    opicua_datavalue_t dv = opicua_address_space_read(&as, &rid);
    double val;
    assert(opicua_variant_get_double(&dv.value, &val));
    assert(fabs(val - 25.0) < 1e-9);
    PASS();
}
static void test_ref_validation(void) {
    TEST("Reference constraint validation");
    opicua_address_space_t as;
    opicua_address_space_init(&as);
    opicua_node_t obj, var;
    memset(&obj, 0, sizeof(obj));
    obj.node_id = opicua_make_numeric_id(1, 200);
    obj.node_class = OPICUA_NODECLASS_OBJECT;
    memset(&var, 0, sizeof(var));
    var.node_id = opicua_make_numeric_id(1, 201);
    var.node_class = OPICUA_NODECLASS_VARIABLE;
    var.has_value = true;
    opicua_address_space_add_node(&as, &obj);
    opicua_address_space_add_node(&as, &var);
    opicua_nodeid_t comp_id = opicua_make_numeric_id(0, 37);
    assert(opicua_address_space_validate_reference_type(&as,
        &obj.node_id, &var.node_id, &comp_id));
    assert(!opicua_address_space_validate_reference_type(&as,
        &var.node_id, &obj.node_id, &comp_id));
    PASS();
}

/* ---- Session ---- */
static void test_session_lifecycle(void) {
    TEST("Session lifecycle");
    opicua_server_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.default_session_timeout_ms = 60000.0;
    cfg.allow_anonymous = true;
    opicua_server_t srv;
    opicua_server_init(&srv, &cfg);
    opicua_app_description_t cd;
    memset(&cd, 0, sizeof(cd));
    strcpy(cd.application_uri, "urn:test:client");
    opicua_statuscode_t st;
    uint32_t sid = opicua_server_create_session(&srv, &cd, "S1", 30000.0, &st);
    assert(opicua_status_is_good(st));
    assert(sid > 0);
    st = opicua_server_activate_session(&srv, sid, OPICUA_USERTOKEN_ANONYMOUS, NULL, 0);
    assert(opicua_status_is_good(st));
    opicua_session_t *s = opicua_server_find_session(&srv, sid);
    assert(s != NULL && s->state == OPICUA_SESSION_ACTIVE);
    st = opicua_server_close_session(&srv, sid);
    assert(opicua_status_is_good(st));
    opicua_server_shutdown(&srv);
    PASS();
}
static void test_session_timeout(void) {
    TEST("Session timeout");
    opicua_session_t s;
    memset(&s, 0, sizeof(s));
    s.state = OPICUA_SESSION_ACTIVE;
    s.revised_session_timeout_ms = 1000.0;
    int64_t now = 1000000000;
    s.last_activity_at = now;
    assert(opicua_session_is_valid(&s, now + 5000));
    assert(!opicua_session_is_valid(&s, now + 20000000));
    PASS();
}

/* ---- Subscription ---- */
static opicua_datavalue_t sr_fn(const opicua_read_value_id_t *rid, void *ctx) {
    (void)rid; (void)ctx;
    opicua_datavalue_t dv;
    opicua_datavalue_init(&dv);
    opicua_variant_set_double(&dv.value, 42.0);
    dv.status = OPICUA_STATUS_GOOD;
    dv.source_timestamp = opicua_datetime_now();
    return dv;
}
static void test_sub_create(void) {
    TEST("Subscription create");
    opicua_subscription_manager_t mgr;
    opicua_subscription_manager_init(&mgr);
    uint32_t sid = opicua_subscription_create(&mgr, 1, 1000.0, 10000, 10, 1);
    assert(sid > 0);
    assert(opicua_subscription_count(&mgr) == 1);
    opicua_subscription_delete(&mgr, sid);
    PASS();
}
static void test_mi_create(void) {
    TEST("MonitoredItem create");
    opicua_subscription_manager_t mgr;
    opicua_subscription_manager_init(&mgr);
    uint32_t sid = opicua_subscription_create(&mgr, 1, 500.0, 5000, 5, 1);
    opicua_read_value_id_t rid;
    memset(&rid, 0, sizeof(rid));
    rid.node_id = opicua_make_numeric_id(1, 500);
    rid.attribute_id = OPICUA_ATTR_VALUE;
    uint32_t mid = opicua_monitoreditem_create(&mgr, sid, &rid,
        OPICUA_MONITORING_REPORTING, 250.0, 10,
        OPICUA_DATACHANGE_STATUS_VALUE, OPICUA_DEADBAND_NONE, 0.0);
    assert(mid > 0);
    assert(opicua_monitoreditem_count(&mgr) == 1);
    opicua_monitoreditem_delete(&mgr, sid, mid);
    PASS();
}
static void test_deadband(void) {
    TEST("Deadband filter");
    opicua_datavalue_t old_val, new_val;
    opicua_datavalue_init(&old_val);
    opicua_datavalue_init(&new_val);
    opicua_variant_set_double(&old_val.value, 100.0);
    opicua_variant_set_double(&new_val.value, 102.0);
    assert(opicua_deadband_filter(&old_val, &new_val, OPICUA_DEADBAND_ABSOLUTE,
        1.0, OPICUA_DATACHANGE_STATUS_VALUE));
    assert(!opicua_deadband_filter(&old_val, &new_val, OPICUA_DEADBAND_ABSOLUTE,
        5.0, OPICUA_DATACHANGE_STATUS_VALUE));
    assert(opicua_deadband_filter(&old_val, &new_val, OPICUA_DEADBAND_NONE,
        0.0, OPICUA_DATACHANGE_STATUS_VALUE));
    PASS();
}
static void test_sub_publish(void) {
    TEST("Publish loop");
    opicua_subscription_manager_t mgr;
    opicua_subscription_manager_init(&mgr);
    uint32_t sid = opicua_subscription_create(&mgr, 1, 100.0, 1000, 10, 1);
    opicua_read_value_id_t rid;
    memset(&rid, 0, sizeof(rid));
    rid.node_id = opicua_make_numeric_id(1, 500);
    rid.attribute_id = OPICUA_ATTR_VALUE;
    opicua_monitoreditem_create(&mgr, sid, &rid,
        OPICUA_MONITORING_REPORTING, 50.0, 5,
        OPICUA_DATACHANGE_STATUS_VALUE, OPICUA_DEADBAND_NONE, 0.0);
    opicua_notification_message_t msgs[8];
    int64_t now = 1000000000;
    int32_t n = opicua_subscription_publish(&mgr, msgs, 8, now, sr_fn, NULL);
    assert(n == 1);
    assert(msgs[0].notification_count == 1);
    PASS();
}

/* ---- Encoding ---- */
static void test_enc_uint32(void) {
    TEST("Encode/decode UInt32");
    uint8_t buf[128];
    opicua_encoder_t enc;
    opicua_encoder_init(&enc, buf, sizeof(buf));
    assert(opicua_encode_uint32(&enc, 0x12345678));
    opicua_decoder_t dec;
    opicua_decoder_init(&dec, buf, 4);
    uint32_t val = 0;
    assert(opicua_decode_uint32(&dec, &val));
    assert(val == 0x12345678);
    PASS();
}
static void test_enc_string(void) {
    TEST("Encode/decode String");
    uint8_t buf[256];
    opicua_encoder_t enc;
    opicua_encoder_init(&enc, buf, sizeof(buf));
    assert(opicua_encode_string(&enc, "OPC UA"));
    opicua_decoder_t dec;
    opicua_decoder_init(&dec, buf, opicua_encoder_written(&enc));
    char out[64];
    assert(opicua_decode_string(&dec, out, sizeof(out)));
    assert(strcmp(out, "OPC UA") == 0);
    PASS();
}
static void test_enc_nodeid(void) {
    TEST("Encode/decode NodeId");
    uint8_t buf[256];
    opicua_encoder_t enc;
    opicua_encoder_init(&enc, buf, sizeof(buf));
    opicua_nodeid_t nid = opicua_make_numeric_id(1, 42);
    assert(opicua_encode_nodeid(&enc, &nid));
    opicua_decoder_t dec;
    opicua_decoder_init(&dec, buf, opicua_encoder_written(&enc));
    opicua_nodeid_t d;
    assert(opicua_decode_nodeid(&dec, &d));
    assert(opicua_nodeid_equal(&nid, &d));
    PASS();
}
static void test_enc_variant(void) {
    TEST("Encode/decode Variant");
    uint8_t buf[256];
    opicua_encoder_t enc;
    opicua_encoder_init(&enc, buf, sizeof(buf));
    opicua_variant_t var;
    opicua_variant_set_double(&var, 3.14);
    assert(opicua_encode_variant(&enc, &var));
    opicua_decoder_t dec;
    opicua_decoder_init(&dec, buf, opicua_encoder_written(&enc));
    opicua_variant_t d;
    assert(opicua_decode_variant(&dec, &d));
    assert(opicua_variant_equal(&var, &d));
    PASS();
}
static void test_enc_datavalue(void) {
    TEST("Encode/decode DataValue");
    uint8_t buf[256];
    opicua_encoder_t enc;
    opicua_encoder_init(&enc, buf, sizeof(buf));
    opicua_datavalue_t dv;
    opicua_datavalue_init(&dv);
    opicua_variant_set_int32(&dv.value, 12345);
    dv.status = OPICUA_STATUS_GOOD;
    dv.source_timestamp = 1000;
    assert(opicua_encode_datavalue(&enc, &dv));
    opicua_decoder_t dec;
    opicua_decoder_init(&dec, buf, opicua_encoder_written(&enc));
    opicua_datavalue_t d2;
    assert(opicua_decode_datavalue(&dec, &d2));
    assert(d2.status == OPICUA_STATUS_GOOD);
    assert(d2.source_timestamp == 1000);
    PASS();
}

/* ---- Security ---- */
static void test_sha256(void) {
    TEST("SHA-256 hash");
    const char *input = "OPC UA Security";
    uint8_t d1[OPICUA_SHA256_DIGEST_SIZE], d2[OPICUA_SHA256_DIGEST_SIZE];
    opicua_sha256_hash((const uint8_t *)input, strlen(input), d1);
    opicua_sha256_hash((const uint8_t *)input, strlen(input), d2);
    assert(memcmp(d1, d2, OPICUA_SHA256_DIGEST_SIZE) == 0);
    bool all_zero = true;
    for (int i = 0; i < OPICUA_SHA256_DIGEST_SIZE; i++)
        if (d1[i] != 0) { all_zero = false; break; }
    assert(!all_zero);
    PASS();
}
static void test_hmac(void) {
    TEST("HMAC-SHA256");
    const uint8_t key[] = "secret-key";
    const uint8_t msg[] = "authenticate me";
    uint8_t m1[OPICUA_SHA256_DIGEST_SIZE], m2[OPICUA_SHA256_DIGEST_SIZE];
    opicua_hmac_sha256(key, 10, msg, 15, m1);
    opicua_hmac_sha256(key, 10, msg, 15, m2);
    assert(memcmp(m1, m2, OPICUA_SHA256_DIGEST_SIZE) == 0);
    PASS();
}
static void test_aes(void) {
    TEST("AES-256-CTR");
    uint8_t key[32] = {0};
    uint8_t iv[16] = {0};
    const char *pt = "Hello OPC UA!";
    size_t len = strlen(pt);
    uint8_t ct[64], reco[64];
    opicua_aes256_ctr_encrypt(key, iv, (const uint8_t *)pt, len, ct);
    assert(memcmp(pt, ct, len) != 0);
    opicua_aes256_ctr_decrypt(key, iv, ct, len, reco);
    assert(memcmp(pt, reco, len) == 0);
    PASS();
}
static void test_cert(void) {
    TEST("Certificate validation");
    opicua_certificate_store_t store;
    opicua_cert_store_init(&store);
    opicua_certificate_t root;
    memset(&root, 0, sizeof(root));
    memset(root.thumbprint, 0xAA, OPICUA_CERT_THUMBPRINT_SIZE);
    root.valid_from = 0;
    root.valid_to = INT64_MAX;
    opicua_cert_store_add_trusted(&store, &root);
    opicua_certificate_t leaf;
    memset(&leaf, 0, sizeof(leaf));
    memset(leaf.thumbprint, 0xBB, OPICUA_CERT_THUMBPRINT_SIZE);
    leaf.valid_from = 0;
    leaf.valid_to = INT64_MAX;
    opicua_certificate_t chain[] = {leaf, root};
    opicua_statuscode_t st;
    assert(opicua_cert_validate_chain(&store, chain, 2,
        opicua_datetime_now(), &st));
    assert(opicua_status_is_good(st));
    PASS();
}
static void test_secure_channel_sign(void) {
    TEST("Secure channel sign/verify");
    opicua_secure_channel_t ch;
    opicua_secure_channel_init(&ch, 1, OPICUA_SECURITY_SIGN,
        OPICUA_SECPOL_BASIC256);
    memset(ch.client_signing_key, 0x42, OPICUA_HMAC_KEY_SIZE);
    const char *body = "Secure Message";
    size_t blen = strlen(body);
    uint8_t sig[OPICUA_SHA256_DIGEST_SIZE];
    size_t slen = sizeof(sig);
    assert(opicua_status_is_good(
        opicua_secure_channel_sign(&ch, (const uint8_t *)body, blen, sig, &slen)));
    assert(slen == OPICUA_SHA256_DIGEST_SIZE);
    assert(opicua_status_is_good(
        opicua_secure_channel_verify_signature(&ch, (const uint8_t *)body, blen, sig, slen)));
    PASS();
}

/* ---- L7: PubSub Applications ---- */
extern double opicua_pubsub_compute_oee(double, double, double, double, double);
extern double opicua_pubsub_compute_power_factor(double, double);

static void test_oee(void) {
    TEST("OEE calculation (ISO 22400)");
    double oee = opicua_pubsub_compute_oee(420.0, 480.0, 1000.0, 980.0, 3.0);
    assert(oee > 65.0 && oee < 70.0);
    PASS();
}
static void test_pf(void) {
    TEST("Power factor (ISO 50001)");
    double pf = opicua_pubsub_compute_power_factor(80.0, 60.0);
    assert(fabs(pf - 0.8) < 0.01);
    PASS();
}

int main(void) {
    printf("=== mini-opic-ua Test Suite ===\n\n");
    printf("[L1] Types:\n");
    test_nodeid_numeric(); test_nodeid_string(); test_nodeid_hash();
    test_nodeid_to_string(); test_variant_bool(); test_variant_int32();
    test_variant_double(); test_variant_equal(); test_variant_null();
    test_datavalue_init(); test_datavalue_set(); test_datetime_conversion();
    test_datetime_now(); test_statuscode();

    printf("\n[L2-L5] Address Space:\n");
    test_as_init(); test_as_add_node(); test_as_reference();
    test_as_browse(); test_as_read_write(); test_ref_validation();

    printf("\n[L2/L4] Session:\n");
    test_session_lifecycle(); test_session_timeout();

    printf("\n[L5] Subscription:\n");
    test_sub_create(); test_mi_create(); test_deadband(); test_sub_publish();

    printf("\n[L5] Encoding:\n");
    test_enc_uint32(); test_enc_string(); test_enc_nodeid();
    test_enc_variant(); test_enc_datavalue();

    printf("\n[L5] Security:\n");
    test_sha256(); test_hmac(); test_aes(); test_cert();
    test_secure_channel_sign();

    printf("\n[L7] Applications:\n");
    test_oee(); test_pf();

    printf("\n=== %d/%d tests passed ===\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
