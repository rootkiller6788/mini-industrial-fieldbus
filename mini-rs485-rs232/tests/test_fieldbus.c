#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "../include/fieldbus_protocol.h"

static void test_crc16(void) {
    uint8_t data[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    uint16_t crc = modbus_crc16(data, 6);
    assert(crc == 0x0A84);  /* Verified Modbus test vector: CRC-16 of [01 03 00 00 00 01] */
    printf("PASS: crc16\n");
}

static void test_crc16_empty(void) {
    /* CRC of single zero byte with init 0xFFFF */
    uint8_t data[] = {0x00};
    uint16_t crc = modbus_crc16(data, 1);
    (void)crc; /* Just verify it runs without error */
    printf("PASS: crc16_empty\n");
}

static void test_device_init(void) {
    modbus_device_t dev;
    modbus_device_init(&dev, 5, MODBUS_SLAVE);
    assert(dev.address == 5);
    assert(dev.role == MODBUS_SLAVE);
    assert(dev.baud_rate == 9600);
    assert(dev.state == MODBUS_STATE_IDLE);
    printf("PASS: device_init\n");
}

static void test_memory_map(void) {
    modbus_memory_map_t map;
    modbus_memory_map_init(&map, 100, 100, 200, 200);
    assert(map.coil_count == 100);
    assert(map.holding_register_count == 200);
    assert(map.holding_registers != NULL);

    int rc = modbus_memory_write_register(&map, MODBUS_HOLDING_REGISTER, 0, 0x1234);
    assert(rc == 0);
    uint16_t value;
    rc = modbus_memory_read_register(&map, MODBUS_HOLDING_REGISTER, 0, &value);
    assert(rc == 0);
    assert(value == 0x1234);
    modbus_memory_map_free(&map);
    printf("PASS: memory_map\n");
}

static void test_function_names(void) {
    const char *name = modbus_function_code_name(MODBUS_FC_READ_HOLDING_REGISTERS);
    assert(strstr(name, "Read") != NULL);
    name = modbus_exception_name(MODBUS_EXCEPTION_ILLEGAL_FUNCTION);
    assert(strstr(name, "Illegal") != NULL);
    printf("PASS: function_names\n");
}

static void test_function_classification(void) {
    assert(modbus_function_is_read(MODBUS_FC_READ_COILS));
    assert(modbus_function_is_write(MODBUS_FC_WRITE_SINGLE_REGISTER));
    assert(!modbus_function_is_read(MODBUS_FC_WRITE_SINGLE_COIL));
    assert(!modbus_function_is_write(MODBUS_FC_READ_INPUT_REGISTERS));
    printf("PASS: function_classification\n");
}

static void test_lrc(void) {
    uint8_t data[] = {0x01, 0x03};
    uint8_t lrc = modbus_lrc_compute(data, 2);
    /* LRC = -(0x01 + 0x03) = -0x04 = 0xFC */
    assert(lrc == 0xFC);
    printf("PASS: lrc\n");
}

static void test_interframe_timing(void) {
    uint32_t delay_us;
    int rc = modbus_rtu_interframe_delay_us(9600, &delay_us);
    assert(rc == 0);
    assert(delay_us > 0);
    printf("PASS: interframe_timing\n");
}

int main(void) {
    printf("=== Fieldbus Protocol Tests ===\n");
    test_crc16();
    test_crc16_empty();
    test_device_init();
    test_memory_map();
    test_function_names();
    test_function_classification();
    test_lrc();
    test_interframe_timing();
    printf("All fieldbus protocol tests passed!\n");
    return 0;
}
