CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror -g
PROGRAMS = $(patsubst %.c,%,$(wildcard server.c client.c))

.PHONY: all clean test unit-test coverage load-test check
all: $(PROGRAMS)

server: server.c
	$(CC) $(CFLAGS) server.c -o server

client: client.c
	$(CC) $(CFLAGS) client.c -o client

clean:
	rm -f server client

unit-test:
	python3 tests/coverage.py --unit-only

test: coverage

coverage:
	python3 tests/coverage.py

load-test:
	python3 tests/load_test.py

check: coverage load-test
