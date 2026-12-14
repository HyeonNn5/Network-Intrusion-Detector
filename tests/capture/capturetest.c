#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "netwatch.h"

#define MAX_BATCH 256

static volatile sig_atomic_t running = 1;

static void on_sigint(int sig)
{
    (void)sig;
    running = 0;
}

static int check(const char *name, int ok)
{
    printf("%-24s %s\n", name, ok ? "OK" : "FAIL");
    return ok ? 0 : 1;
}

static int run_parse_test(void)
{
    uint8_t pkt[54] = {0};
    struct packet_info info;
    int fail = 0;
    int ret;

    pkt[12] = 0x08;
    pkt[14] = 0x45;
    pkt[23] = 6;
    memcpy(pkt + 26, "\xC0\xA8\x00\x0A", 4);
    memcpy(pkt + 30, "\xC0\xA8\x00\x14", 4);
    pkt[34] = 0x9C;
    pkt[35] = 0x40;
    pkt[37] = 80;
    pkt[46] = 0x50;
    pkt[47] = TCP_FLAG_SYN;

    ret = capture_parse(pkt, sizeof(pkt), &info);
    fail += check("SYN", ret == 1 && capture_is_syn(&info));
    fail += check("IP", info.src_ip == inet_addr("192.168.0.10") &&
                        info.dst_ip == inet_addr("192.168.0.20"));
    fail += check("port", info.src_port == 40000 && info.dst_port == 80);

    pkt[47] = TCP_FLAG_SYN | TCP_FLAG_ACK;
    capture_parse(pkt, sizeof(pkt), &info);
    fail += check("SYN-ACK is not SYN", !capture_is_syn(&info));
    pkt[47] = TCP_FLAG_SYN;

    ret = capture_parse(pkt, 40, &info);
    fail += check("truncated TCP", ret == 1 && !capture_is_syn(&info));
    fail += check("truncated IP", capture_parse(pkt, 20, &info) == 0);

    pkt[14] = 0x4F;
    fail += check("bad IP header length",
                  capture_parse(pkt, sizeof(pkt), &info) == 0);
    pkt[14] = 0x45;

    pkt[21] = 1;
    ret = capture_parse(pkt, sizeof(pkt), &info);
    fail += check("IP fragment", ret == 1 && !capture_is_syn(&info));
    pkt[21] = 0;

    pkt[13] = 0x06;
    fail += check("ARP", capture_parse(pkt, sizeof(pkt), &info) == 0);

    return fail ? 1 : 0;
}

static void print_syn(const struct packet_info *info)
{
    char src[INET_ADDRSTRLEN];
    char dst[INET_ADDRSTRLEN];

    inet_ntop(AF_INET, &info->src_ip, src, sizeof(src));
    inet_ntop(AF_INET, &info->dst_ip, dst, sizeof(dst));
    printf("SYN %s:%u -> %s:%u\n", src, info->src_port, dst, info->dst_port);
}

int main(int argc, char **argv)
{
    struct packet_info info;
    struct pollfd pfd;
    uint64_t next;
    uint64_t now;
    int ret = 0;
    int i;

    if (argc != 2) {
        fprintf(stderr, "usage: %s <interface> | parse\n", argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "parse") == 0)
        return run_parse_test();

    pfd.fd = capture_open(argv[1]);
    if (pfd.fd < 0) {
        perror("capture_open");
        return 1;
    }
    pfd.events = POLLIN;
    signal(SIGINT, on_sigint);
    next = now_ms() + 1000;

    while (running) {
        now = now_ms();
        if (now >= next) {
            printf("pps %u\n", capture_pps(now));
            fflush(stdout);
            next = now + 1000;
        }

        if (poll(&pfd, 1, (int)(next - now)) < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            ret = 1;
            break;
        }

        for (i = 0; i < MAX_BATCH; i++) {
            ret = capture_read(pfd.fd, &info);
            if (ret <= 0)
                break;
            if (capture_is_syn(&info))
                print_syn(&info);
        }
        if (ret < 0) {
            perror("capture_read");
            ret = 1;
            break;
        }
        ret = 0;
    }

    close(pfd.fd);
    return ret;
}
