CROSS_COMPILE ?= aarch64-linux-gnu-
CC := $(CROSS_COMPILE)gcc

CFLAGS = -Wall -Wextra -I../../app -I../../include
LDFLAGS = -static

all: uitest

uitest: ui_test.c ../../app/ui.c ../../app/ui.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o uitest ui_test.c ../../app/ui.c

clean:
	rm -f uitest
