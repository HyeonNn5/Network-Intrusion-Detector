#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    int fd;
    unsigned char bytedata;

    if (argc != 2 || (strcmp(argv[1], "0") != 0 && strcmp(argv[1], "1") != 0)) {
        fprintf(stderr, "usage: %s 0|1 (0: off, 1: on for 1 second)\n", argv[0]);
        return 1;
    }

    bytedata = (unsigned char)(argv[1][0] - '0');

    fd = open("/dev/buzzer", O_WRONLY);
    if (fd < 0) {
        perror("open /dev/buzzer");
        return 1;
    }

    if (write(fd, &bytedata, 1) != 1) {
        perror("write /dev/buzzer");
        close(fd);
        return 1;
    }

    if (bytedata == 1)
        sleep(1);

    if (close(fd) < 0) {
        perror("close /dev/buzzer");
        return 1;
    }

    return 0;
}
