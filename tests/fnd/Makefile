# 사용: make CROSS_COMPILE=aarch64-linux-gnu-
CC := $(CROSS_COMPILE)gcc

CFLAGS = -Wall -I../../include
LDFLAGS = -static

all: fndtest

fndtest: fndtest.c ../../include/fnd_ioctl.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o fndtest fndtest.c

clean:
	rm -f fndtest
