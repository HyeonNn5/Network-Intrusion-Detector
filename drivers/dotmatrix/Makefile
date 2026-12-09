KDIR ?= $(HOME)/linux
ARCH ?= arm64
CROSS_COMPILE ?= aarch64-linux-gnu-
PWD := $(CURDIR)

ccflags-y += -I$(src)/../../include

obj-m := dotmatrix.o

all:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) clean
