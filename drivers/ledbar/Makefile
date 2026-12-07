# 사용: make KDIR=<라즈베리파이 커널 소스 경로>
# 예:   make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- KDIR=/home/hyeon/linux
KDIR ?= /home/hyeon/linux
PWD := $(CURDIR)

# 공용 헤더 폴더 (레포의 include/)
ccflags-y += -I$(src)/../../include

obj-m := ledbar.o

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
