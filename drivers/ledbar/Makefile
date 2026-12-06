# 사용: make KDIR=<라즈베리파이 커널 소스 경로>
# 예:   make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- KDIR=/home/hyeon/linux
KDIR ?= /home/hyeon/linux
PWD := $(CURDIR)

obj-m := ledbar.o

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
