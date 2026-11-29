/*
 * BOMBER - drawing (portable): renders the game state into a Framebuffer
 * with the shared primitives. Same pixels on PC and STM32.
 */
#include <stdio.h>
#include <string.h>

#include "bomber.h"
#include "font5x7.h"
#include "game_api.h"

/* ---- palette -------------------------------------------------------------- */
#define C_BG RGB565(12, 14, 20)
#define C_HUD_BG RGB565(26, 28, 38)
#define C_TEXT RGB565(235, 235, 235)
#define C_TEXT_DIM RGB565(140, 140, 150)
#define C_HARD RGB565(104, 106, 118)
#define C_HARD_DARK RGB565(62, 64, 74)
#define C_SOFT RGB565(186, 126, 58)
#define C_SOFT_DARK RGB565(128, 78, 32)
#define C_EXIT RGB565(0, 190, 96)
#define C_EXIT_DARK RGB565(0, 70, 40)
#define C_BOMB RGB565(36, 36, 44)
#define C_BOMB_HI RGB565(90, 90, 104)
#define C_FLAME RGB565(255, 132, 0)
#define C_FLAME_HI RGB565(255, 226, 96)
#define C_PLAYER RGB565(238, 238, 238)
#define C_PLAYER_VISOR RGB565(44, 120, 240)
#define C_ENEMY RGB565(226, 62, 62)
#define C_ENEMY_EYE RGB565(255, 240, 240)

static const uint16_t TITLE_COLORS[] = {
    RGB565(255, 140, 0), RGB565(255, 196, 0),
    RGB565(240, 80, 60), RGB565(255, 140, 0),
};

/* ---- helpers --------------------------------------------------------------- */
static void text_centered(Framebuffer *fb, int cy, const char *s,
                          uint16_t color, int scale) {
    fb_text(fb, (fb->w - fb_text_width(s, scale)) / 2, cy, s, color, scale);
}

/* ---- HUD -------------------------------------------------------------------- */
static void draw_hud(Framebuffer *fb) {
    const Game *g = game_state();
    char buf[32];

    fb_rect(fb, 0, 0, fb->w, HUD_H, C_HUD_BG);
    fb_hline(fb, 0, HUD_H - 1, fb->w, C_HARD_DARK);

    fb_text(fb, 8, 6, "TIME", C_TEXT_DIM, 1);
    snprintf(buf, sizeof buf, "%d", g->time_left / GAME_TICK_HZ);
    fb_text(fb, 8, 16, buf, C_TEXT, 3);

    fb_text(fb, 120, 6, "SCORE", C_TEXT_DIM, 1);
    snprintf(buf, sizeof buf, "%d", g->score);
    fb_text(fb, 120, 16, buf, C_TEXT, 3);

    int n_bombs = 0;
    for (int i = 0; i < g->max_bombs; i++)
        if (g->bombs[i].fuse > 0)
            n_bombs++;
    int n_enemies = 0;
    for (int i = 0; i < g->n_enemies; i++)
        n_enemies += g->enemies[i].alive;

    snprintf(buf, sizeof buf, "BOMBS %d", n_bombs);
    fb_text(fb, 8, 36, buf, C_TEXT_DIM, 1);
    snprintf(buf, sizeof buf, "ENEMIES %d", n_enemies);
    fb_text(fb, 120, 36, buf, C_TEXT_DIM, 1);
}

/* ---- playfield ---------------------------------------------------------------- */
static void draw_tiles(Framebuffer *fb, int oy) {
    const Game *g = game_state();
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++) {
            int px = x * TILE;
            int py = oy + y * TILE;
            switch (g->tiles[y][x]) {
            case T_HARD:
                fb_rect(fb, px, py, TILE, TILE, C_HARD);
                fb_hline(fb, px, py, TILE, C_HARD_DARK);
                fb_vline(fb, px, py, TILE, C_HARD_DARK);
                fb_hline(fb, px, py + TILE / 2, TILE, C_HARD_DARK);
                fb_vline(fb, px + TILE / 2, py, TILE, C_HARD_DARK);
                break;
            case T_SOFT:
                fb_rect(fb, px, py, TILE, TILE, C_SOFT);
                fb_rect_outline(fb, px, py, TILE, TILE, C_SOFT_DARK);
                fb_rect(fb, px + 6, py + 6, 3, 3, C_SOFT_DARK);
                fb_rect(fb, px + 10, py + 10, 2, 2, C_SOFT_DARK);
                break;
            case T_EXIT:
                fb_rect(fb, px + 2, py + 2, TILE - 4, TILE - 4, C_EXIT);
                fb_rect_outline(fb, px + 2, py + 2, TILE - 4, TILE - 4, C_EXIT_DARK);
                break;
            default:
                break; /* empty floor already drawn as background */
            }
        }
}

static void draw_flames(Framebuffer *fb, int oy) {
    const Game *g = game_state();
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++) {
            if (g->flames[y][x] <= 0)
                continue;
            int px = x * TILE;
            int py = oy + y * TILE;
            fb_rect(fb, px + 1, py + 1, TILE - 2, TILE - 2, C_FLAME);
            fb_rect(fb, px + 4, py + 4, TILE - 8, TILE - 8, C_FLAME_HI);
        }
}

static void draw_bombs(Framebuffer *fb, int oy) {
    const Game *g = game_state();
    for (int i = 0; i < MAX_BOMBS; i++) {
        if (g->bombs[i].fuse <= 0)
            continue;
        int cx = g->bombs[i].tx * TILE + TILE / 2;
        int cy = oy + g->bombs[i].ty * TILE + TILE / 2;
        uint16_t body = C_BOMB;
        if (g->bombs[i].fuse < GAME_TICK_HZ / 2 && (g->anim >> 2) & 1)
            body = C_FLAME; /* blink when about to blow */
        fb_disc(fb, cx, cy, 6, body);
        fb_rect(fb, cx - 2, cy - 4, 2, 2, C_BOMB_HI);
        fb_vline(fb, cx + 2, cy - 8, 3, C_SOFT_DARK); /* fuse */
    }
}

static void draw_enemies(Framebuffer *fb, int oy) {
    const Game *g = game_state();
    for (int i = 0; i < g->n_enemies; i++) {
        const Enemy *e = &g->enemies[i];
        if (!e->alive)
            continue;
        int cx = (int)e->x;
        int cy = oy + (int)e->y;
        fb_disc(fb, cx, cy, 6, C_ENEMY);
        fb_rect(fb, cx - 4, cy - 3, 3, 3, C_ENEMY_EYE);
        fb_rect(fb, cx + 1, cy - 3, 3, 3, C_ENEMY_EYE);
    }
}

static void draw_player(Framebuffer *fb, int oy) {
    const Game *g = game_state();
    if (!g->pl.alive)
        return;
    int cx = (int)g->pl.x;
    int cy = oy + (int)g->pl.y;
    fb_disc(fb, cx, cy, 6, C_PLAYER);
    fb_rect(fb, cx - 4, cy - 2, 8, 3, C_PLAYER_VISOR); /* visor */
}

/* ---- overlays ------------------------------------------------------------------ */
static void draw_end_screen(Framebuffer *fb, int oy) {
    const Game *g = game_state();
    const char *title = (g->state == ST_WIN) ? "YOU WIN!" : "GAME OVER";
    char buf[32];

    int box_w = 160, box_h = 84;
    int bx = (fb->w - box_w) / 2;
    int by = oy + (ROWS * TILE - box_h) / 2;
    fb_rect(fb, bx, by, box_w, box_h, C_HUD_BG);
    fb_rect_outline(fb, bx, by, box_w, box_h, C_TEXT);

    text_centered(fb, by + 12, title, C_TEXT, 2);
    snprintf(buf, sizeof buf, "SCORE %d", g->score);
    text_centered(fb, by + 36, buf, C_TEXT_DIM, 1);
    if ((g->anim >> 4) & 1)
        text_centered(fb, by + 56, "PRESS START", C_FLAME, 1);
}

static void draw_menu(Framebuffer *fb) {
    const Game *g = game_state();

    fb_clear(fb, C_BG);
    text_centered(fb, 100, "BOMBER", TITLE_COLORS[g->anim & 3], 5);

    if ((g->anim >> 4) & 1)
        text_centered(fb, 170, "PRESS START", C_TEXT, 2);

    text_centered(fb, 240, "ARROWS OR WASD : MOVE", C_TEXT_DIM, 1);
    text_centered(fb, 252, "SPACE : BOMB", C_TEXT_DIM, 1);
    text_centered(fb, 264, "ENTER : START", C_TEXT_DIM, 1);
    text_centered(fb, 296, "BLOW UP BLOCKS - FIND THE EXIT", RGB565(90, 96, 110), 1);
}

/* ---- entry point ------------------------------------------------------------------ */
void game_render(Framebuffer *fb) {
    const Game *g = game_state();

    if (g->state == ST_MENU) {
        draw_menu(fb);
        return;
    }

    fb_clear(fb, C_BG);
    draw_hud(fb);
    draw_tiles(fb, HUD_H);
    draw_flames(fb, HUD_H);
    draw_bombs(fb, HUD_H);
    draw_enemies(fb, HUD_H);
    draw_player(fb, HUD_H);

    if (g->state == ST_WIN || g->state == ST_LOSE)
        draw_end_screen(fb, HUD_H);
}
