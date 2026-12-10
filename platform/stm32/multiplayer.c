#include "multiplayer.h"

#include <string.h>

#include "bomber.h"
#include "main.h"
#include "multiplayer_net.h"

#define STATUS_INTERVAL 200u
#define GAME_STATUS_INTERVAL 64u
#define PEER_SILENCE_MS 2000u
#define RECONNECT_MS 15000u
#define REJECT_MS 1500u
#define SNAPSHOT_DATA 480u

enum { MSG_STATUS = 1, MSG_SNAPSHOT = 2 };
typedef enum {
    IDLE, SCAN, HOST_LOBBY, HOST_GAME, CLIENT_LOBBY, CLIENT_GAME, REJECTED
} Phase;
#define HOST_SLOTS ((int)MULTIPLAYER_NET_SLOTS)

typedef struct {
    uint8_t joined, index, remote_held, remote_pressed, rejecting;
    uint32_t last_status, last_received;
    uint16_t snap_done;
} slot_t;

static Phase phase;
static slot_t slots[HOST_SLOTS];
static uint8_t reconnecting, have_snapshot, local_pressed, blob_fresh;
static uint32_t session, reject_until, last_received, last_status, disconnected_at;
static uint16_t tx_offset, rx_offset;
static Game tx_game, rx_game;

static uint8_t buttons(const uint8_t *values) {
    uint8_t result = 0;
    for (int i = 0; i < BTN_COUNT; i++)
        if (values[i]) result |= (uint8_t)(1u << i);
    return result;
}

static void apply_buttons(uint8_t *values, uint8_t bits) {
    for (int i = 0; i < BTN_COUNT; i++) values[i] = (bits >> i) & 1u;
}

static void put32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static uint32_t get32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static void game_net_append(char *line, int *pos, const char *label, uint32_t value) {
    char digits[10];
    int n = 0;
    while (*label && *pos < 40) line[(*pos)++] = *label++;
    if (!value) {
        if (*pos < 40) line[(*pos)++] = '0';
        return;
    }
    while (value && n < 10) {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    }
    while (n && *pos < 40) line[(*pos)++] = digits[--n];
}

static void reset_session(void) {
    memset(slots, 0, sizeof slots);
    session = 0;
    have_snapshot = 0;
    reconnecting = 0;
    local_pressed = 0;
    tx_offset = 0;
    rx_offset = 0;
    blob_fresh = 0;
}

static void go_idle(void) {
    phase = IDLE;
    reset_session();
    multiplayer_net_set_role(MULTIPLAYER_NET_ROLE_NONE, 0);
    game_net_menu();
    game_net_note("");
}

static void go_scan(uint32_t now) {
    phase = SCAN;
    reset_session();
    multiplayer_net_set_role(MULTIPLAYER_NET_ROLE_JOIN, now);
    game_net_wait();
    game_net_note("");
}

static int joined_count(void) {
    int count = 0;
    for (int i = 0; i < HOST_SLOTS; i++)
        if (slots[i].joined) count++;
    return count;
}

static void assign_indices(void) {
    int next = 1;
    for (int i = 0; i < HOST_SLOTS; i++)
        slots[i].index = slots[i].joined ? (uint8_t)next++ : 0;
}

static void host_note(void) {
    char line[21];
    unsigned total = (unsigned)joined_count() + 1;
    int pos = 0;
    if (total >= 10) line[pos++] = (char)('0' + total / 10);
    line[pos++] = (char)('0' + total % 10);
    memcpy(line + pos, " OF 4 PLAYERS", 14);
    game_net_note(line);
}

static void client_note(int index) {
    char line[17];
    memcpy(line, "YOU ARE PLAYER ", 15);
    line[15] = (char)('0' + index);
    line[16] = '\0';
    game_net_note(line);
}

static void become_host(uint32_t now) {
    session = HAL_GetUIDw0() ^ HAL_GetUIDw1() ^ HAL_GetUIDw2() ^ now;
    if (!session) session = 1;
    phase = HOST_LOBBY;
    assign_indices();
    game_net_host();
    host_note();
}

static void host_start_game(void) {
    multiplayer_net_lock_lobby();
    phase = HOST_GAME;
    assign_indices();
    game_net_start(joined_count() + 1);
}

static void client_reject(uint32_t now) {
    phase = REJECTED;
    reject_until = now + REJECT_MS;
    multiplayer_net_set_role(MULTIPLAYER_NET_ROLE_NONE, now);
    game_net_note("GAME IN PROGRESS");
}

static void scan_note(multiplayer_net_state net_state) {
    char line[41];
    int pos = 0;
    static const char *const base[] = {"SCANNING", "CONNECTING", "LINKED"};
    const char *text = net_state == MULTIPLAYER_NET_CONNECTED ? base[2]
                       : net_state == MULTIPLAYER_NET_CONNECTING ? base[1]
                                                                  : base[0];
    uint32_t rx, beacons, shifted, valid;

    if (multiplayer_net_remote_lobby() == MULTIPLAYER_NET_LOBBY_INGAME) {
        game_net_note("GAME IN PROGRESS");
        return;
    }
    if (multiplayer_net_remote_lobby() == MULTIPLAYER_NET_LOBBY_FULL) {
        game_net_note("LOBBY FULL");
        return;
    }
    while (*text) line[pos++] = *text++;
    multiplayer_net_stats(&rx, &beacons, &shifted, &valid);
    game_net_append(line, &pos, " R", rx);
    game_net_append(line, &pos, " B", beacons);
    game_net_append(line, &pos, " D", shifted);
    game_net_append(line, &pos, " V", valid);
    line[pos] = '\0';
    game_net_note(line);
}

static void send_host_status(int i, uint32_t now) {
    uint8_t packet[11] = {MSG_STATUS, (uint8_t)phase, 0, 0, 0, 0, 0, 0, 1,
                          (uint8_t)(sizeof(Game) >> 8), (uint8_t)sizeof(Game)};
    packet[2] = (uint8_t)(joined_count() + 1);
    packet[3] = slots[i].index;
    put32(packet + 4, session);
    if (multiplayer_net_host_send(i, packet, sizeof packet) == MULTIPLAYER_NET_OK)
        slots[i].last_status = now;
}

static void send_reject(int i) {
    uint8_t packet[11] = {MSG_STATUS, REJECTED, 0, 0, 0, 0, 0, 0, 1,
                          (uint8_t)(sizeof(Game) >> 8), (uint8_t)sizeof(Game)};
    put32(packet + 4, session);
    if (multiplayer_net_host_send(i, packet, sizeof packet) == MULTIPLAYER_NET_OK)
        slots[i].rejecting = 1;
}

static void send_client_status(const Input *input, uint32_t now) {
    uint8_t packet[11] = {MSG_STATUS, (uint8_t)phase, 0, 0, 0, 0, 0, 0, 1,
                          (uint8_t)(sizeof(Game) >> 8), (uint8_t)sizeof(Game)};
    if (phase == CLIENT_GAME && !reconnecting) {
        packet[2] = buttons(input->held[0]);
        packet[3] = local_pressed;
    }
    put32(packet + 4, session);
    if (multiplayer_net_client_send(packet, sizeof packet) == MULTIPLAYER_NET_OK) {
        if (phase == CLIENT_GAME && !reconnecting) local_pressed = 0;
        last_status = now;
    }
}

static void host_receive(int i, const uint8_t *packet, int length, uint32_t now) {
    if (packet[0] != MSG_STATUS || length != 11 || packet[8] != 1 ||
        (((unsigned)packet[9] << 8) | packet[10]) != sizeof(Game))
        return;
    slots[i].last_received = now;
    if (phase == HOST_GAME && slots[i].joined) {
        slots[i].remote_held = packet[2];
        slots[i].remote_pressed |= packet[3];
    }
}

static void client_receive(const uint8_t *packet, int length, uint32_t now) {
    Phase peer;
    uint32_t peer_session;

    if (packet[0] != MSG_STATUS || length != 11 || packet[8] != 1 ||
        (((unsigned)packet[9] << 8) | packet[10]) != sizeof(Game))
        return;
    peer = (Phase)packet[1];
    peer_session = get32(packet + 4);
    if (peer > REJECTED) return;

    if (peer == REJECTED) {
        if (phase == SCAN || phase == CLIENT_LOBBY) client_reject(now);
        return;
    }
    if (peer == IDLE) {
        if (phase == CLIENT_LOBBY || phase == CLIENT_GAME) go_scan(now);
        return;
    }
    if (peer == HOST_LOBBY) {
        if ((phase == SCAN || phase == CLIENT_LOBBY) && peer_session) {
            session = peer_session;
            phase = CLIENT_LOBBY;
            reconnecting = 0;
            game_net_wait();
            client_note(packet[3]);
            last_received = now;
        }
        return;
    }
    if (peer == HOST_GAME && peer_session == session &&
        (phase == CLIENT_LOBBY || phase == CLIENT_GAME)) {
        last_received = now;
        if (phase == CLIENT_LOBBY) phase = CLIENT_GAME;
    }
}

static int valid_player(const Player *player) {
    return player->x >= TILE / 2 && player->x < GAME_W - TILE / 2 &&
           player->y >= TILE / 2 && player->y < ROWS * TILE - TILE / 2 &&
           (player->alive == 0 || player->alive == 1) &&
           player->move_timer >= 0 && player->move_timer <= 15;
}

static int valid_snapshot(const Game *state) {
    if ((state->state != ST_PLAY && state->state != ST_RESULT) ||
        state->player_count < 1 || state->player_count > MAX_PLAYERS)
        return 0;
    for (int i = 0; i < state->player_count; i++) {
        if (state->lives[i] < 0 || state->lives[i] > START_LIVES ||
            !valid_player(&state->players[i]))
            return 0;
    }
    if (state->winner < 0 || state->winner > state->player_count ||
        state->anim_ticks < 0)
        return 0;
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++)
            if (state->tiles[y][x] < T_EMPTY || state->tiles[y][x] > T_SOFT)
                return 0;
    return 1;
}

static void receive_snapshot(const uint8_t *packet, int length) {
    uint16_t offset;
    unsigned count;

    if (phase != CLIENT_GAME || reconnecting || length < 8 ||
        get32(packet + 1) != session)
        return;
    offset = (uint16_t)(((uint16_t)packet[5] << 8) | packet[6]);
    count = (unsigned)length - 7u;
    if (offset == 0) rx_offset = 0;
    if (offset != rx_offset || count > sizeof(rx_game) - rx_offset) {
        rx_offset = 0;
        return;
    }
    memcpy((uint8_t *)&rx_game + rx_offset, packet + 7, count);
    rx_offset += (uint16_t)count;
    if (rx_offset == sizeof(rx_game)) {
        rx_offset = 0;
        if (valid_snapshot(&rx_game)) {
            game_net_set_state(&rx_game);
            have_snapshot = 1;
        }
    }
}

static void send_snapshots(void) {
    unsigned next;
    int active = 0;

    if (!blob_fresh) {
        tx_game = *game_state();
        blob_fresh = 1;
    }
    for (int i = 0; i < HOST_SLOTS; i++) {
        if (!slots[i].joined || !multiplayer_net_host_connected(i)) continue;
        active++;
        if (!multiplayer_net_host_send_pending(i) && slots[i].snap_done == tx_offset) {
            uint8_t packet[SNAPSHOT_DATA + 7];
            unsigned count = sizeof(Game) - tx_offset;
            if (count > SNAPSHOT_DATA) count = SNAPSHOT_DATA;
            packet[0] = MSG_SNAPSHOT;
            put32(packet + 1, session);
            packet[5] = (uint8_t)(tx_offset >> 8);
            packet[6] = (uint8_t)tx_offset;
            memcpy(packet + 7, (const uint8_t *)&tx_game + tx_offset, count);
            if (multiplayer_net_host_send(i, packet, (uint16_t)(count + 7)) ==
                MULTIPLAYER_NET_OK)
                slots[i].snap_done = (uint16_t)(tx_offset + count);
        }
    }
    if (!active) return;
    next = tx_offset + SNAPSHOT_DATA;
    if (next > sizeof(Game)) next = (unsigned)sizeof(Game);
    for (int i = 0; i < HOST_SLOTS; i++) {
        if (!slots[i].joined || !multiplayer_net_host_connected(i)) continue;
        if (slots[i].snap_done < next) return;
    }
    tx_offset = (uint16_t)(next == sizeof(Game) ? 0 : next);
    if (tx_offset == 0) blob_fresh = 0;
}

void multiplayer_init(void) {
    game_net_enable(multiplayer_net_init() == MULTIPLAYER_NET_OK);
}

int multiplayer_update(Input *input, uint32_t now) {
    uint8_t packet[MULTIPLAYER_NET_MAX_MESSAGE];
    multiplayer_net_state net_state;
    int connected, length;

    multiplayer_net_poll(now);
    net_state = multiplayer_net_get_state();
    connected = net_state == MULTIPLAYER_NET_CONNECTED;

    if (phase == IDLE && game_state()->state == ST_NET_WAIT) go_scan(now);
    if (phase == CLIENT_GAME && !reconnecting)
        local_pressed |= buttons(input->pressed[0]);

    switch (phase) {
    case IDLE:
        break;

    case SCAN:
        if (net_state == MULTIPLAYER_NET_HOSTING) {
            become_host(now);
            break;
        }
        scan_note(net_state);
        if (input->pressed[0][BTN_B]) {
            go_idle();
            break;
        }
        break;

    case HOST_LOBBY:
    case HOST_GAME:
        for (int i = 0; i < HOST_SLOTS; i++) {
            int established = multiplayer_net_host_connected(i);
            if (established && !slots[i].joined && !slots[i].rejecting) {
                if (phase == HOST_LOBBY) {
                    slots[i].joined = 1;
                    slots[i].last_received = now;
                    slots[i].last_status = now - STATUS_INTERVAL;
                    assign_indices();
                    host_note();
                } else {
                    send_reject(i);
                }
            }
            if (slots[i].joined &&
                (!established || (uint32_t)(now - slots[i].last_received) >=
                                     PEER_SILENCE_MS)) {
                multiplayer_net_host_close(i);
                slots[i].joined = 0;
                assign_indices();
                host_note();
            }
            if (slots[i].rejecting && !multiplayer_net_host_send_pending(i)) {
                multiplayer_net_host_close(i);
                slots[i].rejecting = 0;
            }
            while ((length = multiplayer_net_host_receive(i, packet, sizeof packet)) > 0)
                host_receive(i, packet, length, now);
            if (established && slots[i].joined &&
                (uint32_t)(now - slots[i].last_status) >= STATUS_INTERVAL &&
                !multiplayer_net_host_send_pending(i))
                send_host_status(i, now);
        }
        if (net_state != MULTIPLAYER_NET_HOSTING) {
            go_idle();
            break;
        }
        if (phase == HOST_GAME && game_state()->state == ST_MENU) {
            go_idle();
            break;
        }
        if (phase == HOST_LOBBY) {
            if (input->pressed[0][BTN_START]) host_start_game();
            else if (input->pressed[0][BTN_B]) go_idle();
        }
        break;

    case CLIENT_LOBBY:
    case CLIENT_GAME:
        if (!connected || (uint32_t)(now - last_received) >= PEER_SILENCE_MS) {
            if (phase == CLIENT_GAME) {
                if (!reconnecting) {
                    reconnecting = 1;
                    disconnected_at = now;
                    game_net_reconnect();
                }
            } else {
                go_scan(now);
                break;
            }
        }
        if (reconnecting) {
            if (connected && (int32_t)(now - last_received) < PEER_SILENCE_MS) {
                reconnecting = 0;
                game_net_resume();
            } else if (input->pressed[0][BTN_START] || input->pressed[0][BTN_B] ||
                       (uint32_t)(now - disconnected_at) >= RECONNECT_MS) {
                go_idle();
                break;
            }
        } else if (phase == CLIENT_GAME && have_snapshot &&
                   game_state()->state == ST_RESULT &&
                   input->pressed[0][BTN_START]) {
            go_idle();
            break;
        } else if (phase == CLIENT_LOBBY && input->pressed[0][BTN_B]) {
            go_idle();
            break;
        }
        while (connected &&
               (length = multiplayer_net_client_receive(packet, sizeof packet)) > 0) {
            if (packet[0] == MSG_STATUS && length == 11 && packet[8] == 1 &&
                (((unsigned)packet[9] << 8) | packet[10]) == sizeof(Game))
                client_receive(packet, length, now);
            else if (packet[0] == MSG_SNAPSHOT) receive_snapshot(packet, length);
        }
        if (!multiplayer_net_client_send_pending()) {
            uint32_t interval =
                phase == CLIENT_GAME && !reconnecting ? GAME_STATUS_INTERVAL
                                                      : STATUS_INTERVAL;
            if ((uint32_t)(now - last_status) >= interval)
                send_client_status(input, now);
        }
        break;

    case REJECTED:
        if (input->pressed[0][BTN_START] || input->pressed[0][BTN_B] ||
            (int32_t)(now - reject_until) >= 0)
            go_idle();
        break;
    }

    if (phase != HOST_GAME) return 1;

    send_snapshots();
    int count = game_state()->player_count;
    for (int p = 1; p < count && p <= HOST_SLOTS; p++) {
        memset(input->held[p], 0, BTN_COUNT);
        memset(input->pressed[p], 0, BTN_COUNT);
    }
    for (int i = 0; i < HOST_SLOTS; i++) {
        int p = slots[i].index;
        if (!slots[i].joined || p < 1 || p >= count) continue;
        apply_buttons(input->held[p], slots[i].remote_held);
        for (int b = 0; b < BTN_COUNT; b++)
            input->pressed[p][b] |= (slots[i].remote_pressed >> b) & 1u;
        slots[i].remote_pressed = 0;
    }
    return 0;
}
