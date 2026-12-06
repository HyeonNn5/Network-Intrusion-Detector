/*
 * /dev/fnd ioctl 명령 정의 (드라이버와 응용 프로그램 공용)
 *
 * 사용 예
 *   uint8_t v = 42;  write(fd, &v, 1);          // "42" 표시 (0~99)
 *   ioctl(fd, FND_CLEAR);                       // 전부 끄기
 *   ioctl(fd, FND_SET_RAW, (FND_SEG_MINUS << 8) | FND_SEG_MINUS);  // "--"
 */
#ifndef FND_IOCTL_H
#define FND_IOCTL_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#endif

#define FND_MAGIC   0xC0

#define FND_CLEAR   _IO(FND_MAGIC, 0)  /* 두 자리 모두 끄기 */
#define FND_ALL_ON  _IO(FND_MAGIC, 1)  /* 모든 세그먼트 켜기 (배선 점검용) */
#define FND_SET_RAW _IO(FND_MAGIC, 2)  /* arg 상위 8비트: 십의 자리, 하위 8비트: 일의 자리 세그먼트 값 */

/* 세그먼트 비트: bit0=A, bit1=B, ... bit6=G, bit7=DP (공통 캐소드, 1이 켜짐) */
#define FND_SEG_BLANK 0x00
#define FND_SEG_MINUS 0x40   /* G만 켜짐: "-" */
#define FND_SEG_DP    0x80

#endif
