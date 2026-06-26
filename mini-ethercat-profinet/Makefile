CC := gcc
CFLAGS := -Wall -Wextra -std=c11 -O2 -I./include
LDFLAGS := -lm

CORE_SRC := src/ethercat_core.c
PN_SRC := src/profinet_core.c
TIMING_SRC := src/fieldbus_timing.c
SM_SRC := src/fieldbus_state_machines.c
TOPO_SRC := src/fieldbus_topology.c
SAFETY_SRC := src/fieldbus_safety.c
ALL_SRC := $(CORE_SRC) $(PN_SRC) $(TIMING_SRC) $(SM_SRC) $(TOPO_SRC) $(SAFETY_SRC)
ALL_OBJ := $(ALL_SRC:.c=.o)

TEST_SRC := tests/test_ethercat_profinet.c
TEST_BIN := test_ethercat_profinet

EX1_SRC := examples/example_ethercat_slave_scan.c
EX2_SRC := examples/example_profinet_cycle.c
EX3_SRC := examples/example_topology_discovery.c
EX1_BIN := example_ethercat_slave_scan
EX2_BIN := example_profinet_cycle
EX3_BIN := example_topology_discovery

.PHONY: all test examples clean

all: $(ALL_OBJ) $(TEST_BIN)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

$(TEST_BIN): $(ALL_OBJ) $(TEST_SRC)
	$(CC) $(CFLAGS) $(TEST_SRC) $(ALL_OBJ) -o $(TEST_BIN) $(LDFLAGS)

examples: $(EX1_BIN) $(EX2_BIN) $(EX3_BIN)

$(EX1_BIN): $(ALL_OBJ) $(EX1_SRC)
	$(CC) $(CFLAGS) $(EX1_SRC) $(ALL_OBJ) -o $(EX1_BIN) $(LDFLAGS)

$(EX2_BIN): $(ALL_OBJ) $(EX2_SRC)
	$(CC) $(CFLAGS) $(EX2_SRC) $(ALL_OBJ) -o $(EX2_BIN) $(LDFLAGS)

$(EX3_BIN): $(ALL_OBJ) $(EX3_SRC)
	$(CC) $(CFLAGS) $(EX3_SRC) $(ALL_OBJ) -o $(EX3_BIN) $(LDFLAGS)

test: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -f $(ALL_OBJ) $(TEST_BIN) $(EX1_BIN) $(EX2_BIN) $(EX3_BIN) src/*.o
