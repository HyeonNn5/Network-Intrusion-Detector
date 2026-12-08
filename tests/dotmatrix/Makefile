CROSS_COMPILE ?= aarch64-linux-gnu-
CC := $(CROSS_COMPILE)gcc

CFLAGS = -Wall -I../../include
LDFLAGS = -static

all: dotmatrixtest

dotmatrixtest: dotmatrixtest.c ../../include/dotmatrix_ioctl.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o dotmatrixtest dotmatrixtest.c

clean:
	rm -f dotmatrixtest
