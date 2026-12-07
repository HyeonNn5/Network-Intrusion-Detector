# 사용: make CROSS_COMPILE=aarch64-linux-gnu-
CC := $(CROSS_COMPILE)gcc

CFLAGS = -Wall -I../../include
LDFLAGS = -static

all: ledbartest

ledbartest: ledbartest.c ../../include/ledbar_ioctl.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o ledbartest ledbartest.c

clean:
	rm -f ledbartest
