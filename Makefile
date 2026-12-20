# Musical Chairs - CS311 Operating Systems project
CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -O2 -g -Iinclude
LDFLAGS = -pthread
SRC     = $(wildcard src/*.c)
OBJ     = $(SRC:src/%.c=build/%.o)
BIN     = musical_chairs

.PHONY: all web play race compare test strace clean

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

build/%.o: src/%.c $(wildcard include/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -pthread -c $< -o $@

web: $(BIN)          # the game in a browser
	./$(BIN) --web

play: $(BIN)         # the game in the terminal, with locks
	./$(BIN) -n 5 -m safe

race: $(BIN)         # the game in the terminal, without locks
	./$(BIN) -n 5 -m race

compare: $(BIN)      # 100 fast games in each mode
	./$(BIN) --compare 100

test: $(BIN)
	bash tests/run_tests.sh

strace: $(BIN)       # count the system calls (sudo apt install strace)
	strace -f -c ./$(BIN) -n 5 --speed 0.1

clean:
	rm -rf build $(BIN) build-tsan
