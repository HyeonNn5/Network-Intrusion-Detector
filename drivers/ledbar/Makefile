KDIR ?= /home/hyeon/linux
PWD := $(CURDIR)

ccflags-y += -I$(src)/../../include

obj-m := ledbar.o

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
