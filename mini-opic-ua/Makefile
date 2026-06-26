# mini-opic-ua Makefile — OPC UA Industrial Fieldbus Library
# Per SKILL.md: make test must pass all assertions

CC       = gcc
CFLAGS   = -Wall -Wextra -pedantic -std=c11 -O2 -g
INCLUDES = -Iinclude
LDFLAGS  = -lm

SRCDIR   = src
INCDIR   = include
TSTDIR   = tests
EXDIR    = examples
BINDIR   = build
LIBNAME  = libopicua.a

SRCS     = $(wildcard $(SRCDIR)/*.c)
OBJS     = $(SRCS:$(SRCDIR)/%.c=$(BINDIR)/%.o)
TESTSRCS = $(wildcard $(TSTDIR)/*.c)
TESTBINS = $(TESTSRCS:$(TSTDIR)/%.c=$(BINDIR)/test_%)
EXSRCS   = $(wildcard $(EXDIR)/*.c)
EXBINS   = $(EXSRCS:$(EXDIR)/%.c=$(BINDIR)/example_%)

.PHONY: all clean test examples run-tests run-examples lines

all: $(BINDIR)/$(LIBNAME) examples

# --- Library ---
$(BINDIR)/%.o: $(SRCDIR)/%.c | $(BINDIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(BINDIR)/$(LIBNAME): $(OBJS)
	ar rcs $@ $^

# --- Tests ---
$(BINDIR)/test_%: $(TSTDIR)/%.c $(BINDIR)/$(LIBNAME) | $(BINDIR)
	$(CC) $(CFLAGS) $(INCLUDES) $< -L$(BINDIR) -lopicua $(LDFLAGS) -o $@

# --- Examples ---
$(BINDIR)/example_%: $(EXDIR)/%.c $(BINDIR)/$(LIBNAME) | $(BINDIR)
	$(CC) $(CFLAGS) $(INCLUDES) $< -L$(BINDIR) -lopicua $(LDFLAGS) -o $@

# --- Directory ---
$(BINDIR):
	mkdir -p $(BINDIR)

# --- Run ---
test: $(TESTBINS)
	@echo "=== Running all tests ==="
	@passed=0; failed=0; \
	for t in $(TESTBINS); do \
		echo "--- $$(basename $$t) ---"; \
		if $$t; then passed=$$((passed+1)); echo "PASS"; \
		else failed=$$((failed+1)); echo "FAIL"; fi; \
	done; \
	echo "=== $$((passed+failed)) tests: $$passed passed, $$failed failed ==="; \
	[ $$failed -eq 0 ]

examples: $(EXBINS)

run-examples: examples
	@for e in $(EXBINS); do echo "=== $$(basename $$e) ==="; $$e; echo; done

lines:
	@echo "include/ lines: $$(cat $(INCDIR)/*.h 2>/dev/null | wc -l)"
	@echo "src/ lines:     $$(cat $(SRCDIR)/*.c 2>/dev/null | wc -l)"
	@echo "total (inc+src): $$(cat $(INCDIR)/*.h $(SRCDIR)/*.c 2>/dev/null | wc -l)"
	@echo "tests lines:   $$(cat $(TSTDIR)/*.c 2>/dev/null | wc -l)"
	@echo "examples lines:$$(cat $(EXDIR)/*.c 2>/dev/null | wc -l)"

clean:
	rm -rf $(BINDIR)

# Shortcut
.PHONY: info
info: lines
