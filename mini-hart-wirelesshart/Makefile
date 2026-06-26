CC       = gcc
CFLAGS   = -std=c11 -Wall -Wextra -O2 -g -Iinclude
LDFLAGS  = -lm

LIB_SRCS = src/hart_core.c src/hart_fsk.c src/hart_protocol.c src/wireless_hart.c src/wireless_mesh.c src/hart_security.c
LIB_OBJS = $(LIB_SRCS:.c=.o)
TEST_SRC = tests/test_hart.c
TEST_BIN = tests/test_hart
EX_SRC1 = examples/example_hart_fsk_modem.c
EX_SRC2 = examples/example_wireless_hart_network.c
EX_SRC3 = examples/example_hart_process_monitor.c
EX_BIN1 = examples/example_hart_fsk_modem
EX_BIN2 = examples/example_wireless_hart_network
EX_BIN3 = examples/example_hart_process_monitor

.PHONY: all clean test examples

all: test examples

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

$(TEST_BIN): $(TEST_SRC) $(LIB_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

test: $(TEST_BIN)
	./$(TEST_BIN)

$(EX_BIN1): $(EX_SRC1) $(LIB_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(EX_BIN2): $(EX_SRC2) $(LIB_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(EX_BIN3): $(EX_SRC3) $(LIB_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

examples: $(EX_BIN1) $(EX_BIN2) $(EX_BIN3)

run-example1: $(EX_BIN1)
	./$(EX_BIN1)

run-example2: $(EX_BIN2)
	./$(EX_BIN2)

run-example3: $(EX_BIN3)
	./$(EX_BIN3)

clean:
	rm -f src/*.o
	rm -f $(TEST_BIN) $(TEST_BIN).exe
	rm -f $(EX_BIN1) $(EX_BIN1).exe
	rm -f $(EX_BIN2) $(EX_BIN2).exe
	rm -f $(EX_BIN3) $(EX_BIN3).exe
