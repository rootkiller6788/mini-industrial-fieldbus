#include "fbg_gateway.h"
#include "fbg_queue.h"
#include "fbg_crc.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>

static int tests_run = 0;
static int tests_passed = 0;
#define T(n) do { tests_run++; printf("  TEST: %s ... ", n); } while(0)
#define P() do { printf("PASS\n"); tests_passed++; } while(0)

/* L6: Gateway initialization */
static void test_gateway_init(void) {
    T("gateway_init");
    fbg_config_t cfg;
    fbg_config_init(&cfg);
    fbg_gateway_t gw;
    fbg_error_t err = fbg_gateway_init(&gw, &cfg);
    assert(err == FBG_OK);
    assert(gw.initialized == true);
    assert(gw.state == FBG_STATE_IDLE);
    P();
}

/* L6: Gateway add port */
static void test_gateway_add_port(void) {
    T("gateway_add_port");
    fbg_config_t cfg;
    fbg_config_init(&cfg);
    fbg_gateway_t gw;
    fbg_gateway_init(&gw, &cfg);

    fbg_port_desc_t port;
    fbg_port_init(&port, FBG_BUS_MODBUS_RTU, 9600, FBG_ROLE_MASTER);
    port.port_id = 0;

    fbg_error_t err = fbg_gateway_add_port(&gw, &port);
    assert(err == FBG_OK);
    assert(gw.ports[0].enabled == true);
    assert(gw.ports[0].bus_type == FBG_BUS_MODBUS_RTU);
    P();
}

/* L5: Routing table add and lookup */
static void test_route_add_lookup(void) {
    T("route_add_lookup");
    fbg_routing_table_t table;
    fbg_routing_table_init(&table);

    fbg_route_entry_t route = {
        .src_bus = FBG_BUS_MODBUS_RTU,
        .dst_bus = FBG_BUS_MODBUS_TCP,
        .src_port = 0,
        .dst_port = 1,
        .src_addr_start = 1,
        .src_addr_end = 10,
        .dst_addr_base = 100,
        .enabled = true,
        .bidirectional = false,
        .endian_conv = FBG_ENDIAN_BIG,
        .proto_map_id = 0,
        .priority = 1.0
    };

    fbg_error_t err = fbg_route_add(&table, &route);
    assert(err == FBG_OK);
    assert(table.count == 1);

    uint8_t dst_port, dst_addr, proto_map_id;
    fbg_endian_t endian_conv;
    err = fbg_route_lookup(&table, FBG_BUS_MODBUS_RTU, 0, 5,
                            &dst_port, &dst_addr, &endian_conv, &proto_map_id);
    assert(err == FBG_OK);
    assert(dst_port == 1);
    assert(dst_addr == 104);  /* base 100 + offset 4 */
    assert(endian_conv == FBG_ENDIAN_BIG);
    P();
}

/* L5: Route lookup - not found */
static void test_route_not_found(void) {
    T("route_not_found");
    fbg_routing_table_t table;
    fbg_routing_table_init(&table);

    fbg_route_entry_t route = {
        .src_bus = FBG_BUS_MODBUS_RTU,
        .dst_bus = FBG_BUS_MODBUS_TCP,
        .src_port = 0,
        .dst_port = 1,
        .src_addr_start = 1,
        .src_addr_end = 10,
        .dst_addr_base = 100,
        .enabled = true,
        .bidirectional = false
    };
    fbg_route_add(&table, &route);

    uint8_t dst_port, dst_addr, proto_map_id;
    fbg_endian_t endian_conv;
    fbg_error_t err = fbg_route_lookup(&table, FBG_BUS_MODBUS_RTU, 0, 50,
                                        &dst_port, &dst_addr, &endian_conv,
                                        &proto_map_id);
    assert(err == FBG_ERR_ROUTE_NOT_FOUND);
    P();
}

/* L6: Modbus RTU to TCP conversion */
static void test_modbus_rtu_to_tcp(void) {
    T("modbus_rtu_to_tcp");
    /* Modbus RTU: read holding register (FC 0x03) */
    uint8_t rtu[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x84, 0x0A};
    uint8_t tcp[260];
    uint16_t tcp_len;

    fbg_error_t err = fbg_convert_modbus_rtu_to_tcp(rtu, sizeof(rtu),
                                                      tcp, sizeof(tcp), &tcp_len);
    assert(err == FBG_OK);
    /* MBAP: TransID(0x0001) + ProtoID(0x0000) + Length(6) + UnitID(0x01)
       + FC(0x03) + Data(0x00,0x00,0x00,0x01) = 12 bytes */
    assert(tcp_len == 12);
    assert(tcp[0] == 0x00 && tcp[1] == 0x01);  /* Transaction ID */
    assert(tcp[2] == 0x00 && tcp[3] == 0x00);  /* Protocol ID */
    assert(tcp[6] == 0x01);  /* Unit ID = slave addr */
    assert(tcp[7] == 0x03);  /* Function code preserved */
    P();
}

/* L6: Modbus TCP to RTU conversion */
static void test_modbus_tcp_to_rtu(void) {
    T("modbus_tcp_to_rtu");
    uint8_t tcp[] = {0x00, 0x01, 0x00, 0x00, 0x00, 0x06,
                      0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    uint8_t rtu[260];
    uint16_t rtu_len;

    fbg_error_t err = fbg_convert_modbus_tcp_to_rtu(tcp, sizeof(tcp),
                                                      rtu, sizeof(rtu), &rtu_len);
    assert(err == FBG_OK);
    assert(rtu[0] == 0x01);  /* Slave addr = Unit ID */
    assert(rtu[1] == 0x03);  /* FC */
    /* CRC should be valid */
    uint16_t crc = fbg_crc16_modbus(rtu, rtu_len);
    assert(crc == 0x0000);  /* CRC of frame including valid CRC = 0 */
    P();
}

/* L4: Little's Law queue dimensioning */
static void test_littles_law(void) {
    T("littles_law");
    uint32_t queue_depth;
    double avg_wait_ms;

    fbg_error_t err = fbg_queue_dimension_littles_law(100.0, 200.0,
                                                        &queue_depth, &avg_wait_ms);
    assert(err == FBG_OK);
    /* λ=100, μ=200: ρ=0.5, L=1.0, W=10ms */
    assert(queue_depth >= 1);
    assert(avg_wait_ms > 5.0 && avg_wait_ms < 20.0);

    /* Unstable system */
    err = fbg_queue_dimension_littles_law(200.0, 100.0,
                                           &queue_depth, &avg_wait_ms);
    assert(err == FBG_ERR_GATEWAY_OVERLOAD);
    P();
}

/* L4: Shannon throughput bound */
static void test_shannon_bound(void) {
    T("shannon_bound");
    double max_tput;
    fbg_error_t err = fbg_shannon_throughput_bound(1000000, 30.0, &max_tput);
    assert(err == FBG_OK);
    /* C ≈ 500000 * log2(1+1000) ≈ 500000 * 9.97 ≈ 5 Mbps */
    assert(max_tput > 4000000.0 && max_tput < 6000000.0);
    P();
}

/* L4: Token ring latency */
static void test_token_ring_latency(void) {
    T("token_ring_latency");
    double wc = fbg_token_ring_worst_case_latency(100.0, 32, 200.0);
    /* T_wc = 100 * (32-1) + 200 + 100 = 3100 + 200 + 100 = 3400 us */
    assert(wc > 3000.0 && wc < 4000.0);
    P();
}

/* L5: Routing table clear */
static void test_route_clear(void) {
    T("route_clear");
    fbg_routing_table_t table;
    fbg_routing_table_init(&table);
    fbg_route_entry_t route = { .src_bus = FBG_BUS_MODBUS_RTU,
        .dst_bus = FBG_BUS_MODBUS_TCP, .enabled = true };
    fbg_route_add(&table, &route);
    assert(table.count == 1);
    fbg_routing_table_clear(&table);
    assert(table.count == 0);
    P();
}

int main(void) {
    printf("=== test_fbg_gateway ===\n");
    test_gateway_init();
    test_gateway_add_port();
    test_route_add_lookup();
    test_route_not_found();
    test_modbus_rtu_to_tcp();
    test_modbus_tcp_to_rtu();
    test_littles_law();
    test_shannon_bound();
    test_token_ring_latency();
    test_route_clear();
    printf("\n=== Results: %d/%d tests passed ===\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
