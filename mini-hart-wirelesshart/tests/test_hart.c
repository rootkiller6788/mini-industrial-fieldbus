/**
 * @file test_hart.c
 * @brief HART/WirelessHART Test Suite - L1-L8 Verification
 *
 * Tests cover:
 *   L1: Frame initialization, addressing, data structures
 *   L2: Session management, address matching
 *   L4: Loop current conversion (round-trip), checksum, CRC, BER, Nyquist
 *   L5: FSK Goertzel, symbol decision, frame serialization
 *   L6: Command dispatch, multidrop scanning
 *   L7: Channel hopping, time sync, neighbor management
 *   L8: Dijkstra routing, duocast, mesh reliability
 */

#include "hart_core.h"
#include "hart_fsk.h"
#include "hart_protocol.h"
#include "wireless_hart.h"
#include "wireless_mesh.h"
#include "hart_security.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <assert.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) do { printf("  TEST: %s ... ", name); } while(0)
#define PASS() do { printf("PASS\n"); tests_passed++; } while(0)
#define FAIL(msg) do { printf("FAIL: %s\n", msg); tests_failed++; } while(0)
#define CHECK(cond, msg) do { if (cond) PASS(); else FAIL(msg); } while(0)
#define CHECK_EQ(a, b, msg) do { if ((a) == (b)) PASS(); else { printf("FAIL: %s (got %d, expected %d)\n", msg, (int)(a), (int)(b)); tests_failed++; } } while(0)
#define CHECK_FEQ(a, b, tol, msg) do { if (fabs((a)-(b)) < (tol)) PASS(); else { printf("FAIL: %s (got %f, expected %f)\n", msg, a, b); tests_failed++; } } while(0)

/* ============================================================
 * L1: Core Definitions Tests
 * ============================================================ */

static void test_frame_init(void) {
    TEST("frame initialization");
    hart_frame_t frame;
    hart_frame_init(&frame);
    CHECK(frame.preamble_count == HART_PREAMBLE_DEFAULT, "preamble count");
    CHECK(frame.address_len == 1, "address length default");
    CHECK(frame.data_len == 0, "data length zero");
}

static void test_short_address(void) {
    TEST("short address assignment");
    hart_frame_t frame;
    hart_frame_init(&frame);
    hart_frame_set_short_addr(&frame, 7, true);
    CHECK((frame.address[0] & 0x0F) == 7, "poll address bits");
    CHECK(frame.address_len == 1, "short frame addr len");
}

static void test_long_address(void) {
    TEST("long address assignment");
    hart_frame_t frame;
    hart_unique_id_t uid;
    memset(&uid, 0, sizeof(uid));
    uid.manufacturer_id = 0x2A;
    uid.device_id = 0x123456;
    hart_frame_init(&frame);
    hart_frame_set_long_addr(&frame, &uid);
    CHECK(frame.address_len == 5, "long frame addr len");
    CHECK((frame.address[0] & 0x80) != 0, "long frame bit set");
}

/* ============================================================
 * L2: Checksum Tests
 * ============================================================ */

static void test_checksum(void) {
    TEST("checksum computation and verification");
    hart_frame_t frame;
    hart_frame_init(&frame);
    frame.delimiter = HART_DELIM_MASTER;
    frame.address[0] = 0x07;
    frame.address_len = 1;
    frame.command = HART_CMD_READ_PV;
    frame.byte_count = 0;
    frame.data_len = 0;
    frame.checksum = hart_compute_checksum(&frame);
    CHECK(hart_verify_checksum(&frame), "checksum verified");

    /* Single bit error should be detected */
    frame.checksum ^= 0x01;
    CHECK(!hart_verify_checksum(&frame), "single bit error detected");
}

/* ============================================================
 * L4: Loop Current Conversion (Fundamental Law)
 * ============================================================ */

static void test_loop_current_conversion(void) {
    TEST("4-20mA to engineering conversion");
    double pv = hart_loop_current_to_eng(12.0, 0.0, 100.0);
    CHECK_FEQ(pv, 50.0, 1e-10, "mid-scale engineering value");

    /* 4 mA = 0% */
    pv = hart_loop_current_to_eng(4.0, 0.0, 100.0);
    CHECK_FEQ(pv, 0.0, 1e-10, "4mA = 0%");

    /* 20 mA = 100% */
    pv = hart_loop_current_to_eng(20.0, 0.0, 100.0);
    CHECK_FEQ(pv, 100.0, 1e-10, "20mA = 100%");

    /* Round-trip test */
    TEST("4-20mA round-trip conversion");
    double original = 75.5;
    double current = hart_eng_to_loop_current(original, 0.0, 100.0);
    double recovered = hart_loop_current_to_eng(current, 0.0, 100.0);
    CHECK_FEQ(original, recovered, 1e-10, "round-trip identity");
}

/* ============================================================
 * L4: Nyquist Criterion Verification
 * ============================================================ */

static void test_nyquist_criterion(void) {
    TEST("Nyquist sampling criterion for FSK");
    /* f_max = 2200 Hz, fs >= 2 * f_max = 4400 Hz */
    double fs_min = 2.0 * HART_FSK_SPACE_HZ;
    CHECK(fs_min <= 9600.0, "9600 Hz meets Nyquist");
    CHECK(fs_min > 4000.0, "Nyquist rate > 4000 Hz");
}

/* ============================================================
 * L5: Goertzel Algorithm and FSK Symbol Decision
 * ============================================================ */

static void test_goertzel_magnitude(void) {
    TEST("Goertzel magnitude at mark frequency");
    /* Generate a synthetic 1200 Hz sine wave */
    double samples[8];
    double sample_rate = 9600.0;
    double freq = HART_FSK_MARK_HZ;
    uint32_t i;
    for (i = 0; i < 8; i++) {
        samples[i] = sin(2.0 * M_PI * freq * i / sample_rate);
    }
    double mag_mark = hart_goertzel_magnitude(samples, 8, HART_FSK_MARK_HZ, sample_rate);
    double mag_space = hart_goertzel_magnitude(samples, 8, HART_FSK_SPACE_HZ, sample_rate);
    CHECK(mag_mark > mag_space, "mark energy > space energy for 1200Hz signal");
}

static void test_fsk_symbol_decision(void) {
    TEST("FSK symbol decision logic");
    double confidence;
    int bit = hart_fsk_symbol_decision(100.0, 10.0, &confidence);
    CHECK(bit == 1, "mark dominates -> bit 1");
    CHECK(confidence > 0.8, "high confidence");

    bit = hart_fsk_symbol_decision(10.0, 100.0, &confidence);
    CHECK(bit == 0, "space dominates -> bit 0");
    CHECK(confidence > 0.8, "high confidence");
}

/* ============================================================
 * L4: BER Estimation
 * ============================================================ */

static void test_ber_estimation(void) {
    TEST("FSK BER estimation at 10 dB Eb/N0");
    double ber_nc = hart_fsk_ber_noncoherent(10.0);
    double ber_c = hart_fsk_ber_coherent(10.0);
    /* BER at 10 dB should be small (< 1e-2) */
    CHECK(ber_nc < 1e-2, "noncoherent BER < 1%");
    CHECK(ber_c < 1e-2, "coherent BER < 1%");
    /* Coherent should be better than non-coherent at same Eb/N0 */
    CHECK(ber_c < ber_nc, "coherent BER < noncoherent BER");

    TEST("FSK BER at low Eb/N0 (0 dB)");
    ber_nc = hart_fsk_ber_noncoherent(0.0);
    CHECK(ber_nc > 1e-3 && ber_nc < 0.5, "noncoherent BER in [1e-3, 0.5]");
}

/* ============================================================
 * L5: Frame Serialization
 * ============================================================ */

static void test_frame_serialization(void) {
    TEST("frame serialize and deserialize");
    hart_frame_t original, recovered;
    hart_unique_id_t uid;
    memset(&uid, 0, sizeof(uid));
    uid.manufacturer_id = 0x10;
    uid.device_id = 0xABCDEF;

    hart_frame_init(&original);
    hart_frame_set_long_addr(&original, &uid);
    original.command = HART_CMD_READ_PV;
    original.data_len = 2;
    original.data[0] = 0xAA;
    original.data[1] = 0x55;
    original.byte_count = original.data_len;
    original.checksum = hart_compute_checksum(&original);

    uint8_t wire_buf[256];
    uint32_t wire_len = hart_serialize_frame(&original, wire_buf, sizeof(wire_buf));
    CHECK(wire_len > 10, "wire format has reasonable length");

    bool ok = hart_deserialize_frame(wire_buf, wire_len, &recovered);
    CHECK(ok, "deserialize succeeded");
    CHECK_EQ(recovered.command, HART_CMD_READ_PV, "command preserved");
    CHECK_EQ(recovered.data[0], 0xAA, "data[0] preserved");
    CHECK_EQ(recovered.data[1], 0x55, "data[1] preserved");
}

/* ============================================================
 * L6: Command Dispatch
 * ============================================================ */

static void test_command_dispatch(void) {
    TEST("command dispatch - read unique ID");
    hart_device_session_t session;
    hart_session_init(&session);
    session.device.unique_id.manufacturer_id = 0x42;
    session.device.unique_id.device_id = 0xDEADBEEF;

    hart_frame_t request, response;
    hart_frame_init(&request);
    request.command = HART_CMD_READ_UNIQUE_ID;

    uint8_t rc = hart_dispatch_command(&session, &request, &response);
    CHECK_EQ(rc, HART_RC_SUCCESS, "command successful");
    CHECK(response.data_len >= 11, "response has enough data");
    CHECK_EQ(response.data[0], 0x42, "manufacturer ID returned");
}

static void test_write_protect(void) {
    TEST("command dispatch - write protect enforcement");
    hart_device_session_t session;
    hart_session_init(&session);
    session.device.write_protect = 1;

    hart_frame_t request, response;
    hart_frame_init(&request);
    request.command = HART_CMD_WRITE_MESSAGE;
    request.data_len = 24;

    uint8_t rc = hart_dispatch_command(&session, &request, &response);
    CHECK_EQ(rc, HART_RC_WRITE_PROTECT, "write protect enforced");
}

static void test_broadcast_address(void) {
    TEST("broadcast address detection");
    hart_frame_t frame;
    hart_frame_init(&frame);
    frame.address_len = 1;
    frame.address[0] = 0x00;  /* Poll address 0 */
    CHECK(hart_is_broadcast(&frame), "address 0 is broadcast");
}

/* ============================================================
 * L5: WirelessHART Time Synchronization
 * ============================================================ */

static void test_time_sync(void) {
    TEST("WirelessHART time synchronization");
    whart_time_sync_t sync;
    whart_time_sync_init(&sync);

    /* Initial sync: ASN=1000 at local time 10,000,000 us (10 seconds) */
    whart_time_sync_update(&sync, 1000, 10000000);

    /* After 100 slots (1 second), ASN should be ~1100 */
    uint32_t asn = whart_asn_from_local_time(&sync, 11000000);
    CHECK(asn >= 1095 && asn <= 1105, "ASN within 5 slots of expected");
}

/* ============================================================
 * L8: Dijkstra Routing
 * ============================================================ */

static void test_dijkstra_routing(void) {
    TEST("Dijkstra shortest path on simple graph");
    whart_network_graph_t graph;
    memset(&graph, 0, sizeof(graph));
    graph.num_nodes = 4;
    graph.nodes[0] = 0x0001;  /* Gateway */
    graph.nodes[1] = 0x8001;  /* Router */
    graph.nodes[2] = 0x8002;  /* Field device */
    graph.nodes[3] = 0x8003;  /* Field device */

    /* Edges: 0-1 (cost 1), 1-2 (cost 2), 0-3 (cost 5) */
    graph.has_edge[0][1] = true; graph.adjacency[0][1] = 1.0;
    graph.has_edge[1][0] = true; graph.adjacency[1][0] = 1.0;
    graph.has_edge[1][2] = true; graph.adjacency[1][2] = 2.0;
    graph.has_edge[2][1] = true; graph.adjacency[2][1] = 2.0;
    graph.has_edge[0][3] = true; graph.adjacency[0][3] = 5.0;
    graph.has_edge[3][0] = true; graph.adjacency[3][0] = 5.0;

    double dist[WHART_MAX_NEIGHBORS];
    int32_t prev[WHART_MAX_NEIGHBORS];
    whart_dijkstra(&graph, 0, dist, prev);

    /* Distance to node 2 via node 1 should be 3.0 */
    CHECK_FEQ(dist[2], 3.0, 0.01, "shortest path cost to node 2");
    CHECK_EQ(prev[2], 1, "predecessor of node 2 is node 1");
    CHECK_EQ(prev[1], 0, "predecessor of node 1 is gateway");
}

/* ============================================================
 * L3: CRC-16
 * ============================================================ */

static void test_crc16(void) {
    TEST("CRC-16-CCITT computation");
    const char *test_str = "123456789";
    uint16_t crc = hart_crc16_compute((const uint8_t *)test_str, 9);
    /* Standard CRC-16-CCITT check value for \"123456789\" is 0x29B1 */
    CHECK(crc == 0x29B1, "CRC-16-CCITT check value matches");

    TEST("CRC-16 error detection");
    uint8_t data[] = {0x01, 0x02, 0x03, 0x04, 0x05};
    uint16_t crc1 = hart_crc16_compute(data, 5);
    /* Flip one bit */
    data[2] ^= 0x01;
    uint16_t crc2 = hart_crc16_compute(data, 5);
    CHECK(crc1 != crc2, "single bit flip changes CRC");
}

/* ============================================================
 * L5: Channel Hopping
 * ============================================================ */

static void test_channel_hopping(void) {
    TEST("channel hopping produces valid channels");
    uint32_t asn;
    uint8_t blacklist[4] = {0};
    uint8_t bl_len = 0;

    for (asn = 0; asn < 100; asn++) {
        uint8_t ch = whart_channel_hop(asn, 0, blacklist, bl_len);
        CHECK(ch >= 11 && ch <= 26, "channel in valid range");
    }
}

static void test_channel_blacklist(void) {
    TEST("channel hopping with blacklist");
    uint8_t blacklist[] = {11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25};
    uint8_t bl_len = 15;
    /* Only channel 26 should be available */
    uint8_t ch = whart_channel_hop(0, 0, blacklist, bl_len);
    CHECK_EQ(ch, 26, "only channel 26 available after blacklist");
}

/* ============================================================
 * L6: Neighbor Management
 * ============================================================ */

static void test_neighbor_management(void) {
    TEST("neighbor add and prune");
    whart_device_t dev;
    whart_device_init(&dev, WHART_ROLE_FIELD_DEVICE);
    dev.uptime_s = 100;

    hart_unique_id_t uid;
    memset(&uid, 0, sizeof(uid));
    uid.device_id = 0x123456;

    bool added = whart_add_neighbor(&dev, 0x8001, &uid, -45);
    CHECK(added, "neighbor added");
    CHECK_EQ(dev.num_neighbors, 1, "neighbor count incremented");

    /* Simulate aging: set last_heard to old time */
    dev.neighbors[0].last_heard_s = 10;
    dev.uptime_s = 200;
    whart_prune_neighbors(&dev, 60);
    CHECK_EQ(dev.num_neighbors, 0, "aged neighbor pruned");
}

/* ============================================================
 * L8: Link Quality
 * ============================================================ */

static void test_link_quality(void) {
    TEST("link quality metric update");
    whart_link_metric_t metric;
    memset(&metric, 0, sizeof(metric));

    /* Good link */
    whart_update_link_metric(&metric, -40, 200, true, 0.2);
    CHECK(metric.link_score > 0.7, "good link has high score");
    CHECK_FEQ(metric.packet_error_rate, 0.0, 0.01, "PER is 0 for good link");

    /* Introduce packet loss */
    uint8_t i;
    for (i = 0; i < 50; i++) {
        whart_update_link_metric(&metric, -60, 150, (i % 3) != 0, 0.2);
    }
    CHECK(metric.link_score > 0.0 && metric.link_score < 1.0, "degraded link score in range");
}

/* ============================================================
 * L8: Mesh Reliability
 * ============================================================ */

static void test_mesh_reliability(void) {
    TEST("mesh reliability computation");
    whart_routing_table_t rt;
    whart_routing_init(&rt, 0x8001, 0x0001);

    /* Add a route entry with 2 hops */
    rt.entries[0].destination = 0x8001;
    rt.entries[0].next_hop = 0x8002;
    rt.entries[0].hop_count = 2;
    rt.num_entries = 1;

    double rel = whart_mesh_reliability(&rt, 0x8001, 0x0001);
    CHECK(rel > 0.9, "2-hop mesh reliability > 90%");
}

/* ============================================================
 * L4: Friis Path Loss
 * ============================================================ */

static void test_friis_path_loss(void) {
    TEST("Friis path loss at 10m, 2400 MHz");
    double pl = whart_friis_path_loss_db(10.0, 2400.0);
    /* Expected: ~60 dB at 10m, 2.4 GHz */
    CHECK(pl > 50.0 && pl < 70.0, "path loss in expected range");

    TEST("Range estimation from RSSI");
    double range = whart_range_from_rssi(-60, 0, 2400.0);
    /* -60 dBm at 0 dBm TX -> path loss = 60 dB -> ~10m at 2.4 GHz */
    CHECK(range > 1.0 && range < 50.0, "range estimate in expected range");
}

/* ============================================================
 * Main
 * ============================================================ */

int main(void) {
    printf("=== HART/WirelessHART Test Suite ===\n\n");

    printf("--- L1: Core Definitions ---\n");
    test_frame_init();
    test_short_address();
    test_long_address();

    printf("\n--- L2: Checksum ---\n");
    test_checksum();

    printf("\n--- L4: Fundamental Laws ---\n");
    test_loop_current_conversion();
    test_nyquist_criterion();
    test_ber_estimation();
    test_friis_path_loss();

    printf("\n--- L3, L5: FSK & Algorithms ---\n");
    test_goertzel_magnitude();
    test_fsk_symbol_decision();
    test_frame_serialization();
    test_channel_hopping();
    test_channel_blacklist();
    test_time_sync();
    test_crc16();

    printf("\n--- L6: Protocol & Network ---\n");
    test_command_dispatch();
    test_write_protect();
    test_broadcast_address();
    test_neighbor_management();

    printf("\n--- L8: Advanced Routing ---\n");
    test_dijkstra_routing();
    test_link_quality();
    test_mesh_reliability();

    printf("\n========================================\n");
    printf("RESULTS: %d passed, %d failed, %d total\n",
           tests_passed, tests_failed, tests_passed + tests_failed);

    return tests_failed > 0 ? 1 : 0;
}
