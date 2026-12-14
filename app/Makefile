CROSS_COMPILE ?= aarch64-linux-gnu-
CC := $(CROSS_COMPILE)gcc

CFLAGS = -Wall -Wextra -I../include
LDFLAGS = -static

SRCS = main.c capture.c detect.c ui.c
HDRS = netwatch.h ui.h $(wildcard ../include/*.h)

all: netwatch

netwatch: $(SRCS) $(HDRS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o netwatch $(SRCS)

clean:
	rm -f netwatch
