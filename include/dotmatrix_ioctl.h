#ifndef DOTMATRIX_IOCTL_H
#define DOTMATRIX_IOCTL_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#endif

#define DOTMATRIX_MAGIC    0xC2

#define DOTMATRIX_CLEAR    _IO(DOTMATRIX_MAGIC, 0)
#define DOTMATRIX_ALL_ON   _IO(DOTMATRIX_MAGIC, 1)
#define DOTMATRIX_WARNING  _IO(DOTMATRIX_MAGIC, 2)
#define DOTMATRIX_PUSH_BAR _IO(DOTMATRIX_MAGIC, 3)

#define DOTMATRIX_ROWS      8
#define DOTMATRIX_MAX_LEVEL 8

#endif
