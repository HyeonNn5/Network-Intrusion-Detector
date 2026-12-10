#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>

#include "../include/rotary_event.h"

_Static_assert(sizeof(rotary_event_t) == 4, "rotary event must be 4 bytes");

int main(void)
{
    struct pollfd pfd;
    rotary_event_t event;
    ssize_t n;
    int ret;

    pfd.fd = open("/dev/rotary", O_RDONLY | O_NONBLOCK);
    if (pfd.fd < 0) {
        perror("open /dev/rotary");
        return 1;
    }
    pfd.events = POLLIN;
    pfd.revents = 0;
    puts("Turn the encoder or press it; Ctrl+C to quit.");

    for (;;) {
        ret = poll(&pfd, 1, -1);
        if (ret < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            break;
        }
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            fprintf(stderr, "device poll error: 0x%x\n", pfd.revents);
            break;
        }
        if (!(pfd.revents & POLLIN))
            continue;

        n = read(pfd.fd, &event, sizeof(event));
        if (n < 0 && errno == EAGAIN)
            continue;
        if (n != sizeof(event)) {
            if (n < 0)
                perror("read");
            else
                fprintf(stderr, "short read: %zd\n", n);
            break;
        }
        if (event == ROTARY_EVENT_CW)
            puts("clockwise (+1)");
        else if (event == ROTARY_EVENT_CCW)
            puts("counterclockwise (-1)");
        else if (event == ROTARY_EVENT_PRESS)
            puts("press (2)");
        else
            printf("unknown event: %d\n", (int)event);
        fflush(stdout);
    }

    close(pfd.fd);
    return 1;
}
