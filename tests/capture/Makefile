CC := $(CROSS_COMPILE)gcc

CFLAGS = -Wall -Wextra -I../../app
LDFLAGS = -static

all: capturetest

capturetest: capturetest.c ../../app/capture.c ../../app/netwatch.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o capturetest capturetest.c ../../app/capture.c

clean:
	rm -f capturetest
