#ifndef LEDBAR_IOCTL_H
#define LEDBAR_IOCTL_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#endif

#define LEDBAR_MAGIC     0xC1

#define LEDBAR_CLEAR     _IO(LEDBAR_MAGIC, 0)
#define LEDBAR_SET_LEVEL _IO(LEDBAR_MAGIC, 1)

#define LEDBAR_MAX_LEVEL 8

#endif
