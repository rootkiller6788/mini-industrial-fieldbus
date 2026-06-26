#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../include/rs485_core.h"

#define EPSILON 1e-6

static void test_bus_init_destroy(void) {
    rs485_bus_t bus;
    int rc = rs485_bus_init(&bus, 100.0, 32);
    assert(rc == 0);
    assert(bus.active_node_count == 0);
    assert(fabs(bus.length_m - 100.0) < EPSILON);
    rs485_bus_destroy(&bus);
    printf("PASS: bus_init_destroy\n");
}

static void test_node_add_remove(void) {
    rs485_bus_t bus;
    rs485_bus_init(&bus, 50.0, 10);
    rs485_node_t node;
    rs485_node_init_default(&node, 1);
    int idx = rs485_bus_add_node(&bus, &node);
    assert(idx == 0);
    assert(bus.active_node_count == 1);
    double ul = rs485_bus_total_unit_load(&bus);
    assert(fabs(ul - 1.0) < EPSILON);
    rs485_bus_remove_node(&bus, 0);
    assert(bus.active_node_count == 0);
    rs485_bus_destroy(&bus);
    printf("PASS: node_add_remove\n");
}

static void test_bus_state_decoding(void) {
    assert(rs485_decode_bus_state(0.0) == RS485_BUS_IDLE);
    assert(rs485_decode_bus_state(-300.0) == RS485_BUS_MARK);
    assert(rs485_decode_bus_state(300.0) == RS485_BUS_SPACE);
    printf("PASS: bus_state_decoding\n");
}

static void test_failsafe(void) {
    double r_pullup, r_pulldown;
    int rc = rs485_calculate_failsafe(5.0, 120.0, 200.0, &r_pullup, &r_pulldown);
    assert(rc == 0);
    assert(r_pullup > 0.0);
    printf("PASS: failsafe_calculation\n");
}

static void test_termination_power(void) {
    double power = rs485_termination_power(5.0, 120.0);
    assert(fabs(power - 0.208333) < 0.01);
    printf("PASS: termination_power\n");
}

static void test_speed_distance_table(void) {
    rs485_speed_distance_t table[12];
    int n = rs485_generate_speed_distance_table(table);
    assert(n > 0 && n <= 12);
    printf("PASS: speed_distance_table\n");
}

static void test_reflection(void) {
    rs485_bus_t bus;
    rs485_bus_init(&bus, 100.0, 1);
    bus.termination_resistor_ohm = 120.0;
    rs485_reflection_t ref;
    rs485_compute_reflection(&bus, &ref);
    assert(ref.impedance_matched);
    rs485_bus_destroy(&bus);
    printf("PASS: reflection\n");
}

int main(void) {
    printf("=== RS-485 Core Tests ===\n");
    test_bus_init_destroy();
    test_node_add_remove();
    test_bus_state_decoding();
    test_failsafe();
    test_termination_power();
    test_speed_distance_table();
    test_reflection();
    printf("All RS-485 core tests passed!\n");
    return 0;
}
