#ifndef NETWATCH_H
#define NETWATCH_H

#include <stddef.h>
#include <stdint.h>

#define TCP_FLAG_SYN 0x02
#define TCP_FLAG_RST 0x04
#define TCP_FLAG_ACK 0x10

#define DETECT_WINDOW_MS  5000
#define DETECT_PORT_LIMIT 20
#define DETECT_LEVEL_MAX  8

struct packet_info {
    uint64_t time_ms;
    uint32_t src_ip;
    uint32_t dst_ip;
    uint16_t src_port;
    uint16_t dst_port;
    uint8_t protocol;
    uint8_t tcp_flags;
};

struct detect_status {
    int alarm;
    unsigned int level;
    unsigned int count;
    uint32_t attacker_ip;
};

uint64_t now_ms(void);

int capture_open(const char *ifname);
int capture_read(int fd, struct packet_info *info);
int capture_parse(const uint8_t *buf, size_t len, struct packet_info *info);
int capture_is_syn(const struct packet_info *info);
unsigned int capture_pps(uint64_t now);

void detect_packet(const struct packet_info *info);
void detect_tick(uint64_t now);
void detect_get_status(struct detect_status *status);
void detect_ack(void);

#endif
