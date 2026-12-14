#ifndef NETWATCH_H
#define NETWATCH_H

#include <stddef.h>
#include <stdint.h>

#define TCP_FLAG_SYN 0x02
#define TCP_FLAG_RST 0x04
#define TCP_FLAG_ACK 0x10

struct packet_info {
    uint64_t time_ms;
    uint32_t src_ip;
    uint32_t dst_ip;
    uint16_t src_port;
    uint16_t dst_port;
    uint8_t protocol;
    uint8_t tcp_flags;
};

uint64_t now_ms(void);

int capture_open(const char *ifname);
int capture_read(int fd, struct packet_info *info);
int capture_parse(const uint8_t *buf, size_t len, struct packet_info *info);
int capture_is_syn(const struct packet_info *info);
unsigned int capture_pps(uint64_t now);

#endif
