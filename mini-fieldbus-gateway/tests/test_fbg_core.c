#include "fbg_core.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) do { tests_run++; printf("  TEST: %s ... ", name); } while(0)
#define PASS() do { printf("PASS\n"); tests_passed++; } while(0)

static void test_bus_type_str(void) {
    TEST("bus_type_str");
    assert(strcmp(fbg_bus_type_str(FBG_BUS_MODBUS_RTU), "Modbus RTU") == 0);
    assert(strcmp(fbg_bus_type_str(FBG_BUS_CAN_20A), "CAN 2.0A") == 0);
    assert(strcmp(fbg_bus_type_str(FBG_BUS_ETHERCAT), "EtherCAT") == 0);
    assert(strcmp(fbg_bus_type_str(FBG_BUS_PROFINET), "PROFINET IO") == 0);
    assert(strcmp(fbg_bus_type_str(FBG_BUS_COUNT), "Unknown") == 0);
    PASS();
}

static void test_error_str(void) {
    TEST("error_str");
    assert(strcmp(fbg_error_str(FBG_OK), "OK") == 0);
    assert(strcmp(fbg_error_str(FBG_ERR_CRC_MISMATCH), "CRC mismatch") == 0);
    assert(strcmp(fbg_error_str(FBG_ERR_TIMEOUT), "Timeout") == 0);
    PASS();
}

static void test_state_str(void) {
    TEST("state_str");
    assert(strcmp(fbg_state_str(FBG_STATE_IDLE), "IDLE") == 0);
    assert(strcmp(fbg_state_str(FBG_STATE_ERROR), "ERROR") == 0);
    assert(strcmp(fbg_state_str(FBG_STATE_DONE), "DONE") == 0);
    PASS();
}

static void test_config_init(void) {
    TEST("config_init");
    fbg_config_t cfg;
    fbg_error_t err = fbg_config_init(&cfg);
    assert(err == FBG_OK);
    assert(cfg.mode == FBG_MODE_STORE_FORWARD);
    assert(cfg.rt_class == FBG_RT_SOFT);
    assert(cfg.max_queue_depth == 64);
    assert(cfg.response_timeout_us == 1000000);
    assert(cfg.enable_diagnostics == true);
    assert(strcmp(cfg.gateway_name, "FBG-Gateway") == 0);
    PASS();
}

static void test_config_init_null(void) {
    TEST("config_init_null");
    fbg_error_t err = fbg_config_init(NULL);
    assert(err == FBG_ERR_PARAM_INVALID);
    PASS();
}

static void test_port_init(void) {
    TEST("port_init");
    fbg_port_desc_t port;
    fbg_error_t err = fbg_port_init(&port, FBG_BUS_MODBUS_RTU,
                                      (uint32_t)9600, FBG_ROLE_MASTER);
    assert(err == FBG_OK);
    assert(port.bus_type == FBG_BUS_MODBUS_RTU);
    assert(port.baud_rate == 9600);
    assert(port.role == FBG_ROLE_MASTER);
    assert(port.enabled == true);
    assert(port.endianness == FBG_ENDIAN_BIG);
    PASS();
}

static void test_port_init_can_endian(void) {
    TEST("port_init_can_endian");
    fbg_port_desc_t port;
    fbg_error_t err = fbg_port_init(&port, FBG_BUS_CAN_20A,
                                      (uint32_t)500000, FBG_ROLE_SLAVE);
    assert(err == FBG_OK);
    assert(port.endianness == FBG_ENDIAN_LITTLE);
    PASS();
}

static void test_port_init_null(void) {
    TEST("port_init_null");
    fbg_error_t err = fbg_port_init(NULL, FBG_BUS_MODBUS_RTU, 9600,
                                     FBG_ROLE_MASTER);
    assert(err == FBG_ERR_PARAM_INVALID);
    PASS();
}

static void test_max_payload(void) {
    TEST("max_payload");
    assert(fbg_max_payload(FBG_BUS_MODBUS_RTU) == 252);
    assert(fbg_max_payload(FBG_BUS_CAN_20A) == 8);
    assert(fbg_max_payload(FBG_BUS_PROFIBUS_DP) == 244);
    assert(fbg_max_payload(FBG_BUS_ETHERCAT) == 1486);
    assert(fbg_max_payload(FBG_BUS_PROFINET) == 1440);
    PASS();
}

static void test_default_crc_bits(void) {
    TEST("default_crc_bits");
    assert(fbg_default_crc_bits(FBG_BUS_MODBUS_RTU) == 16);
    assert(fbg_default_crc_bits(FBG_BUS_CAN_20A) == 15);
    assert(fbg_default_crc_bits(FBG_BUS_PROFIBUS_DP) == 8);
    assert(fbg_default_crc_bits(FBG_BUS_PROFINET) == 32);
    assert(fbg_default_crc_bits(FBG_BUS_MODBUS_TCP) == 32);
    PASS();
}

static void test_default_baud(void) {
    TEST("default_baud");
    assert(fbg_default_baud(FBG_BUS_MODBUS_RTU) == 9600);
    assert(fbg_default_baud(FBG_BUS_CAN_20A) == 500000);
    assert(fbg_default_baud(FBG_BUS_PROFIBUS_DP) == 1500000);
    assert(fbg_default_baud(FBG_BUS_PROFINET) == 100000000);
    assert(fbg_default_baud(FBG_BUS_ETHERCAT) == 100000000);
    PASS();
}

static void test_transmission_delay(void) {
    TEST("transmission_delay");
    double delay = fbg_transmission_delay_us(1000, 1000000);
    assert(fabs(delay - 1000.0) < 0.01);
    delay = fbg_transmission_delay_us(8, 9600);
    assert(delay > 800.0 && delay < 860.0);
    delay = fbg_transmission_delay_us(100, 0);
    assert(delay == 0.0);
    PASS();
}

static void test_propagation_delay(void) {
    TEST("propagation_delay");
    double delay = fbg_propagation_delay_us(100.0, 0.67);
    assert(delay > 0.4 && delay < 0.6);
    delay = fbg_propagation_delay_us(0.0, 0.67);
    assert(delay == 0.0);
    delay = fbg_propagation_delay_us(100.0, 0.0);
    assert(delay == 0.0);
    PASS();
}

static void test_qos_reset(void) {
    TEST("qos_reset");
    fbg_qos_metrics_t m;
    m.frames_forwarded = 100;
    m.avg_latency_us = 50.0;
    fbg_qos_reset(&m);
    assert(m.frames_forwarded == 0);
    assert(m.avg_latency_us == 0.0);
    assert(m.bytes_forwarded == 0);
    PASS();
}

static void test_qos_update_forward(void) {
    TEST("qos_update_forward");
    fbg_qos_metrics_t m;
    fbg_qos_reset(&m);
    fbg_qos_update_forward(&m, 100.0, 256);
    assert(m.frames_forwarded == 1);
    assert(m.bytes_forwarded == 256);
    assert(m.avg_latency_us == 100.0);
    assert(m.min_latency_us == 100.0);
    assert(m.max_latency_us == 100.0);
    fbg_qos_update_forward(&m, 200.0, 128);
    assert(m.frames_forwarded == 2);
    assert(m.bytes_forwarded == 384);
    assert(m.max_latency_us == 200.0);
    PASS();
}

static void test_qos_update_drop(void) {
    TEST("qos_update_drop");
    fbg_qos_metrics_t m;
    fbg_qos_reset(&m);
    fbg_qos_update_forward(&m, 100.0, 100);
    fbg_qos_update_drop(&m);
    assert(m.frames_dropped == 1);
    assert(m.packet_loss_rate > 0.0);
    PASS();
}

int main(void) {
    printf("=== test_fbg_core ===\n");
    test_bus_type_str();
    test_error_str();
    test_state_str();
    test_config_init();
    test_config_init_null();
    test_port_init();
    test_port_init_can_endian();
    test_port_init_null();
    test_max_payload();
    test_default_crc_bits();
    test_default_baud();
    test_transmission_delay();
    test_propagation_delay();
    test_qos_reset();
    test_qos_update_forward();
    test_qos_update_drop();
    printf("\n=== Results: %d/%d tests passed ===\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
