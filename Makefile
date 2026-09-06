CC = gcc
CFLAGS = -O2 -Wall -Wextra -std=gnu11
LDFLAGS = -lm

all: t501d t501-capture t501-test t501-emit-test

t501d: src/t501d.c src/config.c src/uinput.c src/device.c src/t501.h src/uinput.h src/device.h
	$(CC) $(CFLAGS) -o $@ src/t501d.c src/config.c src/uinput.c src/device.c $(LDFLAGS)

t501-capture: src/capture.c src/config.c src/device.c src/t501.h
	$(CC) $(CFLAGS) -o $@ src/capture.c src/config.c src/device.c $(LDFLAGS)

t501-test: src/test_parse.c src/config.c
	$(CC) $(CFLAGS) -o $@ src/test_parse.c src/config.c $(LDFLAGS)

t501-emit-test: src/test_emit.c src/config.c src/uinput.c src/t501.h src/uinput.h
	$(CC) $(CFLAGS) -o $@ src/test_emit.c src/config.c src/uinput.c $(LDFLAGS)

clean:
	rm -f t501d t501-capture t501-test t501-emit-test

test: t501-test
	./t501-test

.PHONY: all clean test
