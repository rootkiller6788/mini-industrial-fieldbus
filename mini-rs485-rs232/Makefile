# Makefile for mini-rs485-rs232
# RS-485/RS-232 Industrial Fieldbus Physical Layer Module

CC       = gcc
CFLAGS   = -Wall -Wextra -std=c11 -O2 -g
LDFLAGS  = -lm
INCLUDES = -Iinclude

SRCDIR   = src
TESTDIR  = tests
EXAMDIR  = examples

.PHONY: all test examples clean count

all: test

count:
	@echo "=== Line Count ==="
	@echo -n "include/: "
	@cat include/*.h | wc -l
	@echo -n "src/: "
	@cat src/*.c src/*.lean | wc -l
	@echo -n "TOTAL: "
	@cat include/*.h src/*.c src/*.lean | wc -l

test: test_rs485 test_rs232 test_uart test_fieldbus
	@echo "=== Running Tests ==="
	@./$(TESTDIR)/test_rs485
	@echo ""
	@./$(TESTDIR)/test_rs232
	@echo ""
	@./$(TESTDIR)/test_uart
	@echo ""
	@./$(TESTDIR)/test_fieldbus
	@echo ""
	@echo "=== All Tests Passed ==="

test_rs485: $(TESTDIR)/test_rs485.c $(SRCDIR)/rs485_core.c
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $(TESTDIR)/test_rs485 $(LDFLAGS)

test_rs232: $(TESTDIR)/test_rs232.c $(SRCDIR)/rs232_core.c
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $(TESTDIR)/test_rs232 $(LDFLAGS)

test_uart: $(TESTDIR)/test_uart.c $(SRCDIR)/uart_frame.c
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $(TESTDIR)/test_uart $(LDFLAGS)

test_fieldbus: $(TESTDIR)/test_fieldbus.c $(SRCDIR)/fieldbus_protocol.c
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $(TESTDIR)/test_fieldbus $(LDFLAGS)

examples: example1 example2 example3

example1: $(EXAMDIR)/ex1_rs485_multidrop.c $(SRCDIR)/rs485_core.c
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $(EXAMDIR)/ex1_rs485_multidrop $(LDFLAGS)

example2: $(EXAMDIR)/ex2_rs232_link.c $(SRCDIR)/rs232_core.c
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $(EXAMDIR)/ex2_rs232_link $(LDFLAGS)

example3: $(EXAMDIR)/ex3_modbus_master.c $(SRCDIR)/fieldbus_protocol.c
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $(EXAMDIR)/ex3_modbus_master $(LDFLAGS)

clean:
	rm -f $(TESTDIR)/test_rs485 $(TESTDIR)/test_rs485.exe
	rm -f $(TESTDIR)/test_rs232 $(TESTDIR)/test_rs232.exe
	rm -f $(TESTDIR)/test_uart $(TESTDIR)/test_uart.exe
	rm -f $(TESTDIR)/test_fieldbus $(TESTDIR)/test_fieldbus.exe
	rm -f $(EXAMDIR)/ex1_rs485_multidrop $(EXAMDIR)/ex1_rs485_multidrop.exe
	rm -f $(EXAMDIR)/ex2_rs232_link $(EXAMDIR)/ex2_rs232_link.exe
	rm -f $(EXAMDIR)/ex3_modbus_master $(EXAMDIR)/ex3_modbus_master.exe
