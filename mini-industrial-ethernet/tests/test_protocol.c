#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "../include/ie_protocol.h"

static int passed = 0, total = 0;
#define T(n) do { total++; printf("  %s ... ", n); } while(0)
#define P() do { passed++; printf("PASS\n"); } while(0)
#define F(m) do { printf("FAIL: %s\n", m); } while(0)

static void test_modbus_read_regs(void) {
    T("modbus_read_regs");
    modbus_adu_t adu;
    int r = modbus_build_read_holding_regs(&adu, 1, 0xFF, 100, 10);
    assert(r == 0);
    assert(adu.function_code == MODBUS_FC_READ_HOLDING_REGISTERS);
    assert(adu.mbap.transaction_id == 1);
    assert(adu.mbap.unit_id == 0xFF);
    assert(adu.pdu_data[0] == 0x00); /* Start addr high */
    assert(adu.pdu_data[1] == 0x64); /* Start addr low = 100 */
    assert(adu.pdu_data[2] == 0x00); /* Count high */
    assert(adu.pdu_data[3] == 0x0A); /* Count low = 10 */
    P();
}

static void test_modbus_write_regs(void) {
    T("modbus_write_regs");
    modbus_adu_t adu;
    uint16_t values[] = {0x1234, 0x5678, 0x9ABC};
    int r = modbus_build_write_multiple_regs(&adu, 2, 0x01, 0, values, 3);
    assert(r == 0);
    assert(adu.function_code == MODBUS_FC_WRITE_MULTIPLE_REGISTERS);
    assert(adu.pdu_data_len > 0);
    /* Verify MBAP length = 6 (base) + 3*2 (register data) = 12 */
    assert(adu.mbap.length == 12);
    P();
}

static void test_modbus_exception(void) {
    T("modbus_exception");
    modbus_adu_t adu;
    memset(&adu, 0, sizeof(adu));
    adu.function_code = (modbus_function_code_t)(0x80 | MODBUS_FC_READ_HOLDING_REGISTERS);
    adu.pdu_data[0] = MODBUS_EX_ILLEGAL_DATA_ADDR;
    adu.pdu_data_len = 1;
    modbus_exception_t ex = modbus_check_exception(&adu);
    assert(ex == MODBUS_EX_ILLEGAL_DATA_ADDR);
    P();
}

static void test_modbus_serialize(void) {
    T("modbus_serialize");
    modbus_adu_t adu;
    modbus_build_read_holding_regs(&adu, 100, 0x01, 50, 5);
    uint8_t buf[256];
    int len = modbus_serialize_adu(&adu, buf, sizeof(buf));
    assert(len > 0);
    modbus_adu_t parsed;
    int r = modbus_deserialize_adu(buf, (size_t)len, &parsed);
    assert(r == 0);
    assert(parsed.mbap.transaction_id == 100);
    assert(parsed.function_code == MODBUS_FC_READ_HOLDING_REGISTERS);
    P();
}

static void test_cip_epath(void) {
    T("cip_epath");
    cip_epath_t path = {CIP_CLASS_IDENTITY, 1, 0, 0};
    uint8_t buf[32];
    int len = cip_encode_epath(&path, buf, sizeof(buf));
    assert(len > 0);
    /* Class=1: segment 0x20|1 = 0x21 */
    assert(buf[0] == 0x21);
    /* Instance=1: segment 0x24|1 = 0x25 */
    assert(buf[1] == 0x25);
    P();
}

static void test_cip_forward_open(void) {
    T("cip_forward_open");
    cip_conn_params_t params;
    memset(&params, 0, sizeof(params));
    params.o_to_t_rpi_us = 10000;
    params.t_to_o_rpi_us = 10000;
    params.o_to_t_size = 8;
    params.t_to_o_size = 8;
    params.o_to_t_inst = 100;
    params.t_to_o_inst = 101;
    params.connection_id[0] = 0xAA;
    cip_request_t req;
    int r = cip_build_forward_open(&params, &req);
    assert(r == 0);
    assert(req.request_data_len > 0);
    P();
}

int main(void) {
    printf("=== ie_protocol tests ===\n");
    test_modbus_read_regs();
    test_modbus_write_regs();
    test_modbus_exception();
    test_modbus_serialize();
    test_cip_epath();
    test_cip_forward_open();
    printf("\n%d/%d tests passed\n", passed, total);
    return (passed == total) ? 0 : 1;
}
