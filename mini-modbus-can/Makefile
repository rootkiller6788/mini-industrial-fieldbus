CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -O2 -g
LDFLAGS = -lm

INCDIR = include
SRCDIR = src
TSTDIR = tests
BUILDDIR = build

SRCS = $(SRCDIR)/modbus_core.c $(SRCDIR)/modbus_rtu.c $(SRCDIR)/modbus_tcp.c $(SRCDIR)/can_core.c $(SRCDIR)/canopen.c $(SRCDIR)/modbus_can_gateway.c
OBJS = $(SRCS:$(SRCDIR)/%.c=$(BUILDDIR)/%.o)

.PHONY: all test clean count tests

all: dirs $(OBJS) tests
	@echo "=== Build complete ==="

dirs:
	@mkdir -p $(BUILDDIR)

$(BUILDDIR)/%.o: $(SRCDIR)/%.c
	$(CC) $(CFLAGS) -I$(INCDIR) -c $< -o $@

$(BUILDDIR)/test_modbus: $(TSTDIR)/test_modbus.c $(OBJS)
	$(CC) $(CFLAGS) -I$(INCDIR) $< $(OBJS) -o $@ $(LDFLAGS)

$(BUILDDIR)/test_can: $(TSTDIR)/test_can.c $(OBJS)
	$(CC) $(CFLAGS) -I$(INCDIR) $< $(OBJS) -o $@ $(LDFLAGS)

$(BUILDDIR)/test_gateway: $(TSTDIR)/test_gateway.c $(OBJS)
	$(CC) $(CFLAGS) -I$(INCDIR) $< $(OBJS) -o $@ $(LDFLAGS)

tests: $(BUILDDIR)/test_modbus $(BUILDDIR)/test_can $(BUILDDIR)/test_gateway

test: tests
	@echo "=== Running Tests ==="
	@$(BUILDDIR)/test_modbus
	@echo ""
	@$(BUILDDIR)/test_can
	@echo ""
	@$(BUILDDIR)/test_gateway
	@echo "=== All tests complete ==="

count:
	@echo "include/ + src/ total lines:"
	@cat include/*.h src/*.c src/*.lean | wc -l

clean:
	rm -rf $(BUILDDIR)
