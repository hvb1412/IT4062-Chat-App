CC = gcc
CPPFLAGS = -Iinclude -D_POSIX_C_SOURCE=200809L
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror -g
LDFLAGS =
COMMON = src/common/stream.c src/common/net.c

.PHONY: all clean test
all: build/server build/client

build:
	mkdir -p build

build/server: src/server/main.c src/server/app.c src/server/direct.c $(COMMON) include/app.h include/stream.h include/net.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) src/server/main.c src/server/app.c src/server/direct.c $(COMMON) $(LDFLAGS) -o $@

build/client: src/client/main.c $(COMMON) include/stream.h include/net.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) src/client/main.c $(COMMON) $(LDFLAGS) -o $@

test: all build/test_stream
	./build/test_stream
	python3 -m unittest discover -s tests -p "test_*.py" -v

build/test_stream: tests/test_stream.c src/common/stream.c include/stream.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_stream.c src/common/stream.c $(LDFLAGS) -o $@

clean:
	rm -f build/server build/client build/test_stream
