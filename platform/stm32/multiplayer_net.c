#include "multiplayer_net.h"

#include <string.h>

#include "dhcp.h"
#include "stm32f4xx.h"
#include "wizchip_conf.h"

#define DISCOVERY_SOCKET 0u
#define DHCP_SOCKET 1u
#define HOST_SOCKET_BASE 2u
#define CLIENT_SOCKET 5u
#define TCP_PORT 42377u
#define CLIENT_PORT 42378u
#define DISCOVERY_INTERVAL 500u
#define HOST_GRACE_MS 2000u
#define LOBBY_FRESH_MS 3000u
#define JOIN_RETRY_MS 1500u
#define CONNECT_TIMEOUT 6000u
#define DISCOVERY_SEND_TIMEOUT 2000u
#define BEACON_DATA_SIZE 35u
#define BEACON_FRAME_SIZE 52u
#define BEACON_FLAG_LOBBY 1u
#define BEACON_FLAG_INGAME 2u
#define BEACON_FLAG_FULL 4u
/* Must match RIP_MSG_SIZE in dhcp.c. */
#define DHCP_BUFFER_SIZE (236u + 312u)
#define DHCP_TIMEOUT_MS 60000u

static const uint8_t beacon_magic[4] = {'S', 'M', 'I', 3};
static const uint8_t broadcast_mac[6] = {255, 255, 255, 255, 255, 255};

typedef struct {
    uint8_t sock, closing, established, connecting, tx_inflight;
    uint8_t rx_header[2], rx_header_count;
    uint16_t tx_length, rx_length, rx_count;
    uint32_t connect_started;
    uint8_t tx_buffer[MULTIPLAYER_NET_MAX_MESSAGE + 2];
    uint8_t rx_buffer[MULTIPLAYER_NET_MAX_MESSAGE];
} stream;

static stream host_stream[MULTIPLAYER_NET_SLOTS] = {{HOST_SOCKET_BASE},
                                                    {HOST_SOCKET_BASE + 1},
                                                    {HOST_SOCKET_BASE + 2}};
static stream client_stream = {CLIENT_SOCKET};

static uint8_t uid[12], local_mac[6], local_ip[4], lobby_uid[12], lobby_ip[4];
static uint8_t fallback_ip[4];
static uint32_t dhcp_buffer[(DHCP_BUFFER_SIZE + 3u) / 4u];
static uint8_t address_ready, dhcp_fallback, dhcp_started;
static uint32_t dhcp_started_ms, dhcp_tick_div;
static uint8_t discovery_frame[1514];
static uint8_t role, hosting, lobby_open, started, stopping, readdress_pending;
static uint8_t discovery_inflight;
static uint16_t discovery_length;
static uint32_t last_beacon, discovery_started, quiet_since, lobby_seen,
    retry_after;
static uint32_t rx_frames, beacon_frames, shifted_frames, valid_frames;
static uint8_t remote_flags;
static uint32_t remote_seen;
static multiplayer_net_state state;
static multiplayer_net_lobby remote_lobby_state;

static uint16_t stable_size(uint32_t address)
{
    uint16_t a, b;
    a = (uint16_t)((uint16_t)WIZCHIP_READ(address) << 8);
    a |= WIZCHIP_READ(WIZCHIP_OFFSET_INC(address, 1));
    b = (uint16_t)((uint16_t)WIZCHIP_READ(address) << 8);
    b |= WIZCHIP_READ(WIZCHIP_OFFSET_INC(address, 1));
    return a == b ? a : 0;
}

static void clear_stream(stream *s)
{
    s->established = 0;
    s->connecting = 0;
    s->tx_length = 0;
    s->tx_inflight = 0;
    s->rx_header_count = 0;
    s->rx_length = 0;
    s->rx_count = 0;
}

static void stream_close(stream *s)
{
    clear_stream(s);
    s->closing = 1;
}

static void stream_close_now(stream *s)
{
    if (getSn_CR(s->sock)) return;
    if (getSn_SR(s->sock) == SOCK_CLOSED) {
        clear_stream(s);
        s->closing = 0;
        return;
    }
    setSn_CR(s->sock, Sn_CR_CLOSE);
}

static void close_all_streams(void)
{
    for (unsigned int i = 0; i < MULTIPLAYER_NET_SLOTS; i++) stream_close(&host_stream[i]);
    stream_close(&client_stream);
}

static int close_socket_if_ready(uint8_t socket)
{
    if (getSn_CR(socket)) return 0;
    if (getSn_SR(socket) == SOCK_CLOSED) return 1;
    setSn_CR(socket, Sn_CR_CLOSE);
    return 0;
}

static void finish_stop(void)
{
    int closed = close_socket_if_ready(DISCOVERY_SOCKET) &
                 close_socket_if_ready(DHCP_SOCKET);
    for (unsigned int i = 0; i < MULTIPLAYER_NET_SLOTS; i++)
        closed &= close_socket_if_ready(host_stream[i].sock);
    closed &= close_socket_if_ready(CLIENT_SOCKET);
    if (closed) stopping = 0;
}

static int usable_ip(const uint8_t *ip)
{
    if ((ip[0] == 0 && ip[1] == 0 && ip[2] == 0 && ip[3] == 0) ||
        (ip[0] == 255 && ip[1] == 255 && ip[2] == 255 && ip[3] == 255) ||
        (ip[0] & 0xF0) == 0xE0)
        return 0;
    return 1;
}

static int listener_free(void)
{
    for (unsigned int i = 0; i < MULTIPLAYER_NET_SLOTS; i++)
        if (!host_stream[i].established && !host_stream[i].closing)
            return 1;
    return 0;
}

static uint8_t beacon_flags(void)
{
    if (!address_ready || !hosting) return 0;
    if (!lobby_open) return BEACON_FLAG_INGAME;
    return listener_free() ? BEACON_FLAG_LOBBY : BEACON_FLAG_FULL;
}

static void step_down_host(uint32_t now)
{
    hosting = 0;
    lobby_open = 0;
    close_all_streams();
    quiet_since = now;
}

static void drop_streams(void)
{
    hosting = 0;
    lobby_open = 0;
    close_all_streams();
}

static void discovery_poll(uint32_t now)
{
    uint8_t status, flags, header[2], frame[BEACON_FRAME_SIZE];
    uint16_t available, length;

    if (getSn_CR(DISCOVERY_SOCKET)) return;
    status = getSn_SR(DISCOVERY_SOCKET);
    if (status == SOCK_CLOSED) {
        discovery_inflight = 0;
        discovery_length = 0;
        setSn_IR(DISCOVERY_SOCKET, 0xff);
        setSn_MR(DISCOVERY_SOCKET, Sn_MR_MACRAW);
        setSn_CR(DISCOVERY_SOCKET, Sn_CR_OPEN);
        return;
    }
    if (status != SOCK_MACRAW) {
        setSn_CR(DISCOVERY_SOCKET, Sn_CR_CLOSE);
        return;
    }

    flags = getSn_IR(DISCOVERY_SOCKET);
    if (discovery_inflight && (flags & (Sn_IR_SENDOK | Sn_IR_TIMEOUT))) {
        setSn_IR(DISCOVERY_SOCKET, (Sn_IR_SENDOK | Sn_IR_TIMEOUT));
        discovery_inflight = 0;
    }
    if (discovery_inflight && (uint32_t)(now - discovery_started) >= DISCOVERY_SEND_TIMEOUT) {
        setSn_CR(DISCOVERY_SOCKET, Sn_CR_CLOSE);
        return;
    }

    if (!discovery_inflight && (uint32_t)(now - last_beacon) >= DISCOVERY_INTERVAL &&
        stable_size(Sn_TX_FSR(DISCOVERY_SOCKET)) >= BEACON_FRAME_SIZE) {
        memset(frame, 0, sizeof(frame));
        memcpy(frame, broadcast_mac, sizeof(broadcast_mac));
        memcpy(frame + 6, local_mac, sizeof(local_mac));
        frame[12] = 0x88;
        frame[13] = 0xb5;
        memcpy(frame + 14, beacon_magic, sizeof(beacon_magic));
        memcpy(frame + 18, uid, sizeof(uid));
        memcpy(frame + 30, local_ip, sizeof(local_ip));
        frame[34] = beacon_flags();
        setSn_IR(DISCOVERY_SOCKET, (Sn_IR_SENDOK | Sn_IR_TIMEOUT));
        wiz_send_data(DISCOVERY_SOCKET, frame, sizeof(frame));
        setSn_CR(DISCOVERY_SOCKET, Sn_CR_SEND);
        discovery_inflight = 1;
        discovery_started = now;
        last_beacon = now;
        return;
    }

    available = stable_size(Sn_RX_RSR(DISCOVERY_SOCKET));
    if (!discovery_length) {
        if (available < sizeof(header)) return;
        wiz_recv_data(DISCOVERY_SOCKET, header, sizeof(header));
        length = (uint16_t)(((uint16_t)header[0] << 8) | header[1]);
        if (length <= sizeof(header) || length > sizeof(discovery_frame) + sizeof(header)) {
            setSn_CR(DISCOVERY_SOCKET, Sn_CR_CLOSE);
            return;
        }
        discovery_length = length - sizeof(header);
        setSn_CR(DISCOVERY_SOCKET, Sn_CR_RECV);
        return;
    }
    length = discovery_length;
    if (available < length) return;
    wiz_recv_data(DISCOVERY_SOCKET, discovery_frame, length);
    discovery_length = 0;
    setSn_CR(DISCOVERY_SOCKET, Sn_CR_RECV);
    if (length >= BEACON_DATA_SIZE) {
        rx_frames++;
        memcpy(frame, discovery_frame, BEACON_DATA_SIZE);
        if (frame[12] == 0x88 && frame[13] == 0xb5) beacon_frames++;
        if (frame[14] == 0x88 && frame[15] == 0xb5) shifted_frames++;
        if (memcmp(frame, broadcast_mac, sizeof(broadcast_mac)) == 0 &&
            frame[12] == 0x88 && frame[13] == 0xb5 &&
            memcmp(frame + 14, beacon_magic, sizeof(beacon_magic)) == 0 &&
            memcmp(frame + 18, uid, sizeof(uid)) != 0 &&
            usable_ip(frame + 30)) {
            uint8_t peer_flags = frame[34];
            valid_frames++;
            if (memcmp(frame + 30, local_ip, sizeof(local_ip)) == 0) {
                drop_streams();
                if (memcmp(uid, frame + 18, sizeof(uid)) > 0) readdress_pending = 1;
            } else if (peer_flags) {
                remote_flags = peer_flags;
                remote_seen = now;
                quiet_since = now;
                if (peer_flags & BEACON_FLAG_LOBBY) {
                    memcpy(lobby_uid, frame + 18, sizeof(lobby_uid));
                    memcpy(lobby_ip, frame + 30, sizeof(lobby_ip));
                    lobby_seen = now;
                    if (hosting && lobby_open &&
                        memcmp(lobby_uid, uid, sizeof(lobby_uid)) > 0)
                        step_down_host(now);
                }
            }
        }
    }
}

static void stream_poll(stream *s, uint32_t now)
{
    uint8_t status, flags;
    uint16_t available, count;
    int host_slot = s != &client_stream;

    if (host_slot && !hosting && !s->closing) stream_close(s);
    if (s->closing) {
        stream_close_now(s);
        return;
    }
    if (getSn_CR(s->sock)) return;
    status = getSn_SR(s->sock);

    if (status == SOCK_CLOSED) {
        clear_stream(s);
        if (host_slot) {
            if (hosting && lobby_open) {
                setSn_MR(s->sock, Sn_MR_TCP | Sn_MR_ND);
                setSn_PORT(s->sock, TCP_PORT);
                setSn_KPALVTR(s->sock, 1);
                setSn_CR(s->sock, Sn_CR_OPEN);
            }
        } else if (role == MULTIPLAYER_NET_ROLE_JOIN && !hosting) {
            setSn_MR(s->sock, Sn_MR_TCP | Sn_MR_ND);
            setSn_PORT(s->sock, CLIENT_PORT);
            setSn_KPALVTR(s->sock, 1);
            setSn_CR(s->sock, Sn_CR_OPEN);
        }
        return;
    }
    if (status == SOCK_INIT) {
        if (host_slot) {
            if (hosting && lobby_open) setSn_CR(s->sock, Sn_CR_LISTEN);
            else stream_close(s);
            return;
        }
        if (role != MULTIPLAYER_NET_ROLE_JOIN || hosting) {
            stream_close(s);
            return;
        }
        if ((int32_t)(now - retry_after) >= 0 &&
            (uint32_t)(now - lobby_seen) < LOBBY_FRESH_MS) {
            setSn_DIPR(s->sock, lobby_ip);
            setSn_DPORT(s->sock, TCP_PORT);
            setSn_CR(s->sock, Sn_CR_CONNECT);
            s->connecting = 1;
            s->connect_started = now;
            quiet_since = now;
        }
        return;
    }
    if (status == SOCK_LISTEN) {
        if (host_slot && !(hosting && lobby_open)) stream_close(s);
        return;
    }
    if (status != SOCK_ESTABLISHED) {
        if (status == SOCK_SYNSENT || status == SOCK_SYNRECV) {
            if (!s->connecting) {
                s->connecting = 1;
                s->connect_started = now;
            }
            if ((uint32_t)(now - s->connect_started) >= CONNECT_TIMEOUT ||
                (getSn_IR(s->sock) & Sn_IR_TIMEOUT)) {
                stream_close(s);
                retry_after = now + JOIN_RETRY_MS;
                quiet_since = now;
            }
        } else {
            stream_close(s);
            retry_after = now + JOIN_RETRY_MS;
            quiet_since = now;
        }
        return;
    }

    if (!s->established) {
        s->established = 1;
        s->connecting = 0;
    }
    if (!host_slot) {
        uint8_t remote[4];
        getSn_DIPR(s->sock, remote);
        if (memcmp(remote, lobby_ip, sizeof(remote)) != 0) {
            stream_close(s);
            return;
        }
    }

    flags = getSn_IR(s->sock);
    if (flags & Sn_IR_TIMEOUT) {
        stream_close(s);
        return;
    }
    if (s->tx_inflight && (flags & Sn_IR_SENDOK)) {
        setSn_IR(s->sock, Sn_IR_SENDOK);
        s->tx_inflight = 0;
        s->tx_length = 0;
    }
    if (s->tx_length && !s->tx_inflight && stable_size(Sn_TX_FSR(s->sock)) >= s->tx_length) {
        setSn_IR(s->sock, (Sn_IR_SENDOK | Sn_IR_TIMEOUT));
        wiz_send_data(s->sock, s->tx_buffer, s->tx_length);
        setSn_CR(s->sock, Sn_CR_SEND);
        s->tx_inflight = 1;
        return;
    }
    if (s->rx_length == 0 || s->rx_count < s->rx_length) {
        available = stable_size(Sn_RX_RSR(s->sock));
        if (available) {
            if (s->rx_header_count < 2) {
                count = 2 - s->rx_header_count;
                if (count > available) count = available;
                wiz_recv_data(s->sock, s->rx_header + s->rx_header_count, count);
                s->rx_header_count += count;
                if (s->rx_header_count == 2) {
                    s->rx_length = (uint16_t)(((uint16_t)s->rx_header[0] << 8) | s->rx_header[1]);
                    if (s->rx_length == 0 || s->rx_length > MULTIPLAYER_NET_MAX_MESSAGE) {
                        stream_close(s);
                        return;
                    }
                }
            } else {
                count = s->rx_length - s->rx_count;
                if (count > available) count = available;
                wiz_recv_data(s->sock, s->rx_buffer + s->rx_count, count);
                s->rx_count += count;
            }
            setSn_CR(s->sock, Sn_CR_RECV);
        }
    }
}

static void dhcp_ip_updated(void)
{
    uint8_t ip[4], sn[4], gw[4];

    getIPfromDHCP(ip);
    getSNfromDHCP(sn);
    getGWfromDHCP(gw);
    setSIPR(ip);
    setSUBR(sn);
    setGAR(gw);
    memcpy(local_ip, ip, sizeof(local_ip));
    drop_streams();
}

static void dhcp_ip_conflict(void)
{
    drop_streams();
}

static void use_static_address(void)
{
    wiz_NetInfo info = {0};

    DHCP_stop();
    dhcp_fallback = 1;
    address_ready = 1;
    memcpy(info.mac, local_mac, sizeof(info.mac));
    memcpy(info.ip, fallback_ip, sizeof(info.ip));
    info.sn[0] = 255;
    info.sn[1] = 255;
    info.dhcp = NETINFO_STATIC;
    memcpy(local_ip, info.ip, sizeof(info.ip));
    ctlnetwork(CN_SET_NETINFO, &info);
    drop_streams();
}

int multiplayer_net_init(void)
{
    const volatile uint8_t *id = (const volatile uint8_t *)UID_BASE;
    uint8_t zero_ip[4] = {0, 0, 0, 0};
    uint64_t hash = UINT64_C(14695981039346656037);
    unsigned int i;

    if (started) return MULTIPLAYER_NET_ERROR;
    if (stopping) {
        finish_stop();
        if (stopping) return MULTIPLAYER_NET_BUSY;
    }
    if (getVERSIONR() != 0x04 || getSn_CR(DISCOVERY_SOCKET) ||
        getSn_CR(DHCP_SOCKET))
        return MULTIPLAYER_NET_ERROR;
    for (i = 0; i < MULTIPLAYER_NET_SLOTS; i++)
        if (getSn_CR(host_stream[i].sock) || getSn_CR(client_stream.sock))
            return MULTIPLAYER_NET_ERROR;
    for (i = 0; i < sizeof(uid); i++) {
        uid[i] = id[i];
        hash = (hash ^ uid[i]) * UINT64_C(1099511628211);
    }
    local_mac[0] = 0x02;
    for (i = 1; i < sizeof(local_mac); i++) local_mac[i] = (uint8_t)(hash >> ((i - 1) * 8));
    fallback_ip[0] = 169;
    fallback_ip[1] = 254;
    fallback_ip[2] = (uint8_t)(1 + ((hash >> 40) % 254));
    fallback_ip[3] = (uint8_t)(1 + ((hash >> 24) % 254));
    memset(local_ip, 0, sizeof(local_ip));
    setSHAR(local_mac);
    setSUBR(zero_ip);
    setSn_CR(DISCOVERY_SOCKET, Sn_CR_CLOSE);
    setSn_CR(DHCP_SOCKET, Sn_CR_CLOSE);
    drop_streams();
    readdress_pending = 0;
    discovery_inflight = 0;
    rx_frames = 0;
    last_beacon = 0u - DISCOVERY_INTERVAL;
    address_ready = 0;
    dhcp_fallback = 0;
    dhcp_started = 0;
    reg_dhcp_cbfunc(NULL, dhcp_ip_updated, dhcp_ip_conflict);
    DHCP_init(DHCP_SOCKET, (uint8_t *)dhcp_buffer);
    started = 1;
    state = MULTIPLAYER_NET_DHCP;
    return MULTIPLAYER_NET_OK;
}

void multiplayer_net_poll(uint32_t now_ms)
{
    if (stopping) {
        finish_stop();
        return;
    }
    if (!started) return;

    if (!dhcp_fallback) {
        uint8_t result = DHCP_run();
        if (result == DHCP_IP_ASSIGN || result == DHCP_IP_LEASED) {
            getIPfromDHCP(local_ip);
            address_ready = 1;
        } else if (result == DHCP_FAILED) {
            use_static_address();
        }
        if (!address_ready) {
            if (!dhcp_started) {
                dhcp_started = 1;
                dhcp_started_ms = now_ms;
            } else if ((uint32_t)(now_ms - dhcp_started_ms) >= DHCP_TIMEOUT_MS) {
                use_static_address();
            }
            if (!address_ready) {
                state = MULTIPLAYER_NET_DHCP;
                return;
            }
        }
    }

    if (readdress_pending) {
        int closed = close_socket_if_ready(DISCOVERY_SOCKET);
        for (unsigned int i = 0; i < MULTIPLAYER_NET_SLOTS; i++)
            closed &= close_socket_if_ready(host_stream[i].sock);
        closed &= close_socket_if_ready(CLIENT_SOCKET);
        if (closed) {
            if (++local_ip[3] == 255) {
                local_ip[3] = 1;
                if (++local_ip[2] == 255) local_ip[2] = 1;
            }
            setSIPR(local_ip);
            discovery_inflight = 0;
            readdress_pending = 0;
            last_beacon = now_ms - DISCOVERY_INTERVAL;
        }
        state = MULTIPLAYER_NET_SCANNING;
        return;
    }
    if (!(getPHYCFGR() & PHYCFGR_LNK_ON)) {
        drop_streams();
        discovery_inflight = 0;
        close_socket_if_ready(DISCOVERY_SOCKET);
        for (unsigned int i = 0; i < MULTIPLAYER_NET_SLOTS; i++)
            close_socket_if_ready(host_stream[i].sock);
        close_socket_if_ready(CLIENT_SOCKET);
        state = MULTIPLAYER_NET_SCANNING;
        return;
    }
    for (unsigned int i = 0; i < 4 && !readdress_pending; i++) discovery_poll(now_ms);
    if (readdress_pending) {
        state = MULTIPLAYER_NET_SCANNING;
        return;
    }
    remote_lobby_state =
        remote_flags && (uint32_t)(now_ms - remote_seen) < LOBBY_FRESH_MS
            ? (remote_flags & BEACON_FLAG_INGAME) ? MULTIPLAYER_NET_LOBBY_INGAME
              : (remote_flags & BEACON_FLAG_FULL) ? MULTIPLAYER_NET_LOBBY_FULL
              : MULTIPLAYER_NET_LOBBY_NONE
            : MULTIPLAYER_NET_LOBBY_NONE;
    if (role == MULTIPLAYER_NET_ROLE_JOIN && !hosting &&
        !client_stream.established && !client_stream.connecting &&
        (uint32_t)(now_ms - quiet_since) >= HOST_GRACE_MS) {
        hosting = 1;
        lobby_open = 1;
    }
    for (unsigned int i = 0; i < MULTIPLAYER_NET_SLOTS; i++)
        stream_poll(&host_stream[i], now_ms);
    if (!hosting) stream_poll(&client_stream, now_ms);
    if (hosting) state = MULTIPLAYER_NET_HOSTING;
    else if (role == MULTIPLAYER_NET_ROLE_NONE) state = MULTIPLAYER_NET_IDLE;
    else if (client_stream.established) state = MULTIPLAYER_NET_CONNECTED;
    else if (client_stream.connecting) state = MULTIPLAYER_NET_CONNECTING;
    else state = MULTIPLAYER_NET_SCANNING;
}

void multiplayer_net_1ms_tick(void)
{
    if (++dhcp_tick_div >= 1000u) {
        dhcp_tick_div = 0;
        DHCP_time_handler();
    }
}

void multiplayer_net_stop(void)
{
    if (!started) return;
    DHCP_stop();
    close_all_streams();
    started = 0;
    state = MULTIPLAYER_NET_STOPPED;
    stopping = 1;
    finish_stop();
}

multiplayer_net_state multiplayer_net_get_state(void) { return state; }

void multiplayer_net_set_role(multiplayer_net_role new_role, uint32_t now_ms)
{
    role = (uint8_t)new_role;
    if (new_role == MULTIPLAYER_NET_ROLE_NONE) {
        drop_streams();
    } else {
        quiet_since = now_ms;
        lobby_seen = 0;
        retry_after = 0;
    }
}

void multiplayer_net_lock_lobby(void)
{
    lobby_open = 0;
}

multiplayer_net_lobby multiplayer_net_remote_lobby(void)
{
    return remote_lobby_state;
}

int multiplayer_net_host_connected(int slot)
{
    if (slot < 0 || slot >= MULTIPLAYER_NET_SLOTS) return 0;
    return host_stream[slot].established && !host_stream[slot].closing;
}

int multiplayer_net_host_send(int slot, const void *data, uint16_t length)
{
    stream *s;
    if (!started || !data || !length || length > MULTIPLAYER_NET_MAX_MESSAGE)
        return MULTIPLAYER_NET_ERROR;
    if (slot < 0 || slot >= MULTIPLAYER_NET_SLOTS) return MULTIPLAYER_NET_ERROR;
    s = &host_stream[slot];
    if (!s->established || s->closing) return MULTIPLAYER_NET_ERROR;
    if (s->tx_length) return MULTIPLAYER_NET_BUSY;
    s->tx_buffer[0] = (uint8_t)(length >> 8);
    s->tx_buffer[1] = (uint8_t)length;
    memcpy(s->tx_buffer + 2, data, length);
    s->tx_length = length + 2;
    return MULTIPLAYER_NET_OK;
}

int multiplayer_net_host_send_pending(int slot)
{
    if (slot < 0 || slot >= MULTIPLAYER_NET_SLOTS) return 0;
    return host_stream[slot].tx_length != 0;
}

void multiplayer_net_host_close(int slot)
{
    if (slot < 0 || slot >= MULTIPLAYER_NET_SLOTS) return;
    stream_close(&host_stream[slot]);
}

int multiplayer_net_host_receive(int slot, void *data, uint16_t capacity)
{
    stream *s;
    uint16_t length;
    if (!started || !data) return MULTIPLAYER_NET_ERROR;
    if (slot < 0 || slot >= MULTIPLAYER_NET_SLOTS) return MULTIPLAYER_NET_ERROR;
    s = &host_stream[slot];
    if (!s->rx_length || s->rx_count != s->rx_length) return MULTIPLAYER_NET_BUSY;
    if (capacity < s->rx_length) return MULTIPLAYER_NET_TOO_SMALL;
    length = s->rx_length;
    memcpy(data, s->rx_buffer, length);
    s->rx_length = 0;
    s->rx_count = 0;
    s->rx_header_count = 0;
    return length;
}

int multiplayer_net_client_send(const void *data, uint16_t length)
{
    if (!started || !data || !length || length > MULTIPLAYER_NET_MAX_MESSAGE)
        return MULTIPLAYER_NET_ERROR;
    if (!client_stream.established || client_stream.closing)
        return MULTIPLAYER_NET_ERROR;
    if (client_stream.tx_length) return MULTIPLAYER_NET_BUSY;
    client_stream.tx_buffer[0] = (uint8_t)(length >> 8);
    client_stream.tx_buffer[1] = (uint8_t)length;
    memcpy(client_stream.tx_buffer + 2, data, length);
    client_stream.tx_length = length + 2;
    return MULTIPLAYER_NET_OK;
}

int multiplayer_net_client_send_pending(void)
{
    return client_stream.tx_length != 0;
}

int multiplayer_net_client_receive(void *data, uint16_t capacity)
{
    uint16_t length;
    if (!started || !data) return MULTIPLAYER_NET_ERROR;
    if (!client_stream.rx_length || client_stream.rx_count != client_stream.rx_length)
        return MULTIPLAYER_NET_BUSY;
    if (capacity < client_stream.rx_length) return MULTIPLAYER_NET_TOO_SMALL;
    length = client_stream.rx_length;
    memcpy(data, client_stream.rx_buffer, length);
    client_stream.rx_length = 0;
    client_stream.rx_count = 0;
    client_stream.rx_header_count = 0;
    return length;
}

void multiplayer_net_stats(uint32_t *rx, uint32_t *beacons, uint32_t *shifted,
                           uint32_t *valid)
{
    if (rx) *rx = rx_frames;
    if (beacons) *beacons = beacon_frames;
    if (shifted) *shifted = shifted_frames;
    if (valid) *valid = valid_frames;
}
