#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include "../include/ie_frame.h"

static int tests_run = 0, tests_passed = 0;
#define TEST(name) do { tests_run++; printf("  TEST: %s ... ", name); } while(0)
#define PASS() do { tests_passed++; printf("PASS\n"); } while(0)
#define FAIL(msg) do { printf("FAIL: %s\n", msg); } while(0)

static void test_frame_init(void) {
    TEST("frame_init");
    ie_frame_t frame;
    ie_mac_addr_t dst = {{0x00,0x11,0x22,0x33,0x44,0x55}};
    ie_mac_addr_t src = {{0xAA,0xBB,0xCC,0xDD,0xEE,0xFF}};
    ie_frame_init(&frame, &dst, &src, IE_ETHERTYPE_PROFINET);
    assert(memcmp(frame.dst.octet, dst.octet, 6) == 0);
    assert(memcmp(frame.src.octet, src.octet, 6) == 0);
    assert(frame.ethertype == IE_ETHERTYPE_PROFINET);
    assert(frame.payload_len == 0);
    assert(frame.has_vlan == 0);
    PASS();
}

static void test_frame_append_payload(void) {
    TEST("frame_append_payload");
    ie_frame_t frame;
    ie_mac_addr_t dst = {{0}}, src = {{0}};
    ie_frame_init(&frame, &dst, &src, 0x0800);
    uint8_t data[] = {0x01,0x02,0x03,0x04,0x05};
    int r = ie_frame_append_payload(&frame, data, 5);
    assert(r == 0);
    assert(frame.payload_len == 5);
    assert(memcmp(frame.payload, data, 5) == 0);
    PASS();
}

static void test_frame_vlan(void) {
    TEST("frame_vlan");
    ie_frame_t frame;
    ie_mac_addr_t dst = {{0}}, src = {{0}};
    ie_frame_init(&frame, &dst, &src, 0x0800);
    int r = ie_frame_insert_vlan(&frame, IE_PCP_VOICE, 0, 100);
    assert(r == 0);
    assert(frame.has_vlan == 1);
    assert(frame.vlan_tag.pcp == IE_PCP_VOICE);
    assert(frame.vlan_tag.vid == 100);
    r = ie_frame_insert_vlan(&frame, 0, 0, 200);
    assert(r == -1); /* Already has VLAN */
    PASS();
}

static void test_crc32_known(void) {
    TEST("crc32_known");
    uint8_t data[] = {0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39};
    uint32_t crc = ie_crc32_compute(data, 9);
    /* CRC32 of "123456789" = 0xCBF43926 */
    assert(crc == 0xCBF43926u);
    PASS();
}

static void test_frame_serialize(void) {
    TEST("frame_serialize");
    ie_frame_t frame;
    ie_mac_addr_t dst = {{0x01,0x02,0x03,0x04,0x05,0x06}};
    ie_mac_addr_t src = {{0x0A,0x0B,0x0C,0x0D,0x0E,0x0F}};
    ie_frame_init(&frame, &dst, &src, IE_ETHERTYPE_PROFINET);
    uint8_t pld[] = "Hello Industrial Ethernet";
    ie_frame_append_payload(&frame, pld, 25);
    ie_frame_finalize(&frame);
    uint8_t buf[2048];
    size_t len = ie_frame_serialize(&frame, buf, sizeof(buf));
    assert(len >= 64);
    assert(buf[7] == 0xD5); /* SFD */
    PASS();
}

static void test_forwarding_latency(void) {
    TEST("forwarding_latency");
    double t = ie_forwarding_latency_ns(64, 100e6, IE_FWD_CUT_THROUGH, 1000.0, 0);
    /* Cut-through: (6*8/100e6)*1e9 + 1000 = 480 + 1000 = 1480 ns */
    assert(fabs(t - 1480.0) < 10.0);
    t = ie_forwarding_latency_ns(1518, 100e6, IE_FWD_STORE_AND_FORWARD, 1000.0, 0);
    /* Store-and-forward: (1518*8/100e6)*1e9 + 1000 = 121440 + 1000 = 122440 ns */
    assert(fabs(t - 122440.0) < 10.0);
    PASS();
}

static void test_shannon(void) {
    TEST("shannon_min_snr");
    double snr = ie_shannon_min_snr(31.25e6, 100e6);
    /* 2^(100/31.25) - 1 = 2^3.2 - 1 ~ 8.19 */
    assert(fabs(snr - 8.19) < 0.1);
    PASS();
}

static void test_nyquist(void) {
    TEST("nyquist_check");
    assert(ie_nyquist_check(50e6, 100e6) == 1);
    assert(ie_nyquist_check(50e6, 101e6) == 0);
    PASS();
}

static void test_metcalfe(void) {
    TEST("metcalfe_value");
    double v = ie_metcalfe_value(10, 1);
    assert(fabs(v - 100.0) < 0.01);
    v = ie_metcalfe_value(0, 1);
    assert(v == 0.0);
    PASS();
}

static void test_network_calculus(void) {
    TEST("network_calculus");
    ie_arrival_curve_t arr = {100e6, 50e6, 8000.0, 12144.0};
    ie_service_curve_t svc = {80e6, 10000.0};
    assert(ie_flow_is_sustainable(&arr, &svc) == 1);
    double delay = ie_worst_case_delay_ns(&arr, &svc);
    /* D = 10000 + 8000/80e6*1e9 = 10000 + 100000 = 110000 ns */
    assert(fabs(delay - 110000.0) < 1000.0);
    PASS();
}

int main(void) {
    printf("=== ie_frame tests ===\n");
    test_frame_init();
    test_frame_append_payload();
    test_frame_vlan();
    test_crc32_known();
    test_frame_serialize();
    test_forwarding_latency();
    test_shannon();
    test_nyquist();
    test_metcalfe();
    test_network_calculus();
    printf("\n%d/%d tests passed\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
