CC = gcc
CPPFLAGS = -Iinclude -D_POSIX_C_SOURCE=200809L
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror -g
LDFLAGS =
COMMON = src/common/stream.c src/common/net.c

.PHONY: all clean test unit-test coverage load-test check
all: build/server build/client

build:
	mkdir -p build

build/server: src/server/main.c src/server/app.c src/server/direct.c src/server/audit.c $(COMMON) include/app.h include/stream.h include/net.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) src/server/main.c src/server/app.c src/server/direct.c src/server/audit.c $(COMMON) $(LDFLAGS) -o $@

build/client: src/client/main.c $(COMMON) include/stream.h include/net.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) src/client/main.c $(COMMON) $(LDFLAGS) -o $@

test: coverage

build/test_stream: tests/test_stream.c src/common/stream.c include/stream.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_stream.c src/common/stream.c $(LDFLAGS) -o $@

clean:
	rm -f build/server build/client build/test_stream build/test_net

build/test_net: tests/test_net.c $(COMMON) include/net.h include/stream.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_net.c $(COMMON) $(LDFLAGS) -o $@

unit-test:
	python3 tests/coverage.py --unit-only

coverage:
	python3 tests/coverage.py

load-test:
	python3 tests/load_test.py

check: coverage load-test
