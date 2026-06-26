CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -Iinclude -O2
LDFLAGS = -lm
SRC = $(wildcard src/*.c)
OBJ = $(SRC:.c=.o)
TEST_SRC = $(wildcard tests/*.c)
TEST_BIN = $(TEST_SRC:.c=.exe)
EXAMPLE_SRC = $(wildcard examples/*.c)
EXAMPLE_BIN = $(EXAMPLE_SRC:.c=.exe)
DEMO_SRC = $(wildcard demos/*.c)
DEMO_BIN = $(DEMO_SRC:.c=.exe)
BENCH_SRC = $(wildcard benches/*.c)
BENCH_BIN = $(BENCH_SRC:.c=.exe)

.PHONY: all clean test examples demos bench lines

all: $(OBJ)
	@echo "Industrial Ethernet library built."
	@echo "include/ + src/ lines:"
	@find include src -name "*.h" -o -name "*.c" | xargs cat | wc -l

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

tests: $(TEST_BIN)
	@echo "Running tests..."
	@for t in $(TEST_BIN); do ./$$t || exit 1; done

examples: $(EXAMPLE_BIN)
	@echo "Running examples..."
	@for e in $(EXAMPLE_BIN); do ./$$e; done

demos: $(DEMO_BIN)
	@for d in $(DEMO_BIN); do ./$$d; done

bench: $(BENCH_BIN)
	@for b in $(BENCH_BIN); do ./$$b; done

tests/%.exe: tests/%.c $(OBJ)
	$(CC) $(CFLAGS) $< $(OBJ) -o $@ $(LDFLAGS)

examples/%.exe: examples/%.c $(OBJ)
	$(CC) $(CFLAGS) $< $(OBJ) -o $@ $(LDFLAGS)

demos/%.exe: demos/%.c $(OBJ)
	$(CC) $(CFLAGS) $< $(OBJ) -o $@ $(LDFLAGS)

benches/%.exe: benches/%.c $(OBJ)
	$(CC) $(CFLAGS) $< $(OBJ) -o $@ $(LDFLAGS)

lines:
	@echo "=== Line counts ==="
	@echo "include/headers:"
	@wc -l include/*.h
	@echo "src/implementations:"
	@wc -l src/*.c
	@echo "src/formal:"
	@wc -l src/*.lean
	@echo "---"
	@printf "include/ + src/ total: "
	@find include src -name "*.h" -o -name "*.c" | xargs cat | wc -l

clean:
	rm -f $(OBJ) $(TEST_BIN) $(EXAMPLE_BIN) $(DEMO_BIN) $(BENCH_BIN)
