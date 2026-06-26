# Makefile for mini-fieldbus-gateway
# Industrial Fieldbus Protocol Gateway - Multi-Protocol Bridging

CC       = gcc
CFLAGS   = -Wall -Wextra -std=c11 -O2 -g
INCLUDES = -Iinclude
AR       = ar
ARFLAGS  = rcs

SRCDIR   = src
TESTDIR  = tests
EXAMDIR  = examples
BUILDDIR = build

SRCS = $(SRCDIR)/fbg_core.c $(SRCDIR)/fbg_frame.c $(SRCDIR)/fbg_protocol.c        $(SRCDIR)/fbg_gateway.c $(SRCDIR)/fbg_crc.c $(SRCDIR)/fbg_queue.c

OBJS = $(SRCS:$(SRCDIR)/%.c=$(BUILDDIR)/%.o)
LIB  = $(BUILDDIR)/libfbg.a

TEST_SRCS = $(wildcard $(TESTDIR)/test_*.c)
TEST_BINS = $(TEST_SRCS:$(TESTDIR)/%.c=$(BUILDDIR)/%)

EXAMPLE_SRCS = $(wildcard $(EXAMDIR)/example_*.c)
EXAMPLE_BINS = $(EXAMPLE_SRCS:$(EXAMDIR)/%.c=$(BUILDDIR)/%)

.PHONY: all clean test examples

all: $(LIB) test examples

$(BUILDDIR)/%.o: $(SRCDIR)/%.c
	mkdir -p $(BUILDDIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(LIB): $(OBJS)
	$(AR) $(ARFLAGS) $@ $^

test: $(LIB) $(TEST_BINS)
	@echo === Running Tests ===
	@passed=0; failed=0; 	for test in $(TEST_BINS); do 		echo "Running: $$test"; 		if ./$$test; then 			echo "  PASS"; 			passed=$$((passed+1)); 		else 			echo "  FAIL"; 			failed=$$((failed+1)); 		fi; 	done; 	echo "=== Results: $$passed passed, $$failed failed ==="; 	[ $$failed -eq 0 ]

$(BUILDDIR)/test_%: $(TESTDIR)/test_%.c $(LIB)
	mkdir -p $(BUILDDIR)
	$(CC) $(CFLAGS) $(INCLUDES) $< -L$(BUILDDIR) -lfbg -lm -o $@

examples: $(LIB) $(EXAMPLE_BINS)

$(BUILDDIR)/example_%: $(EXAMDIR)/example_%.c $(LIB)
	mkdir -p $(BUILDDIR)
	$(CC) $(CFLAGS) $(INCLUDES) $< -L$(BUILDDIR) -lfbg -lm -o $@

clean:
	rm -rf $(BUILDDIR)

help:
	@echo mini-fieldbus-gateway Makefile
	@echo "  make          Build static library"
	@echo "  make test     Build and run tests"
	@echo "  make examples Build example programs"
	@echo "  make clean    Remove build directory"
