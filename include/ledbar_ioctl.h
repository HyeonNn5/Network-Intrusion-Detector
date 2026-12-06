/*
 * /dev/ledbar ioctl 명령 정의 (드라이버와 응용 프로그램 공용)
 *
 * 사용 예
 *   uint8_t p = 0x81;  write(fd, &p, 1);   // LED1, LED8만 켜기 (bit0=LED1)
 *   ioctl(fd, LEDBAR_SET_LEVEL, 5);         // 게이지 5칸 (LED1~5)
 *   ioctl(fd, LEDBAR_CLEAR);                // 전부 끄기
 */
#ifndef LEDBAR_IOCTL_H
#define LEDBAR_IOCTL_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#endif

#define LEDBAR_MAGIC     0xC1

#define LEDBAR_CLEAR     _IO(LEDBAR_MAGIC, 0)  /* 전부 끄기 */
#define LEDBAR_SET_LEVEL _IO(LEDBAR_MAGIC, 1)  /* arg 0~8: 왼쪽부터 arg칸 켜기 */

#define LEDBAR_MAX_LEVEL 8

#endif
