/*
 * ledbartest.c - /dev/ledbar 단독 테스트
 *
 * 빌드: aarch64-linux-gnu-gcc -static -I../include -o ledbartest ledbartest.c
 *
 * 사용
 *   ./ledbartest 129       비트 패턴 표시 (0~255, 129 = LED1 + LED8)
 *   ./ledbartest level 5   게이지 5칸 (0~8)
 *   ./ledbartest clear     끄기
 *   ./ledbartest walk      LED1 -> LED8 한 칸씩 이동 (배선 순서 확인)
 *   ./ledbartest sweep     게이지 0 -> 8 -> 0 반복 3회
 *   ./ledbartest bad       잘못된 입력 거부 확인 (레벨 9, 모르는 ioctl)
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ledbar_ioctl.h"

#define DEV_PATH "/dev/ledbar"

static void usage(const char *prog)
{
    printf("Usage: %s <0-255> | level <0-8> | clear | walk | sweep | bad\n", prog);
}

static int write_pattern(int fd, uint8_t p)
{
    if (write(fd, &p, 1) < 0) {
        printf("write 0x%02X failed: %s\n", p, strerror(errno));
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    int fd, i, n, ret = 0;

    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }

    fd = open(DEV_PATH, O_WRONLY);
    if (fd < 0) {
        printf("open %s failed: %s\n", DEV_PATH, strerror(errno));
        return 1;
    }

    if (strcmp(argv[1], "clear") == 0) {
        ret = ioctl(fd, LEDBAR_CLEAR);
    } else if (strcmp(argv[1], "level") == 0 && argc == 3) {
        ret = ioctl(fd, LEDBAR_SET_LEVEL, strtoul(argv[2], NULL, 10));
    } else if (strcmp(argv[1], "walk") == 0) {
        for (i = 0; i < 8 && ret == 0; i++) {
            printf("LED%d\n", i + 1);
            ret = write_pattern(fd, 1u << i);
            usleep(500000);
        }
        ioctl(fd, LEDBAR_CLEAR);
    } else if (strcmp(argv[1], "sweep") == 0) {
        for (n = 0; n < 3 && ret == 0; n++) {
            for (i = 0; i <= 16 && ret == 0; i++) {
                /* 0,1,...,8,7,...,0 */
                ret = ioctl(fd, LEDBAR_SET_LEVEL, i <= 8 ? i : 16 - i);
                usleep(100000);
            }
        }
    } else if (strcmp(argv[1], "bad") == 0) {
        /* 둘 다 실패해야 정상 */
        printf("level 9    -> %s\n", ioctl(fd, LEDBAR_SET_LEVEL, 9) < 0 ? strerror(errno) : "accepted (bug)");
        printf("ioctl 0xFF -> %s\n", ioctl(fd, _IO(LEDBAR_MAGIC, 0xFF)) < 0 ? strerror(errno) : "accepted (bug)");
    } else {
        char *end;
        long p = strtol(argv[1], &end, 0);   /* 10진수, 0x 붙이면 16진수 */

        if (*end != '\0' || p < 0 || p > 255) {
            usage(argv[0]);
            close(fd);
            return 1;
        }
        ret = write_pattern(fd, (uint8_t)p);
    }

    if (ret < 0)
        printf("failed: %s\n", strerror(errno));

    close(fd);
    return ret < 0 ? 1 : 0;
}
