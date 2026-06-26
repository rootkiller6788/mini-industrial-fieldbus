#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../include/uart_frame.h"

static void test_parity_even(void) {
    bool parity;
    /* 0x55 = 01010101 has 4 ones (even). Even parity: parity bit = 0 */
    uart_calculate_parity(0x55, 8, PARITY_EVEN, &parity);
    assert(parity == false);
    /* 0x01 = 00000001 has 1 one (odd). Even parity: parity bit = 1 */
    uart_calculate_parity(0x01, 8, PARITY_EVEN, &parity);
    assert(parity == true);
    printf("PASS: parity_even\n");
}

static void test_parity_odd(void) {
    bool parity;
    /* 0x55 has 4 ones (even). Odd parity: parity bit = 1 (to make total odd) */
    uart_calculate_parity(0x55, 8, PARITY_ODD, &parity);
    assert(parity == true);
    /* 0x01 has 1 one (odd). Odd parity: parity bit = 0 (total already odd) */
    uart_calculate_parity(0x01, 8, PARITY_ODD, &parity);
    assert(parity == false);
    printf("PASS: parity_odd\n");
}

static void test_parity_none(void) {
    bool parity;
    uart_calculate_parity(0xFF, 8, PARITY_NONE, &parity);
    assert(parity == false);
    printf("PASS: parity_none\n");
}

static void test_check_parity(void) {
    bool valid;
    /* 0x55 (01010101, 4 ones) with even parity bit=1 => total 5 ones, NOT even */
    uart_check_parity(0x55, 8, true, PARITY_EVEN, &valid);
    assert(!valid);
    /* 0x55 with even parity bit=0 => total 4 ones, even */
    uart_check_parity(0x55, 8, false, PARITY_EVEN, &valid);
    assert(valid);
    printf("PASS: check_parity\n");
}

static void test_build_frame(void) {
    uart_frame_desc_t frame;
    int rc = uart_build_frame(0x41, UART_FORMAT_8N1, &frame);
    assert(rc == 0);
    assert(frame.data == 0x41);
    assert(frame.framing_error == false);
    printf("PASS: build_frame 8N1\n");
}

static void test_frame_format_info(void) {
    uint8_t data_bits;
    bool parity, parity_even;
    uint8_t stop_bits;
    uart_format_info(UART_FORMAT_8N1, &data_bits, &parity, &parity_even, &stop_bits);
    assert(data_bits == 8);
    assert(parity == false);
    assert(stop_bits == 1);
    printf("PASS: format_info\n");
}

static void test_closest_baud(void) {
    uint32_t rate;
    uart_closest_standard_baud(9600, &rate);
    assert(rate == 9600);
    uart_closest_standard_baud(10000, &rate);
    assert(rate == 9600);
    uart_closest_standard_baud(112000, &rate);
    assert(rate == 115200);
    printf("PASS: closest_baud\n");
}

static void test_baud_error(void) {
    double err = uart_baud_rate_error_percent(9600, 9600);
    assert(fabs(err) < 0.01);
    err = uart_baud_rate_error_percent(9600, 19200);
    assert(fabs(err - 100.0) < 0.01);
    printf("PASS: baud_error\n");
}

int main(void) {
    printf("=== UART Frame Tests ===\n");
    test_parity_even();
    test_parity_odd();
    test_parity_none();
    test_check_parity();
    test_build_frame();
    test_frame_format_info();
    test_closest_baud();
    test_baud_error();
    printf("All UART frame tests passed!\n");
    return 0;
}
