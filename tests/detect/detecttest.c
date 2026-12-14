#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "netwatch.h"

#define LOG_PATH  "detecttest.log"
#define MAX_BATCH 256

void detect_reset(void);

static volatile sig_atomic_t running = 1;

static void on_sigint(int sig)
{
    (void)sig;
    running = 0;
}

static int check(const char *name, int ok)
{
    printf("%-34s %s\n", name, ok ? "OK" : "FAIL");
    return ok ? 0 : 1;
}

static void send_pkt(const char *ip, uint16_t port, uint64_t t,
                     uint8_t proto, uint8_t flags)
{
    struct packet_info info;

    memset(&info, 0, sizeof(info));
    info.time_ms = t;
    info.src_ip = inet_addr(ip);
    info.dst_port = port;
    info.protocol = proto;
    info.tcp_flags = flags;
    detect_packet(&info);
}

static void syn(const char *ip, uint16_t port, uint64_t t)
{
    send_pkt(ip, port, t, IPPROTO_TCP, TCP_FLAG_SYN);
}

static struct detect_status get(void)
{
    struct detect_status s;

    detect_get_status(&s);
    return s;
}

static int read_log(char *buf, size_t size)
{
    FILE *fp = fopen(LOG_PATH, "r");
    size_t n;

    if (!fp)
        return 0;
    n = fread(buf, 1, size - 1, fp);
    buf[n] = '\0';
    fclose(fp);
    return 1;
}

static int test_threshold(void)
{
    struct detect_status s;
    int fail = 0;
    int p;

    detect_reset();
    for (p = 1; p <= 19; p++)
        syn("10.0.0.5", p, 1000 + p * 100);
    s = get();
    fail += check("19 ports: no alarm", !s.alarm && s.count == 0);
    fail += check("19 ports: level 7", s.level == 7);

    syn("10.0.0.5", 20, 3100);
    s = get();
    fail += check("20 ports: alarm", s.alarm && s.count == 1);
    fail += check("20 ports: attacker ip", s.attacker_ip == inet_addr("10.0.0.5"));
    fail += check("20 ports: level max", s.level == DETECT_LEVEL_MAX);
    return fail;
}

static int test_same_port(void)
{
    struct detect_status s;
    int fail = 0;
    int i;

    detect_reset();
    for (i = 0; i < 200; i++)
        syn("10.0.0.6", 80, 1000 + i * 10);
    s = get();
    fail += check("SYN flood on one port", !s.alarm && s.count == 0 && s.level == 0);
    return fail;
}

static int test_slow(void)
{
    struct detect_status s;
    int fail = 0;
    int p;

    detect_reset();
    for (p = 1; p <= 40; p++)
        syn("10.0.0.7", p, 10000 + p * 300);
    s = get();
    fail += check("slow scan over 5s", !s.alarm && s.count == 0);
    return fail;
}

static int test_boundary(void)
{
    struct detect_status s;
    int fail = 0;
    int p;

    detect_reset();
    for (p = 1; p <= 19; p++)
        syn("10.0.0.8", p, 10000);
    syn("10.0.0.8", 20, 14999);
    s = get();
    fail += check("20th port at 4999ms", s.alarm && s.count == 1);

    detect_reset();
    for (p = 1; p <= 19; p++)
        syn("10.0.0.8", p, 10000);
    syn("10.0.0.8", 20, 15000);
    s = get();
    fail += check("20th port at 5000ms", !s.alarm && s.count == 0);
    return fail;
}

static int test_non_syn(void)
{
    struct detect_status s;
    int fail = 0;
    int p;

    detect_reset();
    for (p = 1; p <= 30; p++) {
        send_pkt("10.0.0.9", p, 1000 + p, IPPROTO_TCP, TCP_FLAG_ACK);
        send_pkt("10.0.0.9", p, 1000 + p, IPPROTO_TCP, TCP_FLAG_SYN | TCP_FLAG_ACK);
        send_pkt("10.0.0.9", p, 1000 + p, IPPROTO_TCP, TCP_FLAG_RST);
        send_pkt("10.0.0.9", p, 1000 + p, IPPROTO_UDP, 0);
    }
    s = get();
    fail += check("ACK, SYN-ACK, RST, UDP ignored", !s.alarm && s.count == 0 && s.level == 0);
    return fail;
}

static int test_two_sources(void)
{
    struct detect_status s;
    int fail = 0;
    int p;

    detect_reset();
    for (p = 1; p <= 10; p++) {
        syn("10.0.1.1", p, 1000 + p * 10);
        syn("10.0.1.2", p + 10, 1000 + p * 10);
    }
    s = get();
    fail += check("ports not summed across IPs", !s.alarm && s.count == 0);
    fail += check("10 ports: level 4", s.level == 4);
    return fail;
}

static int test_flow(void)
{
    struct detect_status s;
    int fail = 0;
    int p;

    detect_reset();
    for (p = 1; p <= 20; p++)
        syn("10.0.2.1", p, 1000 + p);
    for (p = 21; p <= 40; p++)
        syn("10.0.2.1", p, 1100 + p);
    s = get();
    fail += check("one alarm per scan", s.alarm && s.count == 1);

    detect_tick(12000);
    s = get();
    fail += check("alarm kept until ack", s.alarm && s.level == DETECT_LEVEL_MAX);

    detect_ack();
    s = get();
    fail += check("ack clears alarm", !s.alarm && s.level == 0);
    fail += check("ack keeps count and ip", s.count == 1 &&
                  s.attacker_ip == inet_addr("10.0.2.1"));

    for (p = 1; p <= 20; p++)
        syn("10.0.2.1", p, 20000 + p);
    s = get();
    fail += check("rescan after quiet", s.alarm && s.count == 2);

    detect_ack();
    for (p = 21; p <= 30; p++)
        syn("10.0.2.1", p, 20100 + p);
    s = get();
    fail += check("no retrigger while scanning", !s.alarm && s.count == 2);
    fail += check("level stays max while scanning", s.level == DETECT_LEVEL_MAX);
    return fail;
}

static int test_slowdown(void)
{
    struct detect_status s;
    int fail = 0;
    int p;

    detect_reset();
    for (p = 1; p <= 20; p++)
        syn("10.0.2.2", p, 1000);
    detect_ack();
    for (p = 0; p < 10; p++) {
        syn("10.0.2.2", 100 + p, 2000 + p * 1000);
        detect_tick(2000 + p * 1000);
    }
    for (p = 200; p < 230; p++)
        syn("10.0.2.2", p, 12000);
    s = get();
    fail += check("slowdown is the same scan", !s.alarm && s.count == 1);
    return fail;
}

static int test_level_decay(void)
{
    struct detect_status s;
    int fail = 0;
    int p;

    detect_reset();
    for (p = 1; p <= 10; p++)
        syn("10.0.3.1", p, 1000);
    detect_tick(5999);
    s = get();
    fail += check("level 4 inside window", s.level == 4);
    detect_tick(6000);
    s = get();
    fail += check("level 0 after window", s.level == 0);
    return fail;
}

static int test_table_full(void)
{
    struct detect_status s;
    char ip[24];
    int fail = 0;
    int i;

    detect_reset();
    for (i = 0; i < 600; i++) {
        snprintf(ip, sizeof(ip), "10.1.%d.%d", i / 250, i % 250 + 1);
        syn(ip, 80, 1000 + i);
    }
    s = get();
    fail += check("600 sources, table full", !s.alarm && s.count == 0);

    for (i = 1; i <= 20; i++)
        syn("10.9.9.9", i, 2000 + i);
    s = get();
    fail += check("scan found after table full", s.alarm && s.count == 1);
    return fail;
}

static int test_log(void)
{
    char buf[1024];
    char *nl;
    int fail = 0;
    int ok;
    int p;

    detect_reset();
    unlink(LOG_PATH);
    for (p = 1; p <= 20; p++)
        syn("10.0.0.5", p, 1000 + p);
    ok = read_log(buf, sizeof(buf));
    fail += check("log file created", ok);
    if (!ok)
        return fail;
    fail += check("log content", strstr(buf, "PORTSCAN src=10.0.0.5 ports=20 range=1-20 window=5s") != NULL);

    for (p = 21; p <= 40; p++)
        syn("10.0.0.5", p, 1100 + p);
    if (!read_log(buf, sizeof(buf)))
        return fail + check("one log line per scan", 0);
    nl = strchr(buf, '\n');
    fail += check("one log line per scan", nl != NULL && strchr(nl + 1, '\n') == NULL);

    printf("\n%s", buf);
    return fail;
}

static int run_unit(void)
{
    char dir[] = "/tmp/detecttest.XXXXXX";
    int fail = 0;

    if (!mkdtemp(dir)) {
        perror("mkdtemp");
        return 1;
    }
    if (chdir(dir) < 0) {
        perror(dir);
        rmdir(dir);
        return 1;
    }

    fail += test_threshold();
    fail += test_same_port();
    fail += test_slow();
    fail += test_boundary();
    fail += test_non_syn();
    fail += test_two_sources();
    fail += test_flow();
    fail += test_slowdown();
    fail += test_level_decay();
    fail += test_table_full();
    fail += test_log();

    unlink(LOG_PATH);
    if (chdir("/") < 0 || rmdir(dir) < 0)
        perror(dir);

    printf("\n%s\n", fail ? "FAILED" : "ALL PASSED");
    return fail ? 1 : 0;
}

static void print_status(const char *tag)
{
    struct detect_status s = get();
    char ip[INET_ADDRSTRLEN] = "-";

    if (s.attacker_ip)
        inet_ntop(AF_INET, &s.attacker_ip, ip, sizeof(ip));
    printf("%s level %u count %u alarm %d attacker %s\n",
           tag, s.level, s.count, s.alarm, ip);
    fflush(stdout);
}

static int run_live(const char *ifname)
{
    struct packet_info info;
    struct pollfd pfd[2];
    char line[64];
    unsigned int last_count = 0;
    uint64_t next;
    uint64_t now;
    int ret = 0;
    int i;

    pfd[0].fd = capture_open(ifname);
    if (pfd[0].fd < 0) {
        perror("capture_open");
        return 1;
    }
    pfd[0].events = POLLIN;
    pfd[1].fd = STDIN_FILENO;
    pfd[1].events = POLLIN;
    signal(SIGINT, on_sigint);
    printf("Enter = ack, Ctrl+C = quit\n");
    next = now_ms() + 1000;

    while (running) {
        now = now_ms();
        if (now >= next) {
            detect_tick(now);
            print_status("status");
            next = now + 1000;
        }

        if (poll(pfd, 2, (int)(next - now)) < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            ret = 1;
            break;
        }

        if (pfd[1].revents & POLLIN) {
            if (read(STDIN_FILENO, line, sizeof(line)) <= 0) {
                pfd[1].fd = -1;
            } else {
                detect_ack();
                print_status("ack   ");
            }
        }

        for (i = 0; i < MAX_BATCH; i++) {
            ret = capture_read(pfd[0].fd, &info);
            if (ret <= 0)
                break;
            detect_packet(&info);
        }
        if (ret < 0) {
            perror("capture_read");
            ret = 1;
            break;
        }
        ret = 0;

        if (get().count != last_count) {
            last_count = get().count;
            print_status("DETECT");
        }
    }

    close(pfd[0].fd);
    return ret;
}

int main(int argc, char **argv)
{
    if (argc == 1)
        return run_unit();
    if (argc == 3 && strcmp(argv[1], "live") == 0)
        return run_live(argv[2]);

    fprintf(stderr, "usage: %s | live <interface>\n", argv[0]);
    return 1;
}
