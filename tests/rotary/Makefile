CC := $(CROSS_COMPILE)gcc

CFLAGS = -Wall -I../../include
LDFLAGS = -static

all: rotarytest

rotarytest: rotarytest.c ../../include/rotary_event.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o rotarytest rotarytest.c

clean:
	rm -f rotarytest
