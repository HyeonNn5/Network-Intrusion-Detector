#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "netwatch.h"
#include "ui.h"

#define DEFAULT_IFNAME "eth0"
#define TICK_MS        1000
#define MAX_BATCH      256

enum { FD_CAPTURE, FD_ROTARY, FD_COUNT };

static volatile sig_atomic_t running = 1;
static ui_t ui;
static unsigned int last_count;

static void on_signal(int sig)
{
    (void)sig;
    running = 0;
}

static void setup_signals(void)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
}

static int check_detection(void)
{
    struct detect_status status;

    detect_get_status(&status);
    if (status.count == last_count)
        return 0;
    last_count = status.count;
    return ui_on_alert(&ui, status.attacker_ip, status.count);
}

static int handle_packets(int fd)
{
    struct packet_info info;
    int ret;
    int i;

    for (i = 0; i < MAX_BATCH; i++) {
        ret = capture_read(fd, &info);
        if (ret == 0)
            break;
        if (ret < 0) {
            int down = errno == ENETDOWN;

            perror("capture_read");
            return down ? 0 : -1;
        }
        detect_packet(&info);
        if (check_detection() < 0) {
            perror("ui_on_alert");
            return -1;
        }
    }
    return 0;
}

static int handle_rotary(int fd)
{
    struct detect_status status;
    rotary_event_t event;
    ssize_t n;
    int ret;

    n = read(fd, &event, sizeof(event));
    if (n < 0 && (errno == EAGAIN || errno == EINTR))
        return 0;
    if (n != sizeof(event)) {
        fprintf(stderr, "rotary: read failed\n");
        return -1;
    }

    if (event == ROTARY_EVENT_PRESS) {
        detect_ack();
        detect_get_status(&status);
        ret = ui_ack_alert(&ui, (uint8_t)status.level);
    } else {
        ret = ui_on_rotary(&ui, event);
    }
    if (ret < 0)
        perror("rotary");
    return ret;
}

static int handle_tick(uint64_t now)
{
    struct detect_status status;
    ui_stats_t stats;

    detect_tick(now);
    detect_get_status(&status);
    stats.packets_per_second = capture_pps(now);
    stats.detection_count = status.count;
    stats.threat_level = (uint8_t)status.level;
    if (ui_on_tick(&ui, &stats) < 0) {
        perror("ui_on_tick");
        return -1;
    }
    return 0;
}

static int run(struct pollfd *pfd)
{
    uint64_t next = now_ms() + TICK_MS;
    uint64_t now;

    while (running) {
        now = now_ms();
        if (now >= next) {
            if (handle_tick(now) < 0)
                return -1;
            next = now + TICK_MS;
        }

        if (poll(pfd, FD_COUNT, (int)(next - now)) < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            return -1;
        }
        if (pfd[FD_ROTARY].revents && handle_rotary(pfd[FD_ROTARY].fd) < 0)
            return -1;
        if (pfd[FD_CAPTURE].revents && handle_packets(pfd[FD_CAPTURE].fd) < 0)
            return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *ifname = argc > 1 ? argv[1] : DEFAULT_IFNAME;
    struct pollfd pfd[FD_COUNT];
    int ret = 1;

    if (argc > 2) {
        fprintf(stderr, "usage: %s [interface]\n", argv[0]);
        return 1;
    }
    setup_signals();

    if (ui_open(&ui) < 0) {
        perror("ui_open");
        return 1;
    }
    pfd[FD_ROTARY].fd = ui_rotary_fd(&ui);
    pfd[FD_ROTARY].events = POLLIN;

    pfd[FD_CAPTURE].fd = capture_open(ifname);
    pfd[FD_CAPTURE].events = POLLIN;
    if (pfd[FD_CAPTURE].fd < 0) {
        perror(ifname);
        goto out_ui;
    }

    printf("netwatch: %s\n", ifname);
    ret = run(pfd) < 0 ? 1 : 0;

    close(pfd[FD_CAPTURE].fd);
out_ui:
    ui_close(&ui);
    return ret;
}
