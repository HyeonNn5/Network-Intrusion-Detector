#ifndef FND_IOCTL_H
#define FND_IOCTL_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#endif

#define FND_MAGIC   0xC0

#define FND_CLEAR   _IO(FND_MAGIC, 0)
#define FND_ALL_ON  _IO(FND_MAGIC, 1)
#define FND_SET_RAW _IO(FND_MAGIC, 2)

#define FND_SEG_BLANK 0x00
#define FND_SEG_MINUS 0x40
#define FND_SEG_DP    0x80

#endif
