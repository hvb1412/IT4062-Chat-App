CC = gcc
CPPFLAGS = -Iinclude -D_POSIX_C_SOURCE=200809L
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror -g

.PHONY: all test clean
all: build/server build/client

build:
	mkdir -p build

build/server: src/server/main.c src/common/net.c include/net.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) src/server/main.c src/common/net.c -o $@

build/client: src/client/main.c src/common/net.c include/net.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) src/client/main.c src/common/net.c -o $@

test: all
	python3 -m unittest discover -s tests -p 'test_*.py' -v

clean:
	rm -f build/server build/client
