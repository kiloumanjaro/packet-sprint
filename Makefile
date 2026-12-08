CC     ?= cc
CFLAGS ?= -std=gnu11 -Wall -Wextra -g -O1
COMMON  = $(wildcard src/common/*.c)
HEADERS = $(wildcard src/*/*.h)
# Short limits, so the timeout and race tests take seconds.
FAST    = -DJOIN_LIMIT_MS=500 -DPING_MS=200 -DDEAD_MS=1000 \
          -DCOUNTDOWN_MS=500 -DRACE_LIMIT_MS=1000 -DRESULTS_MS=500

.PHONY: all test debug todo clean

all: build/server build/client

build/server: $(wildcard src/server/*.c) $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^)

build/client: $(wildcard src/client/*.c) $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^)

build/server_fast: $(wildcard src/server/*.c) $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(FAST) -Isrc -o $@ $(filter %.c,$^)

build/client_fast: $(wildcard src/client/*.c) $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(FAST) -Isrc -o $@ $(filter %.c,$^)

build/test_common: tests/test_common.c $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^)

build/test_race: tests/test_race.c src/server/race.c $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^)

build/test_sentences: tests/test_sentences.c src/server/sentences.c $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^)

build/test_standings: tests/test_standings.c src/client/standings.c src/common/protocol.c $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^)

test: all build/server_fast build/client_fast build/test_common build/test_race build/test_sentences build/test_standings
	./build/test_common
	./build/test_race
	./build/test_sentences
	./build/test_standings
	python3 tests/smoke.py

# Rebuild everything with memory and undefined-behaviour checking, then test.
debug: clean
	$(MAKE) test CFLAGS="$(CFLAGS) -fsanitize=address,undefined"

todo:
	@grep -rn "TODO(M" src

clean:
	rm -rf build
