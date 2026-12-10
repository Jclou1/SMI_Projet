#include "multiplayer.h"

#include <string.h>

#include "bomber.h"
#include "main.h"
#include "multiplayer_net.h"

#define STATUS_INTERVAL 200u
#define PEER_SILENCE_MS 2000u
#define RECONNECT_MS 15000u
#define REJECT_MS 1000u
#define SNAPSHOT_DATA 480u

enum { MSG_STATUS = 1, MSG_SNAPSHOT = 2 };
typedef enum { IDLE, OFFER, PROMPT, ACCEPTED, HOST, CLIENT, REJECTED } Phase;

static Phase phase;
static uint8_t collision, reconnecting, peer_in_game, have_snapshot;
static uint8_t remote_held, remote_pressed, local_pressed;
static uint32_t session, reject_session, last_status, last_received, disconnected_at, reject_until;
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

static void leave_game(uint32_t now, int reject) {
    phase = reject ? REJECTED : IDLE;
    reject_session = session;
    reject_until = now + REJECT_MS;
    reconnecting = 0;
    peer_in_game = 0;
    collision = 0;
    have_snapshot = 0;
    remote_held = remote_pressed = local_pressed = 0;
    session = 0;
    tx_offset = rx_offset = 0;
    game_net_menu();
    last_status = now - STATUS_INTERVAL;
}

static void begin_host(uint32_t now) {
    session = HAL_GetUIDw0() ^ HAL_GetUIDw1() ^ HAL_GetUIDw2() ^ now;
    if (!session) session = 1;
    phase = HOST;
    peer_in_game = 0;
    tx_offset = 0;
    game_net_start();
    last_status = now - STATUS_INTERVAL;
}

static void status_received(const uint8_t *packet, uint32_t now) {
    Phase peer = (Phase)packet[1];
    uint32_t peer_session = get32(packet + 4);
    if (peer > REJECTED) return;
    if ((phase != HOST && phase != CLIENT) ||
        ((peer == HOST || peer == CLIENT) && peer_session == session))
        last_received = now;

    if (peer == REJECTED) {
        if (phase == OFFER || phase == PROMPT || phase == ACCEPTED ||
            ((phase == HOST || phase == CLIENT) && peer_session == session))
            leave_game(now, 0);
        return;
    }
    if (peer == OFFER) {
        if (phase == IDLE) {
            if (game_state()->state == ST_MENU) {
                phase = PROMPT;
                collision = 0;
                game_net_invite();
            } else {
                phase = REJECTED;
                reject_until = now + REJECT_MS;
                last_status = now - STATUS_INTERVAL;
            }
        } else if (phase == OFFER) {
            collision = 1;
            phase = PROMPT;
            game_net_invite();
        }
        return;
    }
    if (phase == OFFER && peer == ACCEPTED) {
        begin_host(now);
        return;
    }
    if (phase == ACCEPTED && collision && peer == ACCEPTED) {
        if (multiplayer_net_compare_peer() < 0) begin_host(now);
        return;
    }
    if (phase == ACCEPTED && peer == HOST && peer_session) {
        session = peer_session;
        phase = CLIENT;
        peer_in_game = 1;
        last_status = now - STATUS_INTERVAL;
        return;
    }
    if ((phase == HOST && peer == CLIENT) || (phase == CLIENT && peer == HOST)) {
        if (peer_session != session) return;
        peer_in_game = 1;
        if (phase == HOST) {
            remote_held = packet[2];
            remote_pressed |= packet[3];
        }
        if (reconnecting) {
            reconnecting = 0;
            game_net_resume();
            tx_offset = rx_offset = 0;
        }
        return;
    }
    if ((phase == HOST || phase == CLIENT) && peer_in_game && peer == IDLE)
        leave_game(now, 0);
}

static int valid_player(const Player *player) {
    return player->x >= TILE / 2 && player->x < GAME_W - TILE / 2 &&
           player->y >= TILE / 2 && player->y < ROWS * TILE - TILE / 2 &&
           (player->alive == 0 || player->alive == 1) &&
           player->move_timer >= 0 && player->move_timer <= 15;
}

static int valid_snapshot(const Game *state) {
    if ((state->state != ST_PLAY && state->state != ST_RESULT) ||
        state->player_count != 2 || state->lives < 0 || state->lives > START_LIVES ||
        state->lives2 < 0 || state->lives2 > START_LIVES || state->winner < 0 ||
        state->winner > 2 || state->anim_ticks < 0 ||
        !valid_player(&state->pl) || !valid_player(&state->pl2)) return 0;
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++)
            if (state->tiles[y][x] < T_EMPTY || state->tiles[y][x] > T_SOFT)
                return 0;
    return 1;
}

static void receive_snapshot(const uint8_t *packet, int length) {
    if (phase != CLIENT || reconnecting || length < 8 || get32(packet + 1) != session)
        return;
    uint16_t offset = (uint16_t)(((uint16_t)packet[5] << 8) | packet[6]);
    unsigned count = (unsigned)length - 7u;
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

static void send_status(const Input *input, uint32_t now) {
    uint8_t packet[11] = {MSG_STATUS, (uint8_t)phase, 0, 0, 0, 0, 0, 0, 1,
                          (uint8_t)(sizeof(Game) >> 8), (uint8_t)sizeof(Game)};
    if (phase == CLIENT && !reconnecting) {
        packet[2] = buttons(input->held);
        packet[3] = local_pressed;
    }
    put32(packet + 4, phase == REJECTED ? reject_session : session);
    if (multiplayer_net_send(packet, sizeof packet) == MULTIPLAYER_NET_OK) {
        if (phase == CLIENT && !reconnecting) local_pressed = 0;
        last_status = now;
    }
}

static void send_snapshot(void) {
    uint8_t packet[SNAPSHOT_DATA + 7];
    if (tx_offset == 0) tx_game = *game_state();
    unsigned count = sizeof(tx_game) - tx_offset;
    if (count > SNAPSHOT_DATA) count = SNAPSHOT_DATA;
    packet[0] = MSG_SNAPSHOT;
    put32(packet + 1, session);
    packet[5] = (uint8_t)(tx_offset >> 8);
    packet[6] = (uint8_t)tx_offset;
    memcpy(packet + 7, (const uint8_t *)&tx_game + tx_offset, count);
    if (multiplayer_net_send(packet, (uint16_t)(count + 7)) == MULTIPLAYER_NET_OK) {
        tx_offset += (uint16_t)count;
        if (tx_offset == sizeof(tx_game)) tx_offset = 0;
    }
}

void multiplayer_init(void) {
    game_net_enable(multiplayer_net_init() == MULTIPLAYER_NET_OK);
}

int multiplayer_update(Input *input, uint32_t now) {
    uint8_t packet[MULTIPLAYER_NET_MAX_MESSAGE];
    int connected, length, consumed = 0;
    multiplayer_net_poll(now);
    connected = multiplayer_net_get_state() == MULTIPLAYER_NET_CONNECTED;

    if (phase == IDLE && game_state()->state == ST_NET_WAIT) {
        phase = OFFER;
        last_status = now - STATUS_INTERVAL;
    }
    if (phase == CLIENT && !reconnecting) local_pressed |= buttons(input->pressed);

    while (connected && (length = multiplayer_net_receive(packet, sizeof packet)) > 0) {
        if (packet[0] == MSG_STATUS && length == 11 && packet[8] == 1 &&
            (((unsigned)packet[9] << 8) | packet[10]) == sizeof(Game))
            status_received(packet, now);
        else if (packet[0] == MSG_SNAPSHOT) receive_snapshot(packet, length);
    }

    if (phase == REJECTED && (int32_t)(now - reject_until) >= 0) phase = IDLE;
    if ((phase == PROMPT || phase == ACCEPTED) &&
        (!connected || (uint32_t)(now - last_received) >= PEER_SILENCE_MS)) {
        leave_game(now, 0);
        consumed = 1;
    }

    if (phase == PROMPT) {
        consumed = 1;
        if (input->pressed[BTN_B]) leave_game(now, 1);
        else if (input->pressed[BTN_START]) {
            phase = ACCEPTED;
            game_net_wait();
            last_status = now - STATUS_INTERVAL;
        }
    } else if (phase == OFFER || phase == ACCEPTED) {
        consumed = 1;
        if (input->pressed[BTN_START] || input->pressed[BTN_B]) leave_game(now, 1);
    } else if (phase == HOST || phase == CLIENT) {
        if (!reconnecting && (!connected || (uint32_t)(now - last_received) >= PEER_SILENCE_MS)) {
            reconnecting = 1;
            disconnected_at = now;
            remote_held = remote_pressed = local_pressed = 0;
            game_net_reconnect();
        }
        if (reconnecting && (input->pressed[BTN_START] || input->pressed[BTN_B] ||
                             (uint32_t)(now - disconnected_at) >= RECONNECT_MS)) {
            consumed = 1;
            leave_game(now, 1);
        } else if (!reconnecting && phase == CLIENT && have_snapshot &&
                   game_state()->state == ST_RESULT && input->pressed[BTN_START]) {
            consumed = 1;
            leave_game(now, 1);
        }
        else if (!reconnecting && phase == HOST && game_state()->state == ST_MENU)
            leave_game(now, 1);
    }

    if (connected && !multiplayer_net_send_pending()) {
        uint32_t interval = phase == CLIENT && !reconnecting ? 64u : STATUS_INTERVAL;
        if ((uint32_t)(now - last_status) >= interval)
            send_status(input, now);
        else if (phase == HOST && !reconnecting)
            send_snapshot();
    }

    if (game_state()->state == ST_NET_WAIT) {
        char line[41];
        static const char *const base[] = {"SCANNING", "PEER FOUND", "LINKED"};
        multiplayer_net_state net_state = multiplayer_net_get_state();
        unsigned index = connected ? 2 : net_state == MULTIPLAYER_NET_CONNECTING ? 1 : 0;
        uint32_t rx, beacons, shifted, valid;
        int pos = 0;
        const char *text = net_state == MULTIPLAYER_NET_DHCP ? "DHCP" : base[index];
        multiplayer_net_stats(&rx, &beacons, &shifted, &valid);
        while (*text) line[pos++] = *text++;
        game_net_append(line, &pos, " R", rx);
        game_net_append(line, &pos, " B", beacons);
        game_net_append(line, &pos, " D", shifted);
        game_net_append(line, &pos, " V", valid);
        line[pos] = '\0';
        game_net_note(line);
    }

    if (consumed) return 1;
    if (phase == HOST && !reconnecting) {
        if (!peer_in_game) return 1;
        memset(input->held2, 0, sizeof input->held2);
        memset(input->pressed2, 0, sizeof input->pressed2);
        apply_buttons(input->held2, remote_held);
        apply_buttons(input->pressed2, remote_pressed);
        remote_pressed = 0;
        return 0;
    }
    return phase == CLIENT || phase == OFFER || phase == PROMPT || phase == ACCEPTED ||
           reconnecting;
}
