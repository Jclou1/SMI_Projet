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
#define GAME_SECONDS 180
#define SOFT_CHANCE 38               /* % of free cells that are destructible */

_Static_assert(COLS * TILE == FRAME_W && ROWS * TILE + HUD_H == FRAME_H,
               "board geometry must match the shared framebuffer size");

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

static int bomb_at(int tx, int ty) {
    for (int i = 0; i < MAX_BOMBS; i++)
        if (g.bombs[i].fuse > 0 && g.bombs[i].tx == tx && g.bombs[i].ty == ty)
            return i;
    return -1;
}

static int active_bombs(void) {
    int n = 0;
    for (int i = 0; i < MAX_BOMBS; i++)
        if (g.bombs[i].fuse > 0)
            n++;
    return n;
}

/* Is a circular body centered at (x, y) overlapping anything solid?
 * Bomb cells can be ignored (the player may stand on a bomb just dropped). */
static int pos_solid(float x, float y, int ignore_tx, int ignore_ty) {
    for (int cs = 0; cs < 4; cs++) {
        float cx = x + ((cs & 1) ? HITBOX : -HITBOX);
        float cy = y + ((cs & 2) ? HITBOX : -HITBOX);
        int tx = (int)cx / TILE;
        int ty = (int)cy / TILE;
        if (tx < 0 || ty < 0 || tx >= COLS || ty >= ROWS)
            return 1;
        if (tile_solid(g.tiles[ty][tx]))
            return 1;
        if (bomb_at(tx, ty) >= 0 && !(tx == ignore_tx && ty == ignore_ty))
            return 1;
    }
    return 0;
}

/* ---- bombs and flames ---------------------------------------------------- */
static void destroy_soft(int tx, int ty) {
    g.tiles[ty][tx] = (tx == g.exit_tx && ty == g.exit_ty) ? T_EXIT : T_EMPTY;
    g.score += 10;
}

static void explode(Bomb *b) {
    static const int DX[4] = {1, -1, 0, 0};
    static const int DY[4] = {0, 0, 1, -1};

    g.flames[b->ty][b->tx] = FLAME_TICKS;
    for (int d = 0; d < 4; d++) {
        for (int r = 1; r <= BOMB_RADIUS; r++) {
            int tx = b->tx + DX[d] * r;
            int ty = b->ty + DY[d] * r;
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
            if (t == T_EMPTY) {
                int bi = bomb_at(tx, ty);
                if (bi >= 0) {
                    g.bombs[bi].fuse = 1; /* chain reaction */
                    break;
                }
            }
        }
    }
    b->fuse = 0;
}

static void bombs_update(void) {
    for (int i = 0; i < MAX_BOMBS; i++)
        if (g.bombs[i].fuse > 0 && --g.bombs[i].fuse == 0)
            explode(&g.bombs[i]);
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
    g.state = ST_LOSE;
}

static void try_place_bomb(void) {
    Player *p = &g.pl;
    int tx = (int)p->x / TILE;
    int ty = (int)p->y / TILE;
    if (active_bombs() >= g.max_bombs)
        return;
    if (g.tiles[ty][tx] != T_EMPTY || bomb_at(tx, ty) >= 0)
        return;
    for (int i = 0; i < MAX_BOMBS; i++) {
        if (g.bombs[i].fuse <= 0) {
            g.bombs[i] = (Bomb){tx, ty, BOMB_FUSE};
            p->on_bomb = 1;
            p->bomb_tx = tx;
            p->bomb_ty = ty;
            return;
        }
    }
}

static void player_update(const Input *in) {
    Player *p = &g.pl;
    if (!p->alive)
        return;

    float dx = 0, dy = 0;
    if (in->held[BTN_LEFT]) dx -= 1;
    if (in->held[BTN_RIGHT]) dx += 1;
    if (in->held[BTN_UP]) dy -= 1;
    if (in->held[BTN_DOWN]) dy += 1;
    if (dx != 0 && dy != 0) {
        dx *= 0.7071f;
        dy *= 0.7071f;
    }

    int itx = p->on_bomb ? p->bomb_tx : -9;
    int ity = p->on_bomb ? p->bomb_ty : -9;
    float nx = p->x + dx * PLAYER_SPEED;
    if (!pos_solid(nx, p->y, itx, ity))
        p->x = nx;
    float ny = p->y + dy * PLAYER_SPEED;
    if (!pos_solid(p->x, ny, itx, ity))
        p->y = ny;

    int tx = (int)p->x / TILE;
    int ty = (int)p->y / TILE;

    if (p->on_bomb && (tx != p->bomb_tx || ty != p->bomb_ty))
        p->on_bomb = 0;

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
        g.score += 500;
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
            if ((x == 1 && y == 1) || (x == 2 && y == 1) || (x == 1 && y == 2))
                continue;
            if (rnd_range(0, 99) < SOFT_CHANCE)
                g.tiles[y][x] = T_SOFT;
        }

    /* the exit is always buried under a soft block far from spawn */
    g.exit_tx = COLS - 2;
    g.exit_ty = ROWS - 2;
    g.tiles[g.exit_ty][g.exit_tx] = T_SOFT;

    g.pl = (Player){1 * TILE + 8, 1 * TILE + 8, 1, 0, 0, 0};

    g.max_bombs = 1;

    g.time_left = GAME_SECONDS * GAME_TICK_HZ;
    g.score = 0;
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
        if (g.state == ST_PLAY && --g.time_left <= 0)
            player_die();
        break;

    case ST_WIN:
    case ST_LOSE:
        if (in->pressed[BTN_A] || in->pressed[BTN_START])
            g.state = ST_MENU;
        break;
    }
}
