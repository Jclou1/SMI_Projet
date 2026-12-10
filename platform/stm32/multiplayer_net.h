#ifndef MULTIPLAYER_NET_H
#define MULTIPLAYER_NET_H

#include <stdint.h>

#define MULTIPLAYER_NET_MAX_MESSAGE 512u
#define MULTIPLAYER_NET_SLOTS 3u

#define MULTIPLAYER_NET_ERROR      (-1)
#define MULTIPLAYER_NET_TOO_SMALL  (-2)
#define MULTIPLAYER_NET_BUSY       0
#define MULTIPLAYER_NET_OK         1

typedef enum {
    MULTIPLAYER_NET_STOPPED,
    MULTIPLAYER_NET_DHCP,
    MULTIPLAYER_NET_IDLE,
    MULTIPLAYER_NET_SCANNING,
    MULTIPLAYER_NET_CONNECTING,
    MULTIPLAYER_NET_CONNECTED,
    MULTIPLAYER_NET_HOSTING
} multiplayer_net_state;

typedef enum {
    MULTIPLAYER_NET_ROLE_NONE,
    MULTIPLAYER_NET_ROLE_JOIN
} multiplayer_net_role;

typedef enum {
    MULTIPLAYER_NET_LOBBY_NONE,
    MULTIPLAYER_NET_LOBBY_FULL,
    MULTIPLAYER_NET_LOBBY_INGAME
} multiplayer_net_lobby;

/* Call after ETH_Init; all transport and W5500 access must share one owner. */
int multiplayer_net_init(void);
/* 1 ms tick from the HAL timebase; drives the DHCP client's internal clock. */
void multiplayer_net_1ms_tick(void);
/* Continue polling after stop until a subsequent init no longer returns BUSY. */
void multiplayer_net_poll(uint32_t now_ms);
void multiplayer_net_stop(void);
multiplayer_net_state multiplayer_net_get_state(void);

/* Role JOIN scans for a lobby and hosts one itself when none appears;
 * role NONE shuts every stream down. */
void multiplayer_net_set_role(multiplayer_net_role role, uint32_t now_ms);
/* Host only: close the listeners and advertise the lobby as locked. */
void multiplayer_net_lock_lobby(void);
/* Latest lobby state heard from other hosts on the network. */
multiplayer_net_lobby multiplayer_net_remote_lobby(void);

/* Host side, one slot per joined client. */
int multiplayer_net_host_connected(int slot);
int multiplayer_net_host_send(int slot, const void *data, uint16_t length);
int multiplayer_net_host_send_pending(int slot);
int multiplayer_net_host_receive(int slot, void *data, uint16_t capacity);
void multiplayer_net_host_close(int slot);

/* Client side, the single link to the host. */
int multiplayer_net_client_send(const void *data, uint16_t length);
int multiplayer_net_client_send_pending(void);
int multiplayer_net_client_receive(void *data, uint16_t capacity);

void multiplayer_net_stats(uint32_t *rx, uint32_t *beacons, uint32_t *shifted,
                           uint32_t *valid);

#endif
