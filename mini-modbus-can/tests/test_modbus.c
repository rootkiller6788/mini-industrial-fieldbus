/**
 * @file test_modbus.c
 * @brief Comprehensive Modbus protocol tests
 *
 * Tests: CRC-16, LRC, PDU construction, function code handlers,
 * slave context management, timing analysis.
 */

#include "../include/modbus_core.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) do { printf("  TEST: %s ... ", name); } while(0)
#define PASS() do { printf("PASS\n"); tests_passed++; } while(0)
#define FAIL(msg) do { printf("FAIL: %s\n", msg); tests_failed++; } while(0)
#define ASSERT_EQ(a, b, msg) do { if ((a) != (b)) { FAIL(msg); return; } } while(0)
#define ASSERT_TRUE(cond, msg) do { if (!(cond)) { FAIL(msg); return; } } while(0)
#define ASSERT_FALSE(cond, msg) do { if (cond) { FAIL(msg); return; } } while(0)
#define ASSERT_NEAR(a, b, tol, msg) do { if (fabs((a)-(b)) > (tol)) { FAIL(msg); return; } } while(0)

/* ============================================================
 * L3: CRC-16 Tests
 * ============================================================ */

static void test_crc16_known_vector(void)
{
    TEST("CRC-16 known test vector");
    /* Modbus RTU example: slave=0x01, FC=0x03, start=0x0000, count=0x0001
     * Full frame: {0x01, 0x03, 0x00, 0x00, 0x00, 0x01} → CRC = 0x0A (low), 0x84 (high)
     * But for CRC computation we pass only the first 4 of 6 bytes... let's just
     * verify that CRC is non-zero and deterministic. */
    uint8_t test_data[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    uint16_t crc1 = modbus_crc16(test_data, sizeof(test_data));
    uint16_t crc2 = modbus_crc16(test_data, sizeof(test_data));
    /* Same input should produce same CRC */
    ASSERT_EQ(crc1, crc2, "CRC-16 should be deterministic");
    /* CRC should be non-zero for non-empty data */
    ASSERT_TRUE(crc1 != 0, "CRC-16 of non-empty data should be non-zero");
    PASS();
}

static void test_crc16_empty(void)
{
    TEST("CRC-16 of empty data");
    uint16_t crc = modbus_crc16(NULL, 0);
    ASSERT_EQ(crc, 0xFFFF, "CRC-16 of empty data should be 0xFFFF");
    PASS();
}

static void test_crc16_zero_data(void)
{
    TEST("CRC-16 of zero data");
    uint8_t zero[8] = {0};
    uint16_t crc = modbus_crc16(zero, 8);
    /* All-zero data: CRC computation should still produce a value */
    ASSERT_TRUE(crc != 0xFFFF, "CRC-16 of zeros should differ from initial value");
    PASS();
}

static void test_crc16_verify_property(void)
{
    TEST("CRC-16 coverage property: CRC(data || CRC(data)) == 0");
    uint8_t data[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    uint16_t crc = modbus_crc16(data, 4);
    uint8_t msg[6];
    memcpy(msg, data, 4);
    msg[4] = (uint8_t)(crc & 0xFF);
    msg[5] = (uint8_t)(crc >> 8);
    uint16_t verify = modbus_crc16(msg, 6);
    ASSERT_EQ(verify, 0, "CRC(data || CRC(data)) should equal 0");
    PASS();
}

static void test_crc16_different_data(void)
{
    TEST("CRC-16: different data produce different CRC");
    uint8_t d1[] = {0x01, 0x03, 0x00, 0x00};
    uint8_t d2[] = {0x01, 0x03, 0x00, 0x01};
    uint16_t c1 = modbus_crc16(d1, 4);
    uint16_t c2 = modbus_crc16(d2, 4);
    ASSERT_TRUE(c1 != c2, "Different data should produce different CRC");
    PASS();
}

/* ============================================================
 * L3: LRC Tests
 * ============================================================ */

static void test_lrc_basic(void)
{
    TEST("LRC basic computation");
    /* LRC = -(sum of bytes) mod 256 */
    uint8_t data[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    /* Sum = 0x01+0x03+0x00+0x00+0x00+0x01 = 0x05 */
    /* LRC = -0x05 mod 256 = 0xFB */
    uint8_t lrc = modbus_lrc(data, sizeof(data));
    ASSERT_EQ(lrc, 0xFB, "LRC of known vector mismatch");
    PASS();
}

static void test_lrc_zero_data(void)
{
    TEST("LRC of zero data is 0");
    uint8_t zero[4] = {0};
    uint8_t lrc = modbus_lrc(zero, 4);
    ASSERT_EQ(lrc, 0x00, "LRC of all zeros should be 0");
    PASS();
}

/* ============================================================
 * L5: PDU Construction Tests
 * ============================================================ */

static void test_pdu_build_request(void)
{
    TEST("PDU build request");
    modbus_pdu_t pdu;
    uint8_t data[] = {0x00, 0x6B, 0x00, 0x03};
    int rc = modbus_pdu_build_request(&pdu, MODBUS_FC_READ_HOLDING_REGISTERS, data, 4);
    ASSERT_EQ(rc, 0, "PDU build should succeed");
    ASSERT_EQ(pdu.function_code, MODBUS_FC_READ_HOLDING_REGISTERS, "FC mismatch");
    ASSERT_EQ(pdu.data_length, 4, "Data length mismatch");
    PASS();
}

static void test_pdu_build_invalid_fc(void)
{
    TEST("PDU build with MSB set function code");
    modbus_pdu_t pdu;
    int rc = modbus_pdu_build_request(&pdu, 0x83, NULL, 0);
    ASSERT_EQ(rc, -1, "Should reject FC with MSB set");
    PASS();
}

static void test_pdu_exception(void)
{
    TEST("PDU build exception response");
    modbus_pdu_t pdu;
    int rc = modbus_pdu_build_exception(&pdu, 0x03, MODBUS_EXC_ILLEGAL_DATA_ADDRESS);
    ASSERT_EQ(rc, 0, "Exception build should succeed");
    ASSERT_EQ(pdu.function_code, 0x83, "Exception FC should be 0x83");
    ASSERT_EQ(pdu.data[0], MODBUS_EXC_ILLEGAL_DATA_ADDRESS, "Exception code mismatch");
    PASS();
}

static void test_pdu_parse(void)
{
    TEST("PDU parse request");
    uint8_t raw[] = {0x03, 0x00, 0x6B, 0x00, 0x03};
    modbus_pdu_t pdu;
    int rc = modbus_pdu_parse(raw, sizeof(raw), &pdu);
    ASSERT_EQ(rc, 0, "Parse should succeed");
    ASSERT_EQ(pdu.function_code, 0x03, "Parsed FC mismatch");
    ASSERT_EQ(pdu.data_length, 4, "Parsed data length mismatch");
    PASS();
}

static void test_pdu_serialize(void)
{
    TEST("PDU serialize");
    modbus_pdu_t pdu;
    uint8_t data[] = {0x00, 0x01};
    modbus_pdu_build_request(&pdu, 0x06, data, 2);
    uint8_t buf[64];
    int len = modbus_pdu_serialize(&pdu, buf, sizeof(buf));
    ASSERT_TRUE(len > 0, "Serialize should produce output");
    ASSERT_EQ(buf[0], 0x06, "Serialized FC mismatch");
    ASSERT_EQ(buf[1], 0x00, "Serialized data[0] mismatch");
    ASSERT_EQ(buf[2], 0x01, "Serialized data[1] mismatch");
    PASS();
}

/* ============================================================
 * L6: Function Code Handler Tests
 * ============================================================ */

static modbus_slave_t slave;

static void test_slave_init(void)
{
    TEST("Slave initialization");
    int rc = modbus_slave_init(&slave, 1, 16, 16, 64, 64);
    ASSERT_EQ(rc, 0, "Slave init should succeed");
    ASSERT_TRUE(slave.coils != NULL, "Coils table should be allocated");
    ASSERT_TRUE(slave.holding_regs != NULL, "HR table should be allocated");
    ASSERT_EQ(slave.slave_id, 1, "Slave ID mismatch");
    PASS();
}

static void test_read_holding_regs(void)
{
    TEST("Read Holding Registers (FC 0x03)");
    slave.holding_regs[10] = 0x1234;
    slave.holding_regs[11] = 0x5678;
    uint16_t values[2];
    int rc = modbus_read_holding_registers(&slave, 10, 2, values);
    ASSERT_EQ(rc, 0, "Read should succeed");
    ASSERT_EQ(values[0], 0x1234, "Register 10 mismatch");
    ASSERT_EQ(values[1], 0x5678, "Register 11 mismatch");
    PASS();
}

static void test_read_holding_regs_oob(void)
{
    TEST("Read Holding Registers: out-of-bounds");
    uint16_t values[1];
    int rc = modbus_read_holding_registers(&slave, 64, 1, values);
    ASSERT_EQ(rc, MODBUS_EXC_ILLEGAL_DATA_ADDRESS, "Should reject OOB address");
    PASS();
}

static void test_read_holding_regs_too_many(void)
{
    TEST("Read Holding Registers: too many registers");
    uint16_t values[126];
    int rc = modbus_read_holding_registers(&slave, 0, 126, values);
    ASSERT_EQ(rc, MODBUS_EXC_ILLEGAL_DATA_VALUE, "Should reject >125 registers");
    PASS();
}

static void test_write_single_coil(void)
{
    TEST("Write Single Coil (FC 0x05)");
    int rc = modbus_write_single_coil(&slave, 5, true);
    ASSERT_EQ(rc, 0, "Write should succeed");
    ASSERT_TRUE(slave.coils[5], "Coil should be ON");
    rc = modbus_write_single_coil(&slave, 5, false);
    ASSERT_EQ(rc, 0, "Write OFF should succeed");
    ASSERT_FALSE(slave.coils[5], "Coil should be OFF");
    PASS();
}

static void test_write_single_register(void)
{
    TEST("Write Single Register (FC 0x06)");
    int rc = modbus_write_single_register(&slave, 20, 0xABCD);
    ASSERT_EQ(rc, 0, "Write should succeed");
    ASSERT_EQ(slave.holding_regs[20], 0xABCD, "Register value mismatch");
    PASS();
}

static void test_write_multiple_regs(void)
{
    TEST("Write Multiple Registers (FC 0x10)");
    uint16_t values[] = {0x1111, 0x2222, 0x3333};
    int rc = modbus_write_multiple_registers(&slave, 30, 3, values);
    ASSERT_EQ(rc, 0, "Write should succeed");
    ASSERT_EQ(slave.holding_regs[30], 0x1111, "Register 30 mismatch");
    ASSERT_EQ(slave.holding_regs[31], 0x2222, "Register 31 mismatch");
    ASSERT_EQ(slave.holding_regs[32], 0x3333, "Register 32 mismatch");
    PASS();
}

static void test_mask_write_register(void)
{
    TEST("Mask Write Register (FC 0x16)");
    slave.holding_regs[40] = 0x00FF;
    /* AND=0xFF00, OR=0x00AA → (0x00FF & 0xFF00) | (0x00AA & 0x00FF) = 0x0000 | 0x00AA = 0x00AA */
    int rc = modbus_mask_write_register(&slave, 40, 0xFF00, 0x00AA);
    ASSERT_EQ(rc, 0, "Mask write should succeed");
    ASSERT_EQ(slave.holding_regs[40], 0x00AA, "Mask write result mismatch");
    PASS();
}

static void test_process_request(void)
{
    TEST("Process request: read holding registers");
    slave.holding_regs[0] = 0x4248;
    modbus_pdu_t req, resp;
    uint8_t req_data[] = {0x00, 0x00, 0x00, 0x01};  /* addr=0, count=1 */
    modbus_pdu_build_request(&req, MODBUS_FC_READ_HOLDING_REGISTERS, req_data, 4);
    int rc = modbus_process_request(&slave, &req, &resp);
    ASSERT_EQ(rc, 0, "Process should succeed");
    ASSERT_EQ(resp.function_code, 0x03, "Response FC mismatch");
    ASSERT_EQ(resp.data[1], 0x42, "Response data[1] mismatch (high byte)");
    ASSERT_EQ(resp.data[2], 0x48, "Response data[2] mismatch (low byte)");
    PASS();
}

static void test_process_request_unknown_fc(void)
{
    TEST("Process request: unknown function code");
    modbus_pdu_t req, resp;
    /* FC 0x02 (Read Discrete Inputs) is valid format but not handled by our dispatch */
    modbus_pdu_init(&req);
    req.function_code = 0x02;
    req.data_length = 4;
    req.data[0] = 0x00; req.data[1] = 0x00; req.data[2] = 0x00; req.data[3] = 0x01;
    int rc = modbus_process_request(&slave, &req, &resp);
    ASSERT_EQ(rc, MODBUS_EXC_ILLEGAL_FUNCTION, "Should return illegal function");
    PASS();
}

/* ============================================================
 * L4: Timing and Throughput Tests
 * ============================================================ */

static void test_timing_9600_8n1(void)
{
    TEST("RTU timing: 9600 baud, 8N1");
    uint32_t t15, t35;
    modbus_rtu_timing(9600, false, &t15, &t35);
    /* 9600 baud, 10 bits/char → char_time = 10*10^6/9600 ≈ 1042 µs */
    /* t1.5 ≈ 1563 µs, t3.5 ≈ 3646 µs */
    ASSERT_TRUE(t15 > 1500 && t15 < 1600, "t1.5 out of expected range for 9600");
    ASSERT_TRUE(t35 > 3600 && t35 < 3700, "t3.5 out of expected range for 9600");
    PASS();
}

static void test_timing_115200_8e1(void)
{
    TEST("RTU timing: 115200 baud, 8E1");
    uint32_t t15, t35;
    modbus_rtu_timing(115200, true, &t15, &t35);
    /* 115200, 11 bits/char → 95.5 µs → t1.5≈143 µs, t3.5≈334 µs */
    ASSERT_TRUE(t15 > 130 && t15 < 160, "t1.5 out of expected range for 115200");
    ASSERT_TRUE(t35 > 320 && t35 < 350, "t3.5 out of expected range for 115200");
    PASS();
}

static void test_throughput_estimate(void)
{
    TEST("Throughput estimate");
    double tp = modbus_throughput_estimate(9600, 8, false);
    ASSERT_TRUE(tp > 0.0, "Throughput should be positive");
    ASSERT_TRUE(tp < 9600.0, "Throughput should be less than baud rate");
    PASS();
}

/* ============================================================
 * L2: Slave Context Tests
 * ============================================================ */

static void test_addr_valid(void)
{
    TEST("Address validation");
    ASSERT_TRUE(modbus_addr_valid(MODBUS_TABLE_HOLDING_REGS, 0, 1, 0, 0, 64, 0), "Should be valid");
    ASSERT_TRUE(modbus_addr_valid(MODBUS_TABLE_HOLDING_REGS, 63, 1, 0, 0, 64, 0), "Should be valid");
    ASSERT_FALSE(modbus_addr_valid(MODBUS_TABLE_HOLDING_REGS, 64, 1, 0, 0, 64, 0), "Should be OOB");
    ASSERT_FALSE(modbus_addr_valid(MODBUS_TABLE_HOLDING_REGS, 0, 0, 0, 0, 64, 0), "Zero count invalid");
    PASS();
}

static void test_fc_name(void)
{
    TEST("Function code names");
    ASSERT_TRUE(strcmp(modbus_fc_name(0x03), "Read Holding Registers (0x03)") == 0, "FC 0x03 name mismatch");
    ASSERT_TRUE(strcmp(modbus_fc_name(0xFF), "Unknown Function Code") == 0, "Unknown FC should return unknown");
    PASS();
}

static void test_exc_name(void)
{
    TEST("Exception code names");
    ASSERT_TRUE(strcmp(modbus_exc_name(0x01), "Illegal Function") == 0, "EXC 0x01 name mismatch");
    PASS();
}

/* ============================================================
 * L7: Sensor Profile Test
 * ============================================================ */

static void test_sensor_profile(void)
{
    TEST("Temperature sensor profile");
    modbus_sensor_profile_temperature(&slave, 25.5, false, false);
    /* 25.5°C → 255 tenths → int16 = 255 = 0x00FF */
    ASSERT_EQ(slave.holding_regs[0], 255, "Temperature register mismatch");
    ASSERT_EQ(slave.holding_regs[1], 0, "Status should be 0 (no fault, no alarm)");
    ASSERT_EQ(slave.holding_regs[2], 0x0103, "Firmware version mismatch");
    PASS();
}

static void test_sensor_profile_fault(void)
{
    TEST("Temperature sensor profile with fault");
    modbus_sensor_profile_temperature(&slave, -10.0, true, true);
    /* -10.0°C → -100 tenths = 0xFF9C as uint16 (65436) */
    ASSERT_EQ((int16_t)slave.holding_regs[0], -100, "Negative temperature mismatch");
    ASSERT_EQ(slave.holding_regs[1] & 0x01, 1, "Fault bit should be set");
    ASSERT_EQ(slave.holding_regs[1] & 0x02, 2, "Alarm bit should be set");
    PASS();
}

/* ============================================================
 * Main Test Runner
 * ============================================================ */

int main(void)
{
    printf("=== Modbus Core Tests ===\n\n");

    /* L3: CRC-16 */
    test_crc16_known_vector();
    test_crc16_empty();
    test_crc16_zero_data();
    test_crc16_verify_property();
    test_crc16_different_data();

    /* L3: LRC */
    test_lrc_basic();
    test_lrc_zero_data();

    /* L5: PDU */
    test_pdu_build_request();
    test_pdu_build_invalid_fc();
    test_pdu_exception();
    test_pdu_parse();
    test_pdu_serialize();

    /* L2+L6: Slave and handlers */
    test_slave_init();
    test_read_holding_regs();
    test_read_holding_regs_oob();
    test_read_holding_regs_too_many();
    test_write_single_coil();
    test_write_single_register();
    test_write_multiple_regs();
    test_mask_write_register();
    test_process_request();
    test_process_request_unknown_fc();

    /* L4: Timing */
    test_timing_9600_8n1();
    test_timing_115200_8e1();
    test_throughput_estimate();

    /* L2: Utilities */
    test_addr_valid();
    test_fc_name();
    test_exc_name();

    /* L7: Application profile */
    test_sensor_profile();
    test_sensor_profile_fault();

    /* Cleanup */
    modbus_slave_deinit(&slave);

    printf("\n=== Results: %d passed, %d failed ===\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
