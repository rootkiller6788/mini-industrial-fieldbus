# Makefile — mini-tsn-network
# IEEE 802.1 Time-Sensitive Networking (TSN) Module

CC       = gcc
CFLAGS   = -Wall -Wextra -O2 -std=c11 -Iinclude
LDFLAGS  = -lm
AR       = ar
ARFLAGS  = rcs

SRC_DIR  = src
INC_DIR  = include
TST_DIR  = tests
EXM_DIR  = examples
BLD_DIR  = build

SRC_C    = $(wildcard $(SRC_DIR)/*.c)
SRC_O    = $(patsubst $(SRC_DIR)/%.c,$(BLD_DIR)/%.o,$(SRC_C))
LIB      = $(BLD_DIR)/libtsn.a

TST_C    = $(wildcard $(TST_DIR)/*.c)
TST_BIN  = $(patsubst $(TST_DIR)/%.c,$(BLD_DIR)/%,$(TST_C))

EXM_C    = $(wildcard $(EXM_DIR)/*.c)
EXM_BIN  = $(patsubst $(EXM_DIR)/%.c,$(BLD_DIR)/%,$(EXM_C))

.PHONY: all clean test

all: $(LIB) $(TST_BIN) $(EXM_BIN)
	@echo "=== mini-tsn-network build complete ==="

$(LIB): $(SRC_O)
	@mkdir -p $(BLD_DIR)
	$(AR) $(ARFLAGS) $@ $^

$(BLD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(BLD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BLD_DIR)/test_%: $(TST_DIR)/test_%.c $(LIB)
	@mkdir -p $(BLD_DIR)
	$(CC) $(CFLAGS) $< -L$(BLD_DIR) -ltsn $(LDFLAGS) -o $@

$(BLD_DIR)/demo_%: $(EXM_DIR)/demo_%.c $(LIB)
	@mkdir -p $(BLD_DIR)
	$(CC) $(CFLAGS) $< -L$(BLD_DIR) -ltsn $(LDFLAGS) -o $@

test: $(TST_BIN)
	@echo "=== Running TSN Tests ==="
	@failed=0; \
	for t in $(TST_BIN); do \
		echo "--- $$(basename $$t) ---"; \
		./$$t || failed=1; \
		echo ""; \
	done; \
	if [ $$failed -eq 0 ]; then \
		echo "=== All tests passed ==="; \
	else \
		echo "=== Some tests FAILED ==="; \
		exit 1; \
	fi

clean:
	rm -rf $(BLD_DIR)

lines:
	@echo "include/ files:"
	@wc -l $(INC_DIR)/*.h
	@echo ""
	@echo "src/ files:"
	@wc -l $(SRC_DIR)/*.c
	@echo ""
	@echo "Total include/ + src/:"
	@cat $(INC_DIR)/*.h $(SRC_DIR)/*.c | wc -l
