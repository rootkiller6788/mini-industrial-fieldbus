#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../include/rs232_core.h"

static void test_voltage_decode(void) {
    bool logic;
    int rc = rs232_decode_voltage_to_logic(-12.0, &logic);
    assert(rc == 0 && logic == true);
    rc = rs232_decode_voltage_to_logic(12.0, &logic);
    assert(rc == 0 && logic == false);
    rc = rs232_decode_voltage_to_logic(0.0, &logic);
    assert(rc == -1);
    printf("PASS: voltage_decode\n");
}

static void test_signal_classify(void) {
    assert(rs232_classify_signal(-12.0) == RS232_DEASSERTED);
    assert(rs232_classify_signal(12.0) == RS232_ASSERTED);
    assert(rs232_classify_signal(0.0) == RS232_UNKNOWN);
    printf("PASS: signal_classify\n");
}

static void test_logic_to_voltage(void) {
    double v = rs232_logic_to_voltage_mark(true, RS232_VARIANT_STANDARD);
    assert(fabs(v - (-12.0)) < 0.1);
    v = rs232_logic_to_voltage_space(false, RS232_VARIANT_STANDARD);
    assert(fabs(v - 12.0) < 0.1);
    printf("PASS: logic_to_voltage\n");
}

static void test_cable_max_rate(void) {
    rs232_cable_model_t cable;
    rs232_cable_model_default(&cable, 10.0);
    double max_rate;
    rs232_calculate_max_rate(&cable, RS232_VARIANT_STANDARD, &max_rate);
    assert(max_rate > 0.0);
    printf("PASS: max_rate\n");
}

static void test_framing(void) {
    rs232_framing_t f = {8, 1, false, false, false, false, 9600};
    assert(rs232_framing_validate(&f) == 0);
    assert(rs232_framing_bits_per_byte(&f) == 10);
    double t = rs232_framing_byte_time_ms(&f);
    assert(t > 0.0);
    double eff = rs232_framing_efficiency(&f);
    assert(fabs(eff - 0.8) < 0.01);
    printf("PASS: framing\n");
}

int main(void) {
    printf("=== RS-232 Core Tests ===\n");
    test_voltage_decode();
    test_signal_classify();
    test_logic_to_voltage();
    test_cable_max_rate();
    test_framing();
    printf("All RS-232 tests passed!\n");
    return 0;
}
