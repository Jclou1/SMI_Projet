#ifndef MULTIPLAYER_NET_H
#define MULTIPLAYER_NET_H

#include <stdint.h>

#define MULTIPLAYER_NET_MAX_MESSAGE 512u

#define MULTIPLAYER_NET_ERROR      (-1)
#define MULTIPLAYER_NET_TOO_SMALL  (-2)
#define MULTIPLAYER_NET_BUSY       0
#define MULTIPLAYER_NET_OK         1

typedef enum {
    MULTIPLAYER_NET_STOPPED,
    MULTIPLAYER_NET_DHCP,
    MULTIPLAYER_NET_DISCOVERING,
    MULTIPLAYER_NET_CONNECTING,
    MULTIPLAYER_NET_CONNECTED,
    MULTIPLAYER_NET_IP_CONFLICT /* Retained for compatibility; collisions are retried. */
} multiplayer_net_state;

/* Call after ETH_Init; all transport and W5500 access must share one owner. */
int multiplayer_net_init(void);
/* 1 ms tick from the HAL timebase; drives the DHCP client's internal clock. */
void multiplayer_net_1ms_tick(void);
/* Continue polling after stop until a subsequent init no longer returns BUSY. */
void multiplayer_net_poll(uint32_t now_ms);
void multiplayer_net_stop(void);
multiplayer_net_state multiplayer_net_get_state(void);
uint32_t multiplayer_net_generation(void);
uint32_t multiplayer_net_frames(void);
void multiplayer_net_stats(uint32_t *rx, uint32_t *beacons, uint32_t *shifted,
                           uint32_t *valid);
void multiplayer_net_local_ip(uint8_t ip[4]);
int multiplayer_net_peer_ip(uint8_t ip[4]);
/* Compare local UID to peer UID: -1 if lower, 1 if higher, 0 if no peer. */
int multiplayer_net_compare_peer(void);
int multiplayer_net_send(const void *data, uint16_t length);
int multiplayer_net_send_pending(void);
int multiplayer_net_receive(void *data, uint16_t capacity);

#endif
