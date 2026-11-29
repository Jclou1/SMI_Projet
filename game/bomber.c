/*
 * BOMBER - game logic (portable).
 */
#include "bomber.h"

#include <math.h>
#include <string.h>

#include "game_api.h"

/* ---- tuning ------------------------------------------------------------ */
#define PLAYER_SPEED 1.4f
#define BOMB_FUSE (2 * GAME_TICK_HZ) /* 2 s */
#define FLAME_TICKS 24               /* 0.4 s */
#define BOMB_RADIUS 2
#define HITBOX 6.0f                  /* player half-size in px */
#define SOFT_CHANCE 38               /* % of free cells that are destructible */
#define START_LIVES 3

/* Spawn corner: also the respawn point. gen_board() keeps it (and the two
 * cells leading out of it) free of blocks. */
#define SPAWN_TX 1
#define SPAWN_TY 1

_Static_assert(COLS * TILE == FRAME_W && ROWS * TILE + HUD_H + FOOTER_H == FRAME_H,
               "board geometry must match the shared framebuffer size");
_Static_assert(BOMB_FUSE <= UINT8_MAX, "fuse must fit the per-cell bomb byte");

static Game g;

const Game *game_state(void) { return &g; }

/* ---- rng (seeded by the platform) --------------------------------------- */
static uint32_t rnd(void) {
    g.rng ^= g.rng << 13;
    g.rng ^= g.rng >> 17;
    g.rng ^= g.rng << 5;
    return g.rng;
}

static int rnd_range(int lo, int hi) {
    return lo + (int)(rnd() % (uint32_t)(hi - lo + 1));
}

/* ---- helpers ------------------------------------------------------------ */
static int tile_solid(Tile t) { return t == T_HARD || t == T_SOFT; }

/* Is a circular body centered at (x, y) overlapping anything solid? */
static int pos_solid(float x, float y) {
    for (int cs = 0; cs < 4; cs++) {
        float cx = x + ((cs & 1) ? HITBOX : -HITBOX);
        float cy = y + ((cs & 2) ? HITBOX : -HITBOX);
        int tx = (int)cx / TILE;
        int ty = (int)cy / TILE;
        if (tx < 0 || ty < 0 || tx >= COLS || ty >= ROWS)
            return 1;
        if (tile_solid(g.tiles[ty][tx]))
            return 1;
    }
    return 0;
}

/* ---- bombs and flames ---------------------------------------------------- */
static void destroy_soft(int tx, int ty) {
    g.tiles[ty][tx] = (tx == g.exit_tx && ty == g.exit_ty) ? T_EXIT : T_EMPTY;
}

static void explode(int bx, int by) {
    static const int DX[4] = {1, -1, 0, 0};
    static const int DY[4] = {0, 0, 1, -1};

    g.flames[by][bx] = FLAME_TICKS;
    for (int d = 0; d < 4; d++) {
        for (int r = 1; r <= BOMB_RADIUS; r++) {
            int tx = bx + DX[d] * r;
            int ty = by + DY[d] * r;
            if (tx < 0 || ty < 0 || tx >= COLS || ty >= ROWS)
                break;
            Tile t = g.tiles[ty][tx];
            if (t == T_HARD)
                break;
            g.flames[ty][tx] = FLAME_TICKS;
            if (t == T_SOFT) {
                destroy_soft(tx, ty);
                break;
            }
            if (t == T_EMPTY && g.bombs[ty][tx] > 0) {
                g.bombs[ty][tx] = 1; /* chain reaction */
                break;
            }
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

/* ---- player -------------------------------------------------------------- */
static void player_die(void) {
    g.pl.alive = 0;
    g.lives--;
    if (g.lives <= 0)
        g.state = ST_LOSE;
}

static void try_place_bomb(void) {
    Player *p = &g.pl;
    int tx = (int)p->x / TILE;
    int ty = (int)p->y / TILE;
    if (g.tiles[ty][tx] != T_EMPTY || g.bombs[ty][tx] > 0)
        return;
    g.bombs[ty][tx] = BOMB_FUSE;
}

static void player_update(const Input *in) {
    Player *p = &g.pl;

    /* dead: respawn as soon as the spawn corner is safe again */
    if (!p->alive) {
        if (g.lives > 0 && g.flames[SPAWN_TY][SPAWN_TX] <= 0 &&
            g.bombs[SPAWN_TY][SPAWN_TX] == 0)
            *p = (Player){SPAWN_TX * TILE + 8, SPAWN_TY * TILE + 8, 1};
        return;
    }

    float dx = 0, dy = 0;
    if (in->held[BTN_LEFT]) dx -= 1;
    if (in->held[BTN_RIGHT]) dx += 1;
    if (in->held[BTN_UP]) dy -= 1;
    if (in->held[BTN_DOWN]) dy += 1;
    if (dx != 0 && dy != 0) {
        dx *= 0.7071f;
        dy *= 0.7071f;
    }

    float nx = p->x + dx * PLAYER_SPEED;
    if (!pos_solid(nx, p->y))
        p->x = nx;
    float ny = p->y + dy * PLAYER_SPEED;
    if (!pos_solid(p->x, ny))
        p->y = ny;

    int tx = (int)p->x / TILE;
    int ty = (int)p->y / TILE;

    if (in->pressed[BTN_A])
        try_place_bomb();

    /* burned by a flame? */
    if (g.flames[ty][tx] > 0) {
        player_die();
        return;
    }

    /* reached the exit? */
    if (g.tiles[ty][tx] == T_EXIT && fabsf(p->x - (tx * TILE + 8)) < 4.0f &&
        fabsf(p->y - (ty * TILE + 8)) < 4.0f) {
        g.state = ST_WIN;
    }
}

/* ---- board ---------------------------------------------------------------- */
static void gen_board(void) {
    memset(g.tiles, 0, sizeof g.tiles);
    memset(g.flames, 0, sizeof g.flames);
    memset(g.bombs, 0, sizeof g.bombs);

    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++) {
            if (x == 0 || y == 0 || x == COLS - 1 || y == ROWS - 1)
                g.tiles[y][x] = T_HARD;
            else if (x % 2 == 0 && y % 2 == 0)
                g.tiles[y][x] = T_HARD; /* classic pillar grid */
        }

    /* scatter destructible blocks, leaving the spawn corner open */
    for (int y = 1; y < ROWS - 1; y++)
        for (int x = 1; x < COLS - 1; x++) {
            if (g.tiles[y][x] != T_EMPTY)
                continue;
            if ((x == SPAWN_TX && y == SPAWN_TY) ||
                (x == SPAWN_TX + 1 && y == SPAWN_TY) ||
                (x == SPAWN_TX && y == SPAWN_TY + 1))
                continue;
            if (rnd_range(0, 99) < SOFT_CHANCE)
                g.tiles[y][x] = T_SOFT;
        }

    /* the exit is always buried under a soft block far from spawn */
    g.exit_tx = COLS - 2;
    g.exit_ty = ROWS - 2;
    g.tiles[g.exit_ty][g.exit_tx] = T_SOFT;

    g.pl = (Player){SPAWN_TX * TILE + 8, SPAWN_TY * TILE + 8, 1};
    g.lives = START_LIVES;
}

/* ---- entry points ---------------------------------------------------------- */
void game_init(uint32_t seed) {
    memset(&g, 0, sizeof g);
    g.rng = seed | 1; /* xorshift needs a non-zero seed */
    g.state = ST_MENU;
}

void game_update(const Input *in) {
    g.anim++;

    switch (g.state) {
    case ST_MENU:
        if (in->pressed[BTN_A] || in->pressed[BTN_START]) {
            gen_board();
            g.state = ST_PLAY;
        }
        break;

    case ST_PLAY:
        player_update(in);
        bombs_update();
        flames_update();
        break;

    case ST_WIN:
    case ST_LOSE:
        if (in->pressed[BTN_A] || in->pressed[BTN_START])
            g.state = ST_MENU;
        break;
    }
}
