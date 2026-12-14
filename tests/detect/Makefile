CROSS_COMPILE ?= aarch64-linux-gnu-
CC := $(CROSS_COMPILE)gcc

CFLAGS = -Wall -Wextra -I../../app -DNETWATCH_LOG_PATH='"detecttest.log"'
LDFLAGS = -static

all: detecttest

detecttest: detecttest.c ../../app/detect.c ../../app/capture.c ../../app/netwatch.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o detecttest detecttest.c ../../app/detect.c ../../app/capture.c

clean:
	rm -f detecttest detecttest.log
