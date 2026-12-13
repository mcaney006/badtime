# badtime — CPU-load MEGALOVANIA instrument (C17, Apple Clang)

CC := /usr/bin/clang
CFLAGS_COMMON := -std=c17 -pedantic-errors -Wall -Wextra -Wconversion \
	-Wshadow -Wstrict-prototypes -Werror -Iinclude
CFLAGS_RELEASE := $(CFLAGS_COMMON) -O3 -DNDEBUG
CFLAGS_DEBUG := $(CFLAGS_COMMON) -O0 -g
CFLAGS_SAN := $(CFLAGS_COMMON) -O1 -g \
	-fsanitize=address,undefined -fno-omit-frame-pointer

LDFLAGS := -lm
LDFLAGS_SAN := -lm -fsanitize=address,undefined

SRC := \
	src/util.c \
	src/clock_virt.c \
	src/darwin.c \
	src/work.c \
	src/score.c \
	src/scheduler.c \
	src/analyze.c \
	src/cmd_probe.c \
	src/cmd_play.c \
	src/cmd_scan.c \
	src/cmd_analyze.c \
	src/main.c

OBJ := $(SRC:src/%.c=build/%.o)
OBJ_SAN := $(SRC:src/%.c=build/san_%.o)

TEST_SRC := tests/test_main.c tests/test_scheduler.c tests/test_analyze.c
LIB_SRC := \
	src/util.c \
	src/clock_virt.c \
	src/darwin.c \
	src/work.c \
	src/score.c \
	src/scheduler.c \
	src/analyze.c

.PHONY: all clean test sanitize disasm check-imports

all: badtime

badtime: $(OBJ)
	$(CC) $(CFLAGS_RELEASE) -o $@ $(OBJ) $(LDFLAGS)

build/%.o: src/%.c | build
	$(CC) $(CFLAGS_RELEASE) -c -o $@ $<

build:
	mkdir -p build

build/test_badtime: $(TEST_SRC) $(LIB_SRC) | build
	$(CC) $(CFLAGS_DEBUG) -o $@ $(TEST_SRC) $(LIB_SRC) $(LDFLAGS)

test: build/test_badtime
	./build/test_badtime

build/san_%.o: src/%.c | build
	$(CC) $(CFLAGS_SAN) -c -o $@ $<

build/badtime_san: $(OBJ_SAN)
	$(CC) $(CFLAGS_SAN) -o $@ $(OBJ_SAN) $(LDFLAGS_SAN)

build/test_san: $(TEST_SRC) $(LIB_SRC) | build
	$(CC) $(CFLAGS_SAN) -o $@ $(TEST_SRC) $(LIB_SRC) $(LDFLAGS_SAN)

sanitize: build/test_san build/badtime_san
	./build/test_san

check-imports: badtime
	@echo "== LC_LOAD_DYLIB / undefined symbols =="
	nm -u badtime | head -40
	@echo "== workload disassembly (bt_work_chain) =="
	otool -tV badtime | awk '/_bt_work_chain:/{p=1} p&&/ret/{print; exit} p{print}' | head -80

disasm: check-imports

clean:
	rm -rf build badtime
