#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "dotmatrix_ioctl.h"

#define DEVICE_PATH "/dev/dotmatrix"
#define STEP_US     300000

static void usage(const char *name)
{
    printf("usage: %s <command>\n", name);
    printf("  dot | row | col | all | f | warn | graph | clear | bad\n");
}

static int show(int fd, const uint8_t *frame)
{
    if (write(fd, frame, DOTMATRIX_ROWS) != DOTMATRIX_ROWS) {
        perror("write");
        return -1;
    }
    return 0;
}

static int command(int fd, unsigned long cmd, unsigned long arg)
{
    if (ioctl(fd, cmd, arg) < 0) {
        perror("ioctl");
        return -1;
    }
    return 0;
}

static int test_dot(int fd)
{
    uint8_t frame[DOTMATRIX_ROWS] = { 0x01 };

    return show(fd, frame);
}

static int test_row(int fd)
{
    int row;

    for (row = 0; row < DOTMATRIX_ROWS; row++) {
        uint8_t frame[DOTMATRIX_ROWS] = { 0 };

        frame[row] = 0xFF;
        printf("R%d\n", row + 1);
        if (show(fd, frame))
            return -1;
        usleep(STEP_US * 2);
    }
    return command(fd, DOTMATRIX_CLEAR, 0);
}

static int test_col(int fd)
{
    int col;

    for (col = 0; col < 8; col++) {
        uint8_t frame[DOTMATRIX_ROWS];

        memset(frame, 1 << col, sizeof(frame));
        printf("C%d\n", col + 1);
        if (show(fd, frame))
            return -1;
        usleep(STEP_US * 2);
    }
    return command(fd, DOTMATRIX_CLEAR, 0);
}

static int test_f(int fd)
{
    const uint8_t frame[DOTMATRIX_ROWS] = {
        0x7E, 0x02, 0x02, 0x3E, 0x02, 0x02, 0x02, 0x02
    };

    return show(fd, frame);
}

static int test_graph(int fd)
{
    int i;

    if (command(fd, DOTMATRIX_CLEAR, 0))
        return -1;

    for (i = 0; i <= 32; i++) {
        int phase = i % 16;
        int level = phase <= 8 ? phase : 16 - phase;

        if (command(fd, DOTMATRIX_PUSH_BAR, level))
            return -1;
        usleep(STEP_US);
    }
    return 0;
}

static int expect_error(const char *label, int ret, int expected)
{
    if (ret < 0 && errno == expected) {
        printf("PASS %s: %s\n", label, strerror(errno));
        return 0;
    }
    printf("FAIL %s\n", label);
    return -1;
}

static int test_bad(int fd)
{
    uint8_t frame[DOTMATRIX_ROWS] = { 0 };
    int failed = 0;

    failed |= expect_error("write 1 byte", write(fd, frame, 1), EINVAL);
    failed |= expect_error("bar level 9",
                           ioctl(fd, DOTMATRIX_PUSH_BAR, 9), EINVAL);
    failed |= expect_error("unknown ioctl",
                           ioctl(fd, _IO(DOTMATRIX_MAGIC, 99)), ENOTTY);
    return failed;
}

int main(int argc, char *argv[])
{
    const char *cmd;
    int fd, ret;

    if (argc != 2) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }
    cmd = argv[1];

    fd = open(DEVICE_PATH, O_WRONLY);
    if (fd < 0) {
        perror(DEVICE_PATH);
        return EXIT_FAILURE;
    }

    if (!strcmp(cmd, "dot")) {
        ret = test_dot(fd);
    } else if (!strcmp(cmd, "row")) {
        ret = test_row(fd);
    } else if (!strcmp(cmd, "col")) {
        ret = test_col(fd);
    } else if (!strcmp(cmd, "all")) {
        ret = command(fd, DOTMATRIX_ALL_ON, 0);
    } else if (!strcmp(cmd, "f")) {
        ret = test_f(fd);
    } else if (!strcmp(cmd, "warn")) {
        ret = command(fd, DOTMATRIX_WARNING, 0);
    } else if (!strcmp(cmd, "graph")) {
        ret = test_graph(fd);
    } else if (!strcmp(cmd, "clear")) {
        ret = command(fd, DOTMATRIX_CLEAR, 0);
    } else if (!strcmp(cmd, "bad")) {
        ret = test_bad(fd);
    } else {
        usage(argv[0]);
        ret = -1;
    }

    close(fd);
    return ret ? EXIT_FAILURE : EXIT_SUCCESS;
}
