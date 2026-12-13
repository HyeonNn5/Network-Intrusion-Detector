CC := $(CROSS_COMPILE)gcc

CFLAGS = -Wall -I../../include
LDFLAGS = -static

all: buzzertest

buzzertest: buzzertest.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o buzzertest buzzertest.c

clean:
	rm -f buzzertest
