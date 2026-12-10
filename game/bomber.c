#include "bomber.h"

#include <stdlib.h>
#include <string.h>

#include "game_api.h"

#define PLAYER_SPEED 1.4f
#define BOMB_FUSE_TICKS (2 * GAME_TICK_HZ)
#define FLAME_TICKS 24
#define BOMB_RADIUS 2
#define HITBOX 6.0f
#define SOFT_BLOCK_PERCENT 38

#define SPAWN_TX 1
#define SPAWN2_TX (COLS - 2)
#define SPAWN_TY 1

_Static_assert(COLS * TILE == FRAME_W && ROWS * TILE + HUD_H + FOOTER_H == FRAME_H,
               "board geometry must match the shared framebuffer size");
_Static_assert(BOMB_FUSE_TICKS <= UINT8_MAX, "fuse must fit the per-cell bomb byte");

static Game g;

const Game *game_state(void) { return &g; }

static uint32_t rnd(void) {
    g.rng ^= g.rng << 13;
    g.rng ^= g.rng >> 17;
    g.rng ^= g.rng << 5;
    return g.rng;
}

static int rnd_percent(void) { return (int)(rnd() % 100); }

static int tile_solid(Tile t) { return t == T_HARD || t == T_SOFT; }

static int pos_solid(float x, float y) {
    for (int corner = 0; corner < 4; corner++) {
        float cx = x + ((corner & 1) ? HITBOX : -HITBOX);
        float cy = y + ((corner & 2) ? HITBOX : -HITBOX);
        int tx = (int)cx / TILE, ty = (int)cy / TILE;
        if (tx < 0 || ty < 0 || tx >= COLS || ty >= ROWS || tile_solid(g.tiles[ty][tx]))
            return 1;
    }
    return 0;
}

static void explode(int bx, int by) {
    static const int DX[4] = {1, -1, 0, 0};
    static const int DY[4] = {0, 0, 1, -1};

    g.flames[by][bx] = FLAME_TICKS;
    for (int dir = 0; dir < 4; dir++)
        for (int step = 1; step <= BOMB_RADIUS; step++) {
            int tx = bx + DX[dir] * step, ty = by + DY[dir] * step;
            if (tx < 0 || ty < 0 || tx >= COLS || ty >= ROWS)
                break;
            Tile tile = g.tiles[ty][tx];
            if (tile == T_HARD)
                break;
            g.flames[ty][tx] = FLAME_TICKS;
            if (tile == T_SOFT) {
                g.tiles[ty][tx] = T_EMPTY;
                break;
            }
            if (tile == T_EMPTY && g.bombs[ty][tx] > 0) {
                g.bombs[ty][tx] = 1;
                break;
            }
        }
}

static void bombs_update(void) {
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++)
            if (g.bombs[y][x] > 0 && --g.bombs[y][x] == 0)
                explode(x, y);
}

static void flames_update(void) {
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++)
            if (g.flames[y][x] > 0)
                g.flames[y][x]--;
}

static Player player_at_spawn(int spawn_tx) {
    return (Player){spawn_tx * TILE + TILE / 2, SPAWN_TY * TILE + TILE / 2, 1};
}

static void try_place_bomb(const Player *p) {
    int tx = (int)p->x / TILE, ty = (int)p->y / TILE;
    if (g.tiles[ty][tx] == T_EMPTY && g.bombs[ty][tx] == 0)
        g.bombs[ty][tx] = BOMB_FUSE_TICKS;
}

static void player_update(Player *p, int *lives, int spawn_tx,
                          const uint8_t *held, const uint8_t *pressed) {
    if (!p->alive) {
        if (*lives > 0 && g.flames[SPAWN_TY][spawn_tx] == 0 &&
            g.bombs[SPAWN_TY][spawn_tx] == 0)
            *p = player_at_spawn(spawn_tx);
        return;
    }

    float dx = held[BTN_RIGHT] - held[BTN_LEFT];
    float dy = held[BTN_DOWN] - held[BTN_UP];
    if (dx != 0 && dy != 0) {
        dx *= 0.7071f;
        dy *= 0.7071f;
    }

    float nx = p->x + dx * PLAYER_SPEED;
    float ny = p->y + dy * PLAYER_SPEED;
    if (!pos_solid(nx, p->y))
        p->x = nx;
    if (!pos_solid(p->x, ny))
        p->y = ny;

    if (pressed[BTN_A])
        try_place_bomb(p);
    if (g.flames[(int)p->y / TILE][(int)p->x / TILE] > 0) {
        p->alive = 0;
        (*lives)--;
    }
}

static void gen_board(void) {
    memset(g.tiles, 0, sizeof g.tiles);
    memset(g.flames, 0, sizeof g.flames);
    memset(g.bombs, 0, sizeof g.bombs);

    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++)
            if (x == 0 || y == 0 || x == COLS - 1 || y == ROWS - 1 ||
                (x % 2 == 0 && y % 2 == 0))
                g.tiles[y][x] = T_HARD;

    for (int y = 1; y < ROWS - 1; y++)
        for (int x = 1; x < COLS - 1; x++)
            if (g.tiles[y][x] == T_EMPTY &&
                abs(x - SPAWN_TX) + abs(y - SPAWN_TY) > 1 &&
                (g.player_count == 1 || abs(x - SPAWN2_TX) + abs(y - SPAWN_TY) > 1) &&
                rnd_percent() < SOFT_BLOCK_PERCENT)
                g.tiles[y][x] = T_SOFT;

    g.pl = player_at_spawn(SPAWN_TX);
    g.lives = START_LIVES;
    g.pl2 = g.player_count == 2 ? player_at_spawn(SPAWN2_TX) : (Player){0};
    g.lives2 = g.player_count == 2 ? START_LIVES : 0;
    g.winner = 0;
}

void game_init(uint32_t seed) {
    memset(&g, 0, sizeof g);
    g.rng = seed | 1;
    g.state = ST_MENU;
    g.selected_players = 1;
}

void game_update(const Input *in) {
    g.anim_ticks++;

    switch (g.state) {
    case ST_MENU:
        if (in->pressed[BTN_UP])
            g.selected_players = 1;
        if (in->pressed[BTN_DOWN])
            g.selected_players = 2;
        if (in->pressed[BTN_START]) {
            g.player_count = g.selected_players;
            gen_board();
            g.state = ST_PLAY;
        }
        break;
    case ST_PLAY:
        player_update(&g.pl, &g.lives, SPAWN_TX, in->held, in->pressed);
        if (g.player_count == 2) {
            player_update(&g.pl2, &g.lives2, SPAWN2_TX, in->held2, in->pressed2);
            if (g.lives <= 0 || g.lives2 <= 0) {
                g.winner = g.lives > 0 ? 1 : g.lives2 > 0 ? 2 : 0;
                g.state = ST_RESULT;
            }
        } else if (g.lives <= 0) {
            g.state = ST_LOSE;
        }
        bombs_update();
        flames_update();
        break;
    case ST_LOSE:
    case ST_RESULT:
        if (in->pressed[BTN_START])
            g.state = ST_MENU;
        break;
    }
}
