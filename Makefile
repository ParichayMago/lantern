CFLAGS ?= -std=c99 -Wall -Wextra -pedantic -O2

lantern: lantern.c
	$(CC) $(CFLAGS) -o $@ lantern.c

test: lantern
	sh tests/run.sh

clean:
	rm -f lantern

.PHONY: test clean
