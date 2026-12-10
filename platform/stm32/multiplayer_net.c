#include "multiplayer_net.h"

#include <string.h>

#include "dhcp.h"
#include "stm32f4xx.h"
#include "wizchip_conf.h"

#define DISCOVERY_SOCKET 0u
#define TCP_SOCKET 1u
#define DHCP_SOCKET 2u
#define TCP_PORT 42377u
#define CLIENT_PORT 42378u
#define DISCOVERY_INTERVAL 500u
#define PEER_TIMEOUT 8000u
#define CONNECT_TIMEOUT 6000u
#define DISCOVERY_SEND_TIMEOUT 2000u
#define BEACON_FRAME_SIZE 60u
#define BEACON_DATA_SIZE 34u
/* Must match RIP_MSG_SIZE in dhcp.c. */
#define DHCP_BUFFER_SIZE (236u + 312u)
#define DHCP_TIMEOUT_MS 60000u

static const uint8_t beacon_magic[4] = {'S', 'M', 'I', 2};
static const uint8_t broadcast_mac[6] = {255, 255, 255, 255, 255, 255};
static uint8_t uid[12], local_mac[6], local_ip[4], peer_uid[12], peer_ip[4];
static uint8_t fallback_ip[4];
static uint32_t dhcp_buffer[(DHCP_BUFFER_SIZE + 3u) / 4u];
static uint8_t address_ready, dhcp_fallback;
static uint8_t dhcp_started;
static uint32_t dhcp_started_ms;
static uint32_t dhcp_tick_div;
static uint8_t tx_buffer[MULTIPLAYER_NET_MAX_MESSAGE + 2];
static uint8_t rx_buffer[MULTIPLAYER_NET_MAX_MESSAGE];
static uint8_t rx_header[2];
static uint16_t tx_length, rx_length, rx_count;
static uint8_t rx_header_count, tx_inflight, discovery_inflight, have_peer;
static uint8_t tcp_connecting, tcp_connected, started, stopping, readdress_pending;
static uint8_t tcp_close_requested;
static uint16_t tcp_port, discovery_length;
static uint8_t discovery_frame[1514];
static uint32_t last_beacon, last_peer, discovery_started, connect_started, generation;
static uint32_t rx_frames, beacon_frames, shifted_frames, valid_frames;
static multiplayer_net_state state;

static uint16_t stable_size(uint32_t address)
{
    uint16_t a, b;
    a = (uint16_t)((uint16_t)WIZCHIP_READ(address) << 8);
    a |= WIZCHIP_READ(WIZCHIP_OFFSET_INC(address, 1));
    b = (uint16_t)((uint16_t)WIZCHIP_READ(address) << 8);
    b |= WIZCHIP_READ(WIZCHIP_OFFSET_INC(address, 1));
    return a == b ? a : 0;
}

static void clear_connection(void)
{
    if (tcp_connected) generation++;
    tcp_connected = 0;
    tcp_connecting = 0;
    tx_length = 0;
    tx_inflight = 0;
    rx_header_count = 0;
    rx_length = 0;
    rx_count = 0;
}

static void request_tcp_close(void)
{
    clear_connection();
    tcp_close_requested = 1;
}

static void close_tcp(void)
{
    clear_connection();
    tcp_close_requested = 0;
    setSn_CR(TCP_SOCKET, Sn_CR_CLOSE);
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
    int udp_closed = close_socket_if_ready(DISCOVERY_SOCKET);
    int tcp_closed = close_socket_if_ready(TCP_SOCKET);
    int dhcp_closed = close_socket_if_ready(DHCP_SOCKET);
    if (udp_closed && tcp_closed && dhcp_closed) stopping = 0;
}

static int usable_ip(const uint8_t *ip)
{
    if ((ip[0] == 0 && ip[1] == 0 && ip[2] == 0 && ip[3] == 0) ||
        (ip[0] == 255 && ip[1] == 255 && ip[2] == 255 && ip[3] == 255) ||
        (ip[0] & 0xF0) == 0xE0)
        return 0;
    return 1;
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
            valid_frames++;
            if (memcmp(frame + 30, local_ip, sizeof(local_ip)) == 0) {
                have_peer = 0;
                request_tcp_close();
                if (memcmp(uid, frame + 18, sizeof(uid)) > 0) readdress_pending = 1;
            } else if (!have_peer || memcmp(peer_uid, frame + 18, sizeof(uid)) == 0) {
                if (have_peer && memcmp(peer_ip, frame + 30, sizeof(peer_ip)) != 0)
                    request_tcp_close();
                memcpy(peer_uid, frame + 18, sizeof(peer_uid));
                memcpy(peer_ip, frame + 30, sizeof(peer_ip));
                have_peer = 1;
                last_peer = now;
            }
        }
    }
}

static void tcp_poll(uint32_t now)
{
    uint8_t status, flags, remote[4];
    uint16_t available, count;
    int client = have_peer && memcmp(uid, peer_uid, sizeof(uid)) < 0;

    if (getSn_CR(TCP_SOCKET)) return;
    status = getSn_SR(TCP_SOCKET);
    if (tcp_close_requested) {
        if (status != SOCK_CLOSED) close_tcp();
        else {
            clear_connection();
            tcp_close_requested = 0;
        }
        return;
    }
    if (status == SOCK_CLOSED) {
        clear_connection();
        setSn_IR(TCP_SOCKET, 0xff);
        setSn_MR(TCP_SOCKET, Sn_MR_TCP | Sn_MR_ND);
        tcp_port = client ? CLIENT_PORT : TCP_PORT;
        setSn_PORT(TCP_SOCKET, tcp_port);
        setSn_KPALVTR(TCP_SOCKET, 1);
        setSn_CR(TCP_SOCKET, Sn_CR_OPEN);
        return;
    }
    if (status == SOCK_INIT) {
        if (tcp_port != (client ? CLIENT_PORT : TCP_PORT)) {
            close_tcp();
            return;
        }
        if (client) {
            setSn_DIPR(TCP_SOCKET, peer_ip);
            setSn_DPORT(TCP_SOCKET, TCP_PORT);
            setSn_CR(TCP_SOCKET, Sn_CR_CONNECT);
            tcp_connecting = 1;
            connect_started = now;
        } else {
            setSn_CR(TCP_SOCKET, Sn_CR_LISTEN);
        }
        return;
    }
    if (status == SOCK_LISTEN) {
        if (client) close_tcp();
        return;
    }
    if (status != SOCK_ESTABLISHED) {
        if (status == SOCK_SYNSENT || status == SOCK_SYNRECV) {
            if (!tcp_connecting) {
                tcp_connecting = 1;
                connect_started = now;
            }
            if ((uint32_t)(now - connect_started) >= CONNECT_TIMEOUT ||
                (getSn_IR(TCP_SOCKET) & Sn_IR_TIMEOUT)) close_tcp();
        } else {
            close_tcp();
        }
        return;
    }
    if (!have_peer) {
        if (!tcp_connecting) {
            tcp_connecting = 1;
            connect_started = now;
        } else if ((uint32_t)(now - connect_started) >= CONNECT_TIMEOUT) close_tcp();
        return;
    }
    getSn_DIPR(TCP_SOCKET, remote);
    if (memcmp(remote, peer_ip, sizeof(remote)) != 0) {
        close_tcp();
        return;
    }
    if (!tcp_connected) {
        tcp_connected = 1;
        tcp_connecting = 0;
        generation++;
    }

    flags = getSn_IR(TCP_SOCKET);
    if (flags & Sn_IR_TIMEOUT) {
        close_tcp();
        return;
    }
    if (tx_inflight && (flags & Sn_IR_SENDOK)) {
        setSn_IR(TCP_SOCKET, Sn_IR_SENDOK);
        tx_inflight = 0;
        tx_length = 0;
    }
    if (tx_length && !tx_inflight && stable_size(Sn_TX_FSR(TCP_SOCKET)) >= tx_length) {
        setSn_IR(TCP_SOCKET, (Sn_IR_SENDOK | Sn_IR_TIMEOUT));
        wiz_send_data(TCP_SOCKET, tx_buffer, tx_length);
        setSn_CR(TCP_SOCKET, Sn_CR_SEND);
        tx_inflight = 1;
        return;
    }
    if (rx_length == 0 || rx_count < rx_length) {
        available = stable_size(Sn_RX_RSR(TCP_SOCKET));
        if (available) {
            if (rx_header_count < 2) {
                count = 2 - rx_header_count;
                if (count > available) count = available;
                wiz_recv_data(TCP_SOCKET, rx_header + rx_header_count, count);
                rx_header_count += count;
                if (rx_header_count == 2) {
                    rx_length = (uint16_t)(((uint16_t)rx_header[0] << 8) | rx_header[1]);
                    if (rx_length == 0 || rx_length > MULTIPLAYER_NET_MAX_MESSAGE) {
                        close_tcp();
                        return;
                    }
                }
            } else {
                count = rx_length - rx_count;
                if (count > available) count = available;
                wiz_recv_data(TCP_SOCKET, rx_buffer + rx_count, count);
                rx_count += count;
            }
            setSn_CR(TCP_SOCKET, Sn_CR_RECV);
            return;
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
    have_peer = 0;
    request_tcp_close();
}

static void dhcp_ip_conflict(void)
{
    have_peer = 0;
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
    memcpy(local_ip, info.ip, sizeof(local_ip));
    ctlnetwork(CN_SET_NETINFO, &info);
    have_peer = 0;
    request_tcp_close();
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
    if (getVERSIONR() != 0x04 || getSn_CR(DISCOVERY_SOCKET) || getSn_CR(TCP_SOCKET) ||
        getSn_CR(DHCP_SOCKET))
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
    setSn_CR(TCP_SOCKET, Sn_CR_CLOSE);
    setSn_CR(DHCP_SOCKET, Sn_CR_CLOSE);
    have_peer = 0;
    readdress_pending = 0;
    discovery_inflight = 0;
    tcp_close_requested = 0;
    rx_frames = 0;
    clear_connection();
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
        int discovery_closed = close_socket_if_ready(DISCOVERY_SOCKET);
        int tcp_closed = close_socket_if_ready(TCP_SOCKET);
        if (discovery_closed && tcp_closed) {
            if (++local_ip[3] == 255) {
                local_ip[3] = 1;
                if (++local_ip[2] == 255) local_ip[2] = 1;
            }
            setSIPR(local_ip);
            discovery_inflight = 0;
            tcp_close_requested = 0;
            readdress_pending = 0;
            last_beacon = now_ms - DISCOVERY_INTERVAL;
        }
        state = MULTIPLAYER_NET_DISCOVERING;
        return;
    }
    if (!(getPHYCFGR() & PHYCFGR_LNK_ON)) {
        have_peer = 0;
        discovery_inflight = 0;
        request_tcp_close();
        close_socket_if_ready(DISCOVERY_SOCKET);
        close_socket_if_ready(TCP_SOCKET);
        state = MULTIPLAYER_NET_DISCOVERING;
        return;
    }
    if (have_peer && (uint32_t)(now_ms - last_peer) >= PEER_TIMEOUT) {
        have_peer = 0;
        request_tcp_close();
    }
    for (unsigned int i = 0; i < 4 && !readdress_pending; i++) discovery_poll(now_ms);
    if (!readdress_pending) tcp_poll(now_ms);
    if (tcp_connected) state = MULTIPLAYER_NET_CONNECTED;
    else if (have_peer) state = MULTIPLAYER_NET_CONNECTING;
    else state = MULTIPLAYER_NET_DISCOVERING;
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
    clear_connection();
    started = 0;
    have_peer = 0;
    state = MULTIPLAYER_NET_STOPPED;
    stopping = 1;
    finish_stop();
}

multiplayer_net_state multiplayer_net_get_state(void) { return state; }
uint32_t multiplayer_net_frames(void) { return rx_frames; }

void multiplayer_net_stats(uint32_t *rx, uint32_t *beacons, uint32_t *shifted,
                           uint32_t *valid)
{
    if (rx) *rx = rx_frames;
    if (beacons) *beacons = beacon_frames;
    if (shifted) *shifted = shifted_frames;
    if (valid) *valid = valid_frames;
}
uint32_t multiplayer_net_generation(void) { return generation; }
void multiplayer_net_local_ip(uint8_t ip[4]) { if (ip) memcpy(ip, local_ip, sizeof(local_ip)); }
int multiplayer_net_peer_ip(uint8_t ip[4])
{
    if (!ip || !have_peer) return MULTIPLAYER_NET_ERROR;
    memcpy(ip, peer_ip, sizeof(peer_ip));
    return MULTIPLAYER_NET_OK;
}

int multiplayer_net_compare_peer(void)
{
    int comparison;
    if (!have_peer) return 0;
    comparison = memcmp(uid, peer_uid, sizeof(uid));
    return comparison < 0 ? -1 : comparison > 0 ? 1 : 0;
}

int multiplayer_net_send(const void *data, uint16_t length)
{
    if (!started || !tcp_connected || !data || !length || length > MULTIPLAYER_NET_MAX_MESSAGE)
        return MULTIPLAYER_NET_ERROR;
    if (tx_length) return MULTIPLAYER_NET_BUSY;
    tx_buffer[0] = (uint8_t)(length >> 8);
    tx_buffer[1] = (uint8_t)length;
    memcpy(tx_buffer + 2, data, length);
    tx_length = length + 2;
    return MULTIPLAYER_NET_OK;
}

int multiplayer_net_send_pending(void) { return tx_length != 0; }

int multiplayer_net_receive(void *data, uint16_t capacity)
{
    uint16_t length;
    if (!started || !data) return MULTIPLAYER_NET_ERROR;
    if (!rx_length || rx_count != rx_length) return MULTIPLAYER_NET_BUSY;
    if (capacity < rx_length) return MULTIPLAYER_NET_TOO_SMALL;
    length = rx_length;
    memcpy(data, rx_buffer, length);
    rx_length = 0;
    rx_count = 0;
    rx_header_count = 0;
    return length;
}
