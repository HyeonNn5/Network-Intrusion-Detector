#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "fnd_ioctl.h"

#define DEV_PATH "/dev/fnd"

static void usage(const char *prog)
{
    printf("Usage: %s <0-99> | clear | all | raw <hex> | seg | count | bad\n", prog);
}

static int show_number(int fd, int num)
{
    uint8_t v = (uint8_t)num;

    if (write(fd, &v, 1) < 0) {
        printf("write %d failed: %s\n", num, strerror(errno));
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    int fd, i, ret = 0;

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
        ret = ioctl(fd, FND_CLEAR);
    } else if (strcmp(argv[1], "all") == 0) {
        ret = ioctl(fd, FND_ALL_ON);
    } else if (strcmp(argv[1], "raw") == 0 && argc == 3) {
        ret = ioctl(fd, FND_SET_RAW, strtoul(argv[2], NULL, 16) & 0xFFFF);
    } else if (strcmp(argv[1], "seg") == 0) {

        const char *name = "ABCDEFGP";
        for (i = 0; i < 8; i++) {
            unsigned long s = 1u << i;
            printf("segment %c\n", name[i]);
            ioctl(fd, FND_SET_RAW, (s << 8) | s);
            sleep(1);
        }
        ret = ioctl(fd, FND_CLEAR);
    } else if (strcmp(argv[1], "count") == 0) {
        for (i = 0; i <= 99 && ret == 0; i++) {
            ret = show_number(fd, i);
            usleep(100000);
        }
    } else if (strcmp(argv[1], "bad") == 0) {
        uint8_t v = 100;

        printf("write 100   -> %s\n", write(fd, &v, 1) < 0 ? strerror(errno) : "accepted (bug)");
        printf("ioctl 0xFF  -> %s\n", ioctl(fd, _IO(FND_MAGIC, 0xFF)) < 0 ? strerror(errno) : "accepted (bug)");
    } else {
        char *end;
        long num = strtol(argv[1], &end, 10);

        if (*end != '\0' || num < 0 || num > 99) {
            usage(argv[0]);
            close(fd);
            return 1;
        }
        ret = show_number(fd, (int)num);
    }

    if (ret < 0)
        printf("failed: %s\n", strerror(errno));

    close(fd);
    return ret < 0 ? 1 : 0;
}
