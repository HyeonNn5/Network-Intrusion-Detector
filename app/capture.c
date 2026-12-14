#include <arpa/inet.h>
#include <errno.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <net/if.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "netwatch.h"

#define FRAME_SIZE      2048
#define RCVBUF_SIZE     (1024 * 1024)
#define IP_MIN_HLEN     20
#define TCP_MIN_HLEN    20
#define UDP_HLEN        8
#define IP_OFFSET_MASK  0x1FFF

static uint64_t window_start;
static unsigned int window_count;
static unsigned int last_pps;

static uint16_t read_be16(const uint8_t *p)
{
    return (uint16_t)((p[0] << 8) | p[1]);
}

uint64_t now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int capture_open(const char *ifname)
{
    struct sockaddr_ll addr;
    unsigned int ifindex;
    int rcvbuf = RCVBUF_SIZE;
    int saved;
    int fd;

    ifindex = if_nametoindex(ifname);
    if (ifindex == 0)
        return -1;

    fd = socket(AF_PACKET, SOCK_RAW | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return -1;

    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));

    memset(&addr, 0, sizeof(addr));
    addr.sll_family = AF_PACKET;
    addr.sll_protocol = htons(ETH_P_ALL);
    addr.sll_ifindex = (int)ifindex;

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }

    window_start = now_ms();
    window_count = 0;
    last_pps = 0;
    return fd;
}

int capture_parse(const uint8_t *buf, size_t len, struct packet_info *info)
{
    const uint8_t *ip;
    const uint8_t *l4;
    size_t ip_len;
    size_t ip_hlen;
    size_t l4_len;

    memset(info, 0, sizeof(*info));

    if (len < ETH_HLEN + IP_MIN_HLEN)
        return 0;
    if (read_be16(buf + 12) != ETH_P_IP)
        return 0;

    ip = buf + ETH_HLEN;
    ip_len = len - ETH_HLEN;
    ip_hlen = (size_t)(ip[0] & 0x0F) * 4;
    if ((ip[0] >> 4) != 4 || ip_hlen < IP_MIN_HLEN || ip_hlen > ip_len)
        return 0;

    info->protocol = ip[9];
    memcpy(&info->src_ip, ip + 12, 4);
    memcpy(&info->dst_ip, ip + 16, 4);

    if (read_be16(ip + 6) & IP_OFFSET_MASK)
        return 1;

    l4 = ip + ip_hlen;
    l4_len = ip_len - ip_hlen;

    if (info->protocol == IPPROTO_TCP && l4_len >= TCP_MIN_HLEN) {
        info->src_port = read_be16(l4);
        info->dst_port = read_be16(l4 + 2);
        info->tcp_flags = l4[13];
    } else if (info->protocol == IPPROTO_UDP && l4_len >= UDP_HLEN) {
        info->src_port = read_be16(l4);
        info->dst_port = read_be16(l4 + 2);
    }
    return 1;
}

int capture_read(int fd, struct packet_info *info)
{
    uint8_t buf[FRAME_SIZE];
    struct sockaddr_ll from;
    socklen_t from_len;
    ssize_t n;

    for (;;) {
        from_len = sizeof(from);
        n = recvfrom(fd, buf, sizeof(buf), 0,
                     (struct sockaddr *)&from, &from_len);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return 0;
            return -1;
        }
        if (from.sll_pkttype == PACKET_OUTGOING)
            continue;
        break;
    }

    window_count++;
    capture_parse(buf, (size_t)n, info);
    info->time_ms = now_ms();
    return 1;
}

int capture_is_syn(const struct packet_info *info)
{
    return info->protocol == IPPROTO_TCP &&
           (info->tcp_flags & (TCP_FLAG_SYN | TCP_FLAG_ACK)) == TCP_FLAG_SYN;
}

unsigned int capture_pps(uint64_t now)
{
    uint64_t elapsed = now - window_start;

    if (elapsed >= 1000) {
        last_pps = (unsigned int)(((uint64_t)window_count * 1000 + elapsed / 2) / elapsed);
        window_count = 0;
        window_start = now;
    }
    return last_pps;
}
