CC     ?= cc
CFLAGS ?= -std=gnu11 -Wall -Wextra -g -O1
COMMON  = $(wildcard src/common/*.c)
HEADERS = $(wildcard src/*/*.h)

.PHONY: all test debug todo clean

all: build/server build/client

build/server: $(wildcard src/server/*.c) $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^)

build/client: $(wildcard src/client/*.c) $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^)

build/test_common: tests/test_common.c $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -o $@ $(filter %.c,$^)

test: all build/test_common
	./build/test_common
	python3 tests/smoke.py

# Rebuild everything with memory and undefined-behaviour checking, then test.
debug: clean
	$(MAKE) test CFLAGS="$(CFLAGS) -fsanitize=address,undefined"

todo:
	@grep -rn "TODO(M" src

clean:
	rm -rf build
