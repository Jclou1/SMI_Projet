#include "multiplayer.h"

#include <string.h>

#include "bomber.h"
#include "main.h"
#include "multiplayer_net.h"

#define STATUS_INTERVAL 200u
#define PEER_SILENCE_MS 2000u
#define REJECT_MS 1500u
#define PROTOCOL_VERSION 2u
#define STATUS_BYTES 13u
#define TICK_HEADER_BYTES 9u
#define ACTION_BYTES 2u
#define ACTION_MASK ((1u << (BTN_A + 1)) - 1u)
#define INPUT_LEAD 3u
#define FRAME_WINDOW 16u
#define HOST_SLOTS ((int)MULTIPLAYER_NET_SLOTS)

_Static_assert(FRAME_WINDOW > 2 * INPUT_LEAD + 1, "window must cover peer tick skew");
_Static_assert(MULTIPLAYER_NET_SLOTS + 1 == MAX_PLAYERS, "one slot per remote player");

enum { MSG_STATUS = 1, MSG_INPUT = 2, MSG_FRAME = 3 };
typedef enum {
    IDLE, SCAN, HOST_LOBBY, HOST_GAME, CLIENT_LOBBY, CLIENT_GAME, REJECTED,
    DISCONNECTED
} Phase;

typedef struct {
    uint8_t held, pressed;
} Action;

typedef struct {
    Action actions[MAX_PLAYERS];
    unsigned inputs;
} Frame;

typedef struct {
    uint8_t joined, index, rejecting, start_sent;
    uint32_t last_status, last_received, next_input;
} slot_t;

static Phase phase;
static slot_t slots[HOST_SLOTS];
static uint32_t session, seed, reject_until, last_received, last_status;
static int player_count, local_index;
static uint8_t local_pressed;
static Frame frames[FRAME_WINDOW];
static uint32_t play_tick, capture_tick, ready_tick, relay_tick, send_tick;

static uint8_t buttons(const uint8_t *values) {
    uint8_t result = 0;
    for (int i = 0; i <= BTN_A; i++)
        if (values[i]) result |= (uint8_t)(1u << i);
    return result;
}

static void apply_buttons(uint8_t *values, uint8_t bits) {
    for (int i = 0; i <= BTN_A; i++) values[i] = (bits >> i) & 1u;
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

static void reset_session(void) {
    memset(slots, 0, sizeof slots);
    session = 0;
    seed = 0;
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
    last_status = now - STATUS_INTERVAL;
    multiplayer_net_set_role(MULTIPLAYER_NET_ROLE_JOIN, now);
    game_net_wait();
    game_net_note("");
}

static void disconnect_match(void) {
    phase = DISCONNECTED;
    reset_session();
    multiplayer_net_set_role(MULTIPLAYER_NET_ROLE_NONE, 0);
    game_net_wait();
    game_net_note("CONNECTION LOST");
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
    char line[] = "1 OF 4 PLAYERS";
    line[0] += (char)joined_count();
    game_net_note(line);
}

static void client_note(int index) {
    char line[] = "YOU ARE PLAYER 1";
    line[sizeof line - 2] += (char)index;
    game_net_note(line);
}

static void become_host(uint32_t now) {
    session = HAL_GetUIDw0() ^ HAL_GetUIDw1() ^ HAL_GetUIDw2() ^ now;
    if (!session) session = 1;
    phase = HOST_LOBBY;
    game_net_host();
    host_note();
}

static void start_match(int count, int index, uint32_t board_seed) {
    player_count = count;
    local_index = index;
    local_pressed = 0;
    play_tick = 0;
    capture_tick = ready_tick = relay_tick = send_tick = INPUT_LEAD;
    memset(frames, 0, sizeof frames);
    game_net_start(player_count, board_seed);
}

static void host_start_game(uint32_t now) {
    multiplayer_net_lock_lobby();
    phase = HOST_GAME;
    assign_indices();
    for (int i = 0; i < HOST_SLOTS; i++) slots[i].next_input = INPUT_LEAD;
    seed = (session ^ now) | 1u;
    start_match(joined_count() + 1, 0, seed);
}

static void client_reject(uint32_t now) {
    phase = REJECTED;
    reject_until = now + REJECT_MS;
    multiplayer_net_set_role(MULTIPLAYER_NET_ROLE_NONE, now);
    game_net_note("GAME IN PROGRESS");
}

static void scan_note(multiplayer_net_state net_state) {
    if (multiplayer_net_remote_lobby() == MULTIPLAYER_NET_LOBBY_INGAME) {
        game_net_note("GAME IN PROGRESS");
    } else if (multiplayer_net_remote_lobby() == MULTIPLAYER_NET_LOBBY_FULL) {
        game_net_note("LOBBY FULL");
    } else {
        game_net_note(net_state == MULTIPLAYER_NET_CONNECTED ? "LINKED" :
                      net_state == MULTIPLAYER_NET_CONNECTING ? "CONNECTING" : "SCANNING");
    }
}

static void make_status(uint8_t *packet, Phase status, int count, int index) {
    packet[0] = MSG_STATUS;
    packet[1] = (uint8_t)status;
    packet[2] = (uint8_t)count;
    packet[3] = (uint8_t)index;
    put32(packet + 4, session);
    packet[8] = PROTOCOL_VERSION;
    put32(packet + 9, seed);
}

static int valid_status(const uint8_t *packet, int length) {
    return length == STATUS_BYTES && packet[0] == MSG_STATUS &&
           packet[8] == PROTOCOL_VERSION;
}

static void send_host_status(int i, uint32_t now) {
    uint8_t packet[STATUS_BYTES];
    make_status(packet, phase, joined_count() + 1, slots[i].index);
    if (multiplayer_net_host_send(i, packet, sizeof packet) == MULTIPLAYER_NET_OK) {
        slots[i].last_status = now;
        if (phase == HOST_GAME) slots[i].start_sent = 1;
    }
}

static void send_reject(int i) {
    uint8_t packet[STATUS_BYTES];
    make_status(packet, REJECTED, 0, 0);
    if (multiplayer_net_host_send(i, packet, sizeof packet) == MULTIPLAYER_NET_OK)
        slots[i].rejecting = 1;
}

static void send_client_status(uint32_t now) {
    uint8_t packet[STATUS_BYTES];
    make_status(packet, CLIENT_LOBBY, 0, 0);
    if (multiplayer_net_client_send(packet, sizeof packet) == MULTIPLAYER_NET_OK)
        last_status = now;
}

static void client_status(const uint8_t *packet, uint32_t now) {
    Phase peer = (Phase)packet[1];
    uint32_t peer_session = get32(packet + 4);
    int count = packet[2], index = packet[3];

    if (peer == REJECTED && (phase == SCAN || phase == CLIENT_LOBBY)) {
        client_reject(now);
        return;
    }
    if (!peer_session || index < 1 || index >= count || count > MAX_PLAYERS) return;
    if (peer == HOST_LOBBY && (phase == SCAN || phase == CLIENT_LOBBY)) {
        session = peer_session;
        phase = CLIENT_LOBBY;
        client_note(index);
        last_received = now;
    } else if (peer == HOST_GAME && (phase == SCAN || phase == CLIENT_LOBBY) &&
               (phase == SCAN || peer_session == session)) {
        session = peer_session;
        phase = CLIENT_GAME;
        start_match(count, index, get32(packet + 9));
        last_received = now;
    }
}

static Frame *frame_at(uint32_t tick) { return &frames[tick % FRAME_WINDOW]; }

static void make_tick_header(uint8_t *packet, uint8_t type, uint32_t tick) {
    packet[0] = type;
    put32(packet + 1, session);
    put32(packet + 5, tick);
}

static int valid_action(const uint8_t *data) {
    return ((data[0] | data[1]) & ~ACTION_MASK) == 0;
}

static void receive_input(int i, const uint8_t *packet, int length, uint32_t now) {
    if (length != TICK_HEADER_BYTES + ACTION_BYTES || packet[0] != MSG_INPUT ||
        get32(packet + 1) != session || !valid_action(packet + TICK_HEADER_BYTES))
        return;
    uint32_t tick = get32(packet + 5);
    if (tick != slots[i].next_input || tick - play_tick >= FRAME_WINDOW) return;
    int index = slots[i].index;
    Frame *frame = frame_at(tick);
    frame->actions[index] = (Action){packet[TICK_HEADER_BYTES], packet[TICK_HEADER_BYTES + 1]};
    frame->inputs |= 1u << index;
    slots[i].next_input++;
    slots[i].last_received = now;
}

static void receive_frame(const uint8_t *packet, int length, uint32_t now) {
    int bytes = TICK_HEADER_BYTES + ACTION_BYTES * player_count;
    if (length != bytes || packet[0] != MSG_FRAME || get32(packet + 1) != session)
        return;
    uint32_t tick = get32(packet + 5);
    if (tick != ready_tick || tick - play_tick >= FRAME_WINDOW ||
        send_tick == tick || send_tick - tick > FRAME_WINDOW)
        return;
    Frame *frame = frame_at(tick);
    const uint8_t *data = packet + TICK_HEADER_BYTES;
    for (int i = 0; i < player_count; i++, data += ACTION_BYTES) {
        if (!valid_action(data)) return;
        if (i == local_index && (data[0] != frame->actions[i].held ||
                                 data[1] != frame->actions[i].pressed))
            return;
    }
    data = packet + TICK_HEADER_BYTES;
    for (int i = 0; i < player_count; i++, data += ACTION_BYTES)
        frame->actions[i] = (Action){data[0], data[1]};
    ready_tick++;
    last_received = now;
}

static void relay_inputs(void) {
    for (int i = 0; i < HOST_SLOTS; i++)
        if (slots[i].joined && (!slots[i].start_sent || multiplayer_net_host_send_pending(i)))
            return;
    ready_tick = relay_tick;

    const Frame *frame = frame_at(relay_tick);
    if (frame->inputs != (1u << player_count) - 1u) return;
    uint8_t packet[TICK_HEADER_BYTES + ACTION_BYTES * MAX_PLAYERS];
    make_tick_header(packet, MSG_FRAME, relay_tick);
    for (int i = 0; i < player_count; i++) {
        packet[TICK_HEADER_BYTES + ACTION_BYTES * i] = frame->actions[i].held;
        packet[TICK_HEADER_BYTES + ACTION_BYTES * i + 1] = frame->actions[i].pressed;
    }
    for (int i = 0; i < HOST_SLOTS; i++) {
        if (slots[i].joined && multiplayer_net_host_send(
                i, packet, TICK_HEADER_BYTES + ACTION_BYTES * player_count) != MULTIPLAYER_NET_OK) {
            disconnect_match();
            return;
        }
    }
    relay_tick++;
}

static void poll_host(uint32_t now) {
    uint8_t packet[MULTIPLAYER_NET_MAX_MESSAGE];
    if (multiplayer_net_get_state() != MULTIPLAYER_NET_HOSTING) {
        if (phase == HOST_GAME) disconnect_match();
        else go_scan(now);
        return;
    }
    for (int i = 0; i < HOST_SLOTS; i++) {
        slot_t *slot = &slots[i];
        int established = multiplayer_net_host_connected(i);
        if (established && !slot->joined && !slot->rejecting) {
            if (phase == HOST_LOBBY) {
                *slot = (slot_t){.joined = 1, .last_received = now,
                                 .last_status = now - STATUS_INTERVAL};
                assign_indices();
                host_note();
            } else {
                send_reject(i);
            }
        }
        if (slot->rejecting) {
            if (!multiplayer_net_host_send_pending(i)) {
                multiplayer_net_host_close(i);
                *slot = (slot_t){0};
            }
            continue;
        }
        if (!slot->joined) continue;
        if (!established) {
            if (phase == HOST_GAME) {
                disconnect_match();
                return;
            }
        } else {
            int length = multiplayer_net_host_receive(i, packet, sizeof packet);
            if (phase == HOST_GAME)
                receive_input(i, packet, length, now);
            else if (valid_status(packet, length) && packet[1] == CLIENT_LOBBY &&
                     get32(packet + 4) == session)
                slot->last_received = now;
        }
        if (!established || now - slot->last_received >= PEER_SILENCE_MS) {
            if (phase == HOST_GAME) {
                disconnect_match();
                return;
            }
            multiplayer_net_host_close(i);
            *slot = (slot_t){0};
            assign_indices();
            host_note();
            continue;
        }
        if (!multiplayer_net_host_send_pending(i) &&
            (phase == HOST_GAME ? !slot->start_sent : now - slot->last_status >= STATUS_INTERVAL))
            send_host_status(i, now);
    }
    if (phase == HOST_GAME) relay_inputs();
}

static void send_client_input(void) {
    if (send_tick == capture_tick || multiplayer_net_client_send_pending()) return;
    const Action *action = &frame_at(send_tick)->actions[local_index];
    uint8_t packet[TICK_HEADER_BYTES + ACTION_BYTES];
    make_tick_header(packet, MSG_INPUT, send_tick);
    packet[TICK_HEADER_BYTES] = action->held;
    packet[TICK_HEADER_BYTES + 1] = action->pressed;
    if (multiplayer_net_client_send(packet, sizeof packet) == MULTIPLAYER_NET_OK)
        send_tick++;
}

static void poll_client(uint32_t now) {
    multiplayer_net_state net_state = multiplayer_net_get_state();
    if (phase == SCAN) {
        if (net_state == MULTIPLAYER_NET_HOSTING) {
            become_host(now);
            return;
        }
        scan_note(net_state);
    }
    if (net_state == MULTIPLAYER_NET_CONNECTED) {
        uint8_t packet[MULTIPLAYER_NET_MAX_MESSAGE];
        int length = multiplayer_net_client_receive(packet, sizeof packet);
        if (valid_status(packet, length)) client_status(packet, now);
        else if (phase == CLIENT_GAME) receive_frame(packet, length, now);
    }
    if (phase == CLIENT_GAME) {
        if (net_state != MULTIPLAYER_NET_CONNECTED || now - last_received >= PEER_SILENCE_MS)
            disconnect_match();
        else
            send_client_input();
    } else if (phase == CLIENT_LOBBY) {
        if (net_state != MULTIPLAYER_NET_CONNECTED || now - last_received >= PEER_SILENCE_MS)
            go_scan(now);
        else if (now - last_status >= STATUS_INTERVAL && !multiplayer_net_client_send_pending())
            send_client_status(now);
    }
}

static void capture_input(const Input *input) {
    local_pressed |= buttons(input->pressed[0]);
    if (capture_tick - play_tick > INPUT_LEAD) return;

    Frame *frame = frame_at(capture_tick++);
    frame->actions[local_index] = (Action){buttons(input->held[0]), local_pressed};
    frame->inputs |= 1u << local_index;
    local_pressed = 0;
}

static int play_frame(void) {
    if (play_tick == ready_tick) return 0;
    Frame *frame = frame_at(play_tick++);
    Input input = {0};
    for (int p = 0; p < player_count; p++) {
        apply_buttons(input.held[p], frame->actions[p].held);
        apply_buttons(input.pressed[p], frame->actions[p].pressed);
    }
    frame->inputs = 0;
    game_update(&input);
    return 1;
}

void multiplayer_init(void) {
    game_net_enable(multiplayer_net_init() == MULTIPLAYER_NET_OK);
}

void multiplayer_poll(uint32_t now) {
    multiplayer_net_poll(now);
    switch (phase) {
    case SCAN:
    case CLIENT_LOBBY:
    case CLIENT_GAME:
        poll_client(now);
        break;
    case HOST_LOBBY:
    case HOST_GAME:
        poll_host(now);
        break;
    default:
        break;
    }
}

MultiplayerStep multiplayer_update(const Input *input, uint32_t now) {
    int cancel = input->pressed[0][BTN_B];
    int start = input->pressed[0][BTN_START];
    switch (phase) {
    case IDLE:
        if (game_state()->state != ST_NET_WAIT) return MULTIPLAYER_LOCAL;
        go_scan(now);
        break;
    case SCAN:
    case CLIENT_LOBBY:
        if (cancel) go_idle();
        break;
    case HOST_LOBBY:
        if (cancel) go_idle();
        else if (start) host_start_game(now);
        break;
    case HOST_GAME:
    case CLIENT_GAME:
        if (cancel || (start && game_state()->state == ST_RESULT)) go_idle();
        else {
            capture_input(input);
            if (!play_frame()) return MULTIPLAYER_WAITING;
        }
        break;
    case REJECTED:
        if (cancel || start || (int32_t)(now - reject_until) >= 0) go_idle();
        break;
    case DISCONNECTED:
        if (cancel || start) go_idle();
        break;
    }
    return MULTIPLAYER_HANDLED;
}
