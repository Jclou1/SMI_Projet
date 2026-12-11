#include "bomber.h"
#include "font5x7.h"
#include "game_api.h"

#define C_BG RGB565(12, 14, 20)
#define C_HUD_BG RGB565(26, 28, 38)
#define C_TEXT RGB565(235, 235, 235)
#define C_TEXT_DIM RGB565(140, 140, 150)
#define C_HARD RGB565(104, 106, 118)
#define C_HARD_DARK RGB565(62, 64, 74)
#define C_SOFT RGB565(186, 126, 58)
#define C_SOFT_DARK RGB565(128, 78, 32)
#define C_BOMB RGB565(36, 36, 44)
#define C_BOMB_HI RGB565(90, 90, 104)
#define C_FLAME RGB565(255, 132, 0)
#define C_FLAME_HI RGB565(255, 226, 96)
#define C_PLAYER RGB565(238, 238, 238)
#define C_PLAYER_VISOR RGB565(44, 120, 240)
#define C_PLAYER2 RGB565(255, 210, 120)
#define C_PLAYER2_VISOR RGB565(220, 55, 55)
#define C_PLAYER3 RGB565(120, 235, 130)
#define C_PLAYER3_VISOR RGB565(20, 90, 40)
#define C_PLAYER4 RGB565(205, 145, 255)
#define C_PLAYER4_VISOR RGB565(110, 40, 190)

static const uint16_t TITLE_COLORS[] = {
    RGB565(255, 140, 0), RGB565(255, 196, 0),
    RGB565(240, 80, 60), RGB565(255, 140, 0),
};

static const uint16_t PLAYER_BODY[MAX_PLAYERS] = {
    C_PLAYER, C_PLAYER2, C_PLAYER3, C_PLAYER4,
};
static const uint16_t PLAYER_VISOR[MAX_PLAYERS] = {
    C_PLAYER_VISOR, C_PLAYER2_VISOR, C_PLAYER3_VISOR, C_PLAYER4_VISOR,
};

static const char *const WIN_TEXT[] = {
    "DRAW", "P1 WINS", "P2 WINS", "P3 WINS", "P4 WINS",
};

static void text_centered(Framebuffer *fb, int cy, const char *s, uint16_t color,
                          int scale) {
    fb_text(fb, (fb->w - fb_text_width(s, scale)) / 2, cy, s, color, scale);
}

static void draw_life(Framebuffer *fb, int cx, int cy, int r, int slot, int filled) {
    if (filled) {
        fb_disc(fb, cx, cy, r, PLAYER_BODY[slot]);
        fb_rect(fb, cx - r + 2, cy - 2, 2 * r - 4, 3, PLAYER_VISOR[slot]);
    } else {
        fb_disc(fb, cx, cy, r, C_HARD_DARK);
    }
}

static void draw_hud(Framebuffer *fb) {
    const Game *g = game_state();
    int spacing = g->player_count <= 2 ? 20 : 13;
    int r = g->player_count <= 2 ? 6 : 5;
    int group = g->player_count < 2 ? 120 : fb->w / g->player_count;

    fb_rect(fb, 0, 0, fb->w, HUD_H, C_HUD_BG);
    fb_hline(fb, 0, HUD_H - 1, fb->w, C_HARD_DARK);

    for (int slot = 0; slot < g->player_count; slot++) {
        int gx = g->player_count == 1 ? 0 : slot * group;
        char label[3] = {(char)('P'), (char)('1' + slot), 0};
        if (g->player_count > 1)
            fb_text(fb, gx + (group - fb_text_width(label, 1)) / 2, 5, label,
                    PLAYER_VISOR[slot], 1);
        int x0 = g->player_count == 1
                     ? 14
                     : gx + (group - (START_LIVES - 1) * spacing) / 2;
        for (int i = 0; i < START_LIVES; i++)
            draw_life(fb, x0 + i * spacing, g->player_count > 1 ? 29 : HUD_H / 2, r,
                      slot, i < g->lives[slot]);
    }
}

static void draw_footer(Framebuffer *fb) {
    fb_rect(fb, 0, fb->h - FOOTER_H, fb->w, FOOTER_H, C_HUD_BG);
    fb_hline(fb, 0, fb->h - FOOTER_H, fb->w, C_HARD_DARK);
    text_centered(fb, fb->h - FOOTER_H + (FOOTER_H - FONT_H) / 2, "B : QUIT",
                  C_TEXT_DIM, 1);
}

static void draw_tiles(Framebuffer *fb, int oy) {
    const Game *g = game_state();
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++) {
            int px = x * TILE, py = oy + y * TILE;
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
            default:
                break;
            }
        }
}

static void draw_flames(Framebuffer *fb, int oy) {
    const Game *g = game_state();
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++) {
            if (g->flames[y][x] <= 0)
                continue;
            int px = x * TILE, py = oy + y * TILE;
            fb_rect(fb, px + 1, py + 1, TILE - 2, TILE - 2, C_FLAME);
            fb_rect(fb, px + 4, py + 4, TILE - 8, TILE - 8, C_FLAME_HI);
        }
}

static void draw_bombs(Framebuffer *fb, int oy) {
    const Game *g = game_state();
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++) {
            if (g->bombs[y][x] <= 0)
                continue;
            int cx = x * TILE + TILE / 2, cy = oy + y * TILE + TILE / 2;
            uint16_t body = g->bombs[y][x] < GAME_TICK_HZ / 2 && (g->anim_ticks >> 2) & 1
                                ? C_FLAME
                                : C_BOMB;
            fb_disc(fb, cx, cy, 6, body);
            fb_rect(fb, cx - 2, cy - 4, 2, 2, C_BOMB_HI);
            fb_vline(fb, cx + 2, cy - 8, 3, C_SOFT_DARK);
        }
}

static void draw_player(Framebuffer *fb, int oy, const Player *p, uint16_t body,
                        uint16_t visor) {
    if (!p->alive)
        return;
    int cx = (int)p->x, cy = oy + (int)p->y;
    fb_disc(fb, cx, cy, 6, body);
    fb_rect(fb, cx - 4, cy - 2, 8, 3, visor);
}

static void draw_end_screen(Framebuffer *fb, int oy) {
    const Game *g = game_state();

    int box_w = 160, box_h = 64;
    int bx = (fb->w - box_w) / 2, by = oy + (ROWS * TILE - box_h) / 2;
    fb_rect(fb, bx, by, box_w, box_h, C_HUD_BG);
    fb_rect_outline(fb, bx, by, box_w, box_h, C_TEXT);

    const char *result = g->state == ST_LOSE ? "GAME OVER"
                         : g->winner >= 0 && g->winner <= MAX_PLAYERS
                             ? WIN_TEXT[g->winner]
                             : "DRAW";
    text_centered(fb, by + 14, result, C_TEXT, 2);
    if ((g->anim_ticks >> 4) & 1)
        text_centered(fb, by + 40, "PRESS ENTER OR B", C_FLAME, 1);
}

static void draw_menu(Framebuffer *fb) {
    const Game *g = game_state();

    fb_clear(fb, C_BG);
    text_centered(fb, 66, "BOMBER", TITLE_COLORS[(g->anim_ticks >> 4) & 3], 5);

    text_centered(fb, 132, g->selected_players == 1 ? "> 1 PLAYER" : "  1 PLAYER",
                  g->selected_players == 1 ? C_FLAME : C_TEXT_DIM, 2);
    text_centered(fb, 154, g->selected_players == 2 ? "> 2 PLAYERS" : "  2 PLAYERS",
                  g->selected_players == 2 ? C_FLAME : C_TEXT_DIM, 2);
    if (game_net_enabled())
        text_centered(fb, 176, g->selected_players == 3 ? "> MULTIPLAYER" : "  MULTIPLAYER",
                      g->selected_players == 3 ? C_FLAME : C_TEXT_DIM, 2);

    text_centered(fb, 208, "W/S : SELECT   ENTER : START", C_TEXT_DIM, 1);
    text_centered(fb, 232, "P1 WASD : MOVE   E : BOMB", C_TEXT_DIM, 1);
    text_centered(fb, 244, "P2 ARROWS : MOVE   SPACE : BOMB", C_TEXT_DIM, 1);
}

static void draw_net_screen(Framebuffer *fb) {
    const Game *g = game_state();
    const char *note = game_net_note_text();
    int note_scale = fb_text_width(note, 2) <= fb->w ? 2 : 1;

    fb_clear(fb, C_BG);
    text_centered(fb, 70, g->state == ST_NET_HOST ? "HOSTING" : "MULTIPLAYER",
                  C_FLAME, 2);
    if (g->state == ST_NET_HOST) {
        text_centered(fb, 124, note[0] ? note : "WAITING FOR PLAYERS", C_TEXT,
                      note_scale);
        text_centered(fb, 180, "ENTER : START GAME", C_TEXT_DIM, 1);
        text_centered(fb, 198, "B : CANCEL", C_TEXT_DIM, 1);
    } else {
        text_centered(fb, 124, note[0] ? note : "SEARCHING FOR HOST", C_TEXT,
                      note_scale);
        text_centered(fb, 198, "B : CANCEL", C_TEXT_DIM, 1);
    }
}

static void draw_reconnect(Framebuffer *fb, int oy) {
    int box_w = 192, box_h = 68;
    int bx = (fb->w - box_w) / 2, by = oy + (ROWS * TILE - box_h) / 2;
    fb_rect(fb, bx, by, box_w, box_h, C_HUD_BG);
    fb_rect_outline(fb, bx, by, box_w, box_h, C_TEXT);
    text_centered(fb, by + 10, "RECONNECTING", C_TEXT, 2);
    text_centered(fb, by + 36, "CONNECTION LOST", C_TEXT_DIM, 1);
    text_centered(fb, by + 52, "B : CANCEL", C_FLAME, 1);
}

void game_render(Framebuffer *fb) {
    const Game *g = game_state();

    if (g->state == ST_MENU) {
        draw_menu(fb);
        return;
    }
    if (g->state == ST_NET_WAIT || g->state == ST_NET_HOST) {
        draw_net_screen(fb);
        return;
    }

    fb_clear(fb, C_BG);
    draw_hud(fb);
    draw_tiles(fb, HUD_H);
    draw_flames(fb, HUD_H);
    draw_bombs(fb, HUD_H);
    for (int slot = 0; slot < g->player_count && slot < MAX_PLAYERS; slot++)
        draw_player(fb, HUD_H, &g->players[slot], PLAYER_BODY[slot],
                    PLAYER_VISOR[slot]);
    draw_footer(fb);

    if (g->state == ST_LOSE || g->state == ST_RESULT)
        draw_end_screen(fb, HUD_H);
    else if (g->state == ST_NET_RECONNECT)
        draw_reconnect(fb, HUD_H);
}
