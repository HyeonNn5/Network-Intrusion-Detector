#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "netwatch.h"

#ifndef NETWATCH_LOG_PATH
#define NETWATCH_LOG_PATH "netwatch.log"
#endif

#define MAX_HOSTS   256
#define MAX_PORTS   64
#define REARM_PORTS (DETECT_PORT_LIMIT / 2)

_Static_assert(DETECT_PORT_LIMIT <= MAX_PORTS, "MAX_PORTS too small");

struct port_rec {
    uint16_t port;
    uint64_t time_ms;
};

struct host {
    int used;
    int flagged;
    uint32_t ip;
    uint64_t last_ms;
    unsigned int n;
    struct port_rec rec[MAX_PORTS];
};

static struct host hosts[MAX_HOSTS];
static struct detect_status status;
static uint64_t last_ms;

static int in_window(uint64_t now, uint64_t t)
{
    return t >= now || now - t < DETECT_WINDOW_MS;
}

static unsigned int level_of(unsigned int ports)
{
    unsigned int level = ports * DETECT_LEVEL_MAX / DETECT_PORT_LIMIT;

    return level > DETECT_LEVEL_MAX ? DETECT_LEVEL_MAX : level;
}

static void host_prune(struct host *h, uint64_t now)
{
    unsigned int i;
    unsigned int keep = 0;

    for (i = 0; i < h->n; i++) {
        if (in_window(now, h->rec[i].time_ms))
            h->rec[keep++] = h->rec[i];
    }
    h->n = keep;
    if (h->flagged && h->n < REARM_PORTS)
        h->flagged = 0;
}

static struct host *find_host(uint32_t ip)
{
    unsigned int i;

    for (i = 0; i < MAX_HOSTS; i++) {
        if (hosts[i].used && hosts[i].ip == ip)
            return &hosts[i];
    }
    return NULL;
}

static struct host *new_host(uint32_t ip)
{
    struct host *h = NULL;
    unsigned int i;

    for (i = 0; i < MAX_HOSTS; i++) {
        if (!hosts[i].used) {
            h = &hosts[i];
            break;
        }
        if (!h || hosts[i].last_ms < h->last_ms)
            h = &hosts[i];
    }

    memset(h, 0, sizeof(*h));
    h->used = 1;
    h->ip = ip;
    return h;
}

static void record_port(struct host *h, uint16_t port, uint64_t now)
{
    unsigned int i;
    unsigned int oldest = 0;

    for (i = 0; i < h->n; i++) {
        if (h->rec[i].port == port) {
            h->rec[i].time_ms = now;
            return;
        }
        if (h->rec[i].time_ms < h->rec[oldest].time_ms)
            oldest = i;
    }

    if (h->n < MAX_PORTS) {
        h->rec[h->n].port = port;
        h->rec[h->n].time_ms = now;
        h->n++;
    } else {
        h->rec[oldest].port = port;
        h->rec[oldest].time_ms = now;
    }
}

static void write_log(const struct host *h)
{
    char ip[INET_ADDRSTRLEN];
    char stamp[32];
    unsigned int min_port = 65535;
    unsigned int max_port = 0;
    unsigned int i;
    time_t t = time(NULL);
    struct tm tm;
    FILE *fp;

    for (i = 0; i < h->n; i++) {
        if (h->rec[i].port < min_port)
            min_port = h->rec[i].port;
        if (h->rec[i].port > max_port)
            max_port = h->rec[i].port;
    }

    inet_ntop(AF_INET, &h->ip, ip, sizeof(ip));
    localtime_r(&t, &tm);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tm);

    fp = fopen(NETWATCH_LOG_PATH, "a");
    if (!fp) {
        perror(NETWATCH_LOG_PATH);
        return;
    }
    fprintf(fp, "%s PORTSCAN src=%s ports=%u range=%u-%u window=%ds\n",
            stamp, ip, h->n, min_port, max_port, DETECT_WINDOW_MS / 1000);
    fclose(fp);
}

static void report(const struct host *h)
{
    status.alarm = 1;
    status.level = DETECT_LEVEL_MAX;
    status.count++;
    status.attacker_ip = h->ip;
    write_log(h);
}

static void refresh(uint64_t now)
{
    unsigned int i;
    unsigned int peak = 0;

    for (i = 0; i < MAX_HOSTS; i++) {
        struct host *h = &hosts[i];

        if (!h->used)
            continue;
        host_prune(h, now);
        if (h->n == 0) {
            h->used = 0;
            continue;
        }
        if (h->n > peak)
            peak = h->n;
    }
    status.level = status.alarm ? DETECT_LEVEL_MAX : level_of(peak);
}

void detect_packet(const struct packet_info *info)
{
    struct host *h;
    unsigned int level;

    if (!capture_is_syn(info))
        return;

    if (info->time_ms > last_ms)
        last_ms = info->time_ms;

    h = find_host(info->src_ip);
    if (!h)
        h = new_host(info->src_ip);
    h->last_ms = info->time_ms;

    host_prune(h, info->time_ms);
    record_port(h, info->dst_port, info->time_ms);

    if (!h->flagged && h->n >= DETECT_PORT_LIMIT) {
        h->flagged = 1;
        report(h);
        return;
    }

    level = level_of(h->n);
    if (!status.alarm && level > status.level)
        status.level = level;
}

void detect_tick(uint64_t now)
{
    if (now > last_ms)
        last_ms = now;
    refresh(now);
}

void detect_get_status(struct detect_status *out)
{
    if (out)
        *out = status;
}

void detect_ack(void)
{
    status.alarm = 0;
    refresh(last_ms);
}

void detect_reset(void)
{
    memset(hosts, 0, sizeof(hosts));
    memset(&status, 0, sizeof(status));
    last_ms = 0;
}
