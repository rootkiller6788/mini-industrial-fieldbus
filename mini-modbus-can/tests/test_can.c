/**
 * @file test_can.c
 * @brief CAN and CANopen protocol tests
 */

#include "../include/can_core.h"
#include "../include/canopen.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>

static int passed = 0, failed = 0;
#define TEST(n) printf("  TEST: %s ... ", n)
#define PASS() do { printf("PASS\n"); passed++; } while(0)
#define FAIL(m) do { printf("FAIL: %s\n", m); failed++; } while(0)
#define ASSERT_EQ(a,b,m) do { if((a)!=(b)){FAIL(m);return;} } while(0)
#define ASSERT_TRUE(c,m) do { if(!(c)){FAIL(m);return;} } while(0)

/* L3: CRC-15 */
static void test_crc15_basic(void)
{
    TEST("CAN CRC-15 basic");
    uint8_t data[] = {0x12, 0x34, 0x56, 0x78};
    uint16_t crc = can_crc15(data, 4);
    ASSERT_TRUE(crc > 0, "CRC should be non-zero");
    ASSERT_TRUE((crc & 0x8000) == 0, "CRC must be 15-bit");
    PASS();
}

static void test_crc15_empty(void)
{
    TEST("CAN CRC-15 empty data");
    uint16_t crc = can_crc15(NULL, 0);
    ASSERT_EQ(crc, 0, "Empty CRC should be 0");
    PASS();
}

/* L3: Bit stuffing */
static void test_bit_stuffing_overhead(void)
{
    TEST("Bit stuffing overhead for alternating pattern");
    uint8_t data[] = {0xAA, 0xAA};
    uint32_t overhead = can_bit_stuffing_overhead(data, 16);
    /* Alternating 1010... — no consecutive runs > 5 */
    ASSERT_EQ(overhead, 0, "Alternating pattern needs no stuffing");
    PASS();
}

static void test_bit_stuffing_six_ones(void)
{
    TEST("Bit stuffing: 6 consecutive ones");
    uint8_t data[] = {0xFF};
    /* 11111111 → after 5 ones, stuff bit inserted → 2 stuff bits total */
    uint32_t overhead = can_bit_stuffing_overhead(data, 8);
    ASSERT_EQ(overhead, 1, "Six ones should trigger one stuff bit");
    PASS();
}

/* L4: Bus length */
static void test_bus_length_1mbps(void)
{
    TEST("Max bus length at 1 Mbps");
    double len = can_max_bus_length(1000000, 8, 125.0);
    ASSERT_TRUE(len > 30.0 && len < 120.0, "1 Mbps bus length should be ~40-100m");
    PASS();
}

static void test_prop_seg_for_length(void)
{
    TEST("Propagation segment for 50m bus");
    uint8_t prop = can_prop_seg_for_length(50.0, 125.0);
    ASSERT_TRUE(prop >= 2 && prop <= 6, "50m bus needs reasonable prop_seg");
    PASS();
}

/* L4: Throughput */
static void test_can_throughput(void)
{
    TEST("CAN effective throughput");
    double tp = can_effective_throughput(500000, 8, CAN_ID_STANDARD);
    ASSERT_TRUE(tp > 0.0 && tp < 500000.0, "Throughput should be positive < bit rate");
    PASS();
}

/* L5: Frame encode/decode */
static void test_can_encode_decode(void)
{
    TEST("CAN frame encode and decode roundtrip");
    can_message_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.id = 0x123;
    msg.id_format = CAN_ID_STANDARD;
    msg.type = CAN_FRAME_DATA;
    msg.dlc = 3;
    msg.data[0] = 0xAA;
    msg.data[1] = 0xBB;
    msg.data[2] = 0xCC;

    uint8_t bit_buffer[64];
    int bits = can_encode_frame(&msg, bit_buffer, sizeof(bit_buffer));
    ASSERT_TRUE(bits > 0, "Encode should produce output");

    can_message_t decoded;
    int rc = can_decode_frame(bit_buffer, (uint32_t)(bits * 8), &decoded);
    ASSERT_EQ(rc, 0, "Decode should succeed");
    ASSERT_EQ(decoded.id, 0x123, "Decoded ID mismatch");
    ASSERT_EQ(decoded.dlc, 3, "Decoded DLC mismatch");
    PASS();
}

/* L6: Arbitration */
static void test_arbitration_lower_id_wins(void)
{
    TEST("CAN arbitration: lower ID wins");
    can_message_t msgs[3];
    memset(msgs, 0, sizeof(msgs));
    msgs[0].id = 0x500;
    msgs[1].id = 0x100;
    msgs[2].id = 0x300;

    uint32_t winner;
    int rc = can_arbitration(msgs, 3, &winner);
    ASSERT_EQ(rc, 0, "Arbitration should succeed");
    ASSERT_EQ(winner, 1, "Lowest ID (0x100) should win");
    PASS();
}

static void test_arbitration_extended_vs_standard(void)
{
    TEST("CAN arbitration: standard beats extended");
    can_message_t msgs[2];
    memset(msgs, 0, sizeof(msgs));
    msgs[0].id = 0x100;
    msgs[0].id_format = CAN_ID_EXTENDED;
    msgs[1].id = 0x100;
    msgs[1].id_format = CAN_ID_STANDARD;

    uint32_t winner;
    can_arbitration(msgs, 2, &winner);
    ASSERT_EQ(winner, 1, "Standard frame should beat extended with same base ID");
    PASS();
}

/* L6: Error counters */
static void test_error_counters_tx_error(void)
{
    TEST("Error counters: transmit error");
    can_node_t node;
    can_node_init(&node, 1, 8000000, 1000000);
    can_update_error_counters(&node, true, CAN_ERR_BIT);
    ASSERT_EQ(node.tec, 8, "TEC should increase by 8 on TX error");
    ASSERT_EQ(node.error_state, CAN_ERROR_ACTIVE, "Should remain error active");
    PASS();
}

static void test_error_counters_bus_off(void)
{
    TEST("Error counters: bus-off after 32+ TX errors");
    can_node_t node;
    can_node_init(&node, 1, 8000000, 1000000);
    /* 32 * 8 = 256 > 255 → bus off */
    for (int i = 0; i < 32; i++) {
        can_update_error_counters(&node, true, CAN_ERR_BIT);
    }
    ASSERT_EQ(node.error_state, CAN_BUS_OFF, "Should enter bus-off state");
    PASS();
}

static void test_error_counters_recovery(void)
{
    TEST("Error counters: recovery from error");
    can_node_t node;
    can_node_init(&node, 1, 8000000, 1000000);
    node.tec = 8;
    can_update_error_counters(&node, true, CAN_ERR_NONE);
    ASSERT_EQ(node.tec, 7, "TEC should decrement on success");
    PASS();
}

/* L5: CANopen Object Dictionary */
static void test_co_od_basic(void)
{
    TEST("CANopen OD: add and read entry");
    co_node_t co;
    co_node_init(&co, 5, 8000000, 500000);
    co_od_add_entry(&co, 0x2000, 0x00, CO_TYPE_UNSIGNED16, 0x1234, false, "Test");
    uint32_t val;
    int rc = co_od_read(&co, 0x2000, 0x00, &val);
    ASSERT_EQ(rc, 0, "Read should succeed");
    ASSERT_EQ(val, 0x1234, "Value mismatch");
    PASS();
}

static void test_co_od_read_only(void)
{
    TEST("CANopen OD: write to read-only entry");
    co_node_t co;
    co_node_init(&co, 5, 8000000, 500000);
    co_od_add_entry(&co, 0x1000, 0x00, CO_TYPE_UNSIGNED32, 0, true, "DeviceType");
    int rc = co_od_write(&co, 0x1000, 0x00, 0xFFFF);
    ASSERT_EQ(rc, (int)CO_SDO_ABORT_READ_ONLY, "Should reject write to read-only");
    PASS();
}

/* L6: NMT boot-up */
static void test_nmt_bootup(void)
{
    TEST("NMT boot-up sequence");
    co_node_t co;
    co_node_init(&co, 10, 8000000, 500000);
    co_nmt_bootup(&co);
    ASSERT_EQ(co.nmt_state, CO_NMT_PRE_OPERATIONAL, "Should be pre-operational after boot");
    PASS();
}

static void test_nmt_commands(void)
{
    TEST("NMT state transitions");
    co_node_t co;
    co_node_init(&co, 10, 8000000, 500000);
    co_nmt_bootup(&co);

    co_nmt_process_command(&co, CO_NMT_CMD_START_REMOTE_NODE, 10);
    ASSERT_EQ(co.nmt_state, CO_NMT_OPERATIONAL, "Should be operational");

    co_nmt_process_command(&co, CO_NMT_CMD_ENTER_PRE_OPERATIONAL, 10);
    ASSERT_EQ(co.nmt_state, CO_NMT_PRE_OPERATIONAL, "Should be pre-op");

    co_nmt_process_command(&co, CO_NMT_CMD_STOP_REMOTE_NODE, 10);
    ASSERT_EQ(co.nmt_state, CO_NMT_STOPPED, "Should be stopped");
    PASS();
}

static void test_heartbeat(void)
{
    TEST("Heartbeat message generation");
    co_node_t co;
    co_node_init(&co, 7, 8000000, 500000);
    co_nmt_bootup(&co);
    co_nmt_process_command(&co, CO_NMT_CMD_START_REMOTE_NODE, 7);

    can_message_t hb;
    co_heartbeat_generate(&co, &hb);
    ASSERT_EQ(hb.id, 0x707, "Heartbeat COB-ID should be 0x700+7");
    ASSERT_EQ(hb.dlc, 1, "Heartbeat DLC should be 1");
    ASSERT_EQ(hb.data[0], 0x05, "Operational state should encode as 0x05");
    PASS();
}

/* L7: CiA 401 profile */
static void test_cia401_profile(void)
{
    TEST("CiA 401 I/O device profile");
    co_node_t co;
    co_node_init(&co, 3, 8000000, 500000);
    co_nmt_bootup(&co);
    co_profile_cia401_io_device(&co, true);

    uint32_t val;
    ASSERT_EQ(co_od_read(&co, 0x6200, 0x00, &val), 0, "Digital output should exist");
    ASSERT_EQ(co_od_read(&co, 0x6401, 0x01, &val), 0, "Analog input should exist");
    ASSERT_EQ(co_od_read(&co, 0x6411, 0x01, &val), 0, "Analog output should exist");
    PASS();
}

/* L7: CiA 402 profile */
static void test_cia402_profile(void)
{
    TEST("CiA 402 drive profile");
    co_node_t co;
    co_node_init(&co, 4, 8000000, 500000);
    co_nmt_bootup(&co);
    co_profile_cia402_drive(&co);

    uint32_t val;
    ASSERT_EQ(co_od_read(&co, 0x6040, 0x00, &val), 0, "Controlword should exist");
    ASSERT_EQ(co_od_read(&co, 0x6041, 0x00, &val), 0, "Statusword should exist");
    ASSERT_EQ(co_od_read(&co, 0x607A, 0x00, &val), 0, "Target position should exist");
    PASS();
}

int main(void)
{
    printf("=== CAN & CANopen Tests ===\n\n");

    test_crc15_basic();
    test_crc15_empty();
    test_bit_stuffing_overhead();
    test_bit_stuffing_six_ones();
    test_bus_length_1mbps();
    test_prop_seg_for_length();
    test_can_throughput();
    test_can_encode_decode();
    test_arbitration_lower_id_wins();
    test_arbitration_extended_vs_standard();
    test_error_counters_tx_error();
    test_error_counters_bus_off();
    test_error_counters_recovery();
    test_co_od_basic();
    test_co_od_read_only();
    test_nmt_bootup();
    test_nmt_commands();
    test_heartbeat();
    test_cia401_profile();
    test_cia402_profile();

    printf("\n=== Results: %d passed, %d failed ===\n", passed, failed);
    return failed > 0 ? 1 : 0;
}
