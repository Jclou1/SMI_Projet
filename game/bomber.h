#pragma once
#include <stdint.h>

#define TILE 16
#define COLS 15
#define ROWS 14
#define HUD_H 48
#define FOOTER_H 48
#define GAME_W (COLS * TILE)
#define GAME_H (HUD_H + ROWS * TILE + FOOTER_H)

#define START_LIVES 3

typedef enum { T_EMPTY, T_HARD, T_SOFT } Tile;
typedef enum {
    ST_MENU, ST_PLAY, ST_LOSE, ST_RESULT,
    ST_NET_WAIT, ST_NET_INVITE, ST_NET_RECONNECT
} GameState;

typedef struct {
    float x, y;
    int alive;
    int move_timer;
} Player;

typedef struct {
    GameState state;
    uint32_t rng;
    Tile tiles[ROWS][COLS];
    uint8_t flames[ROWS][COLS];
    uint8_t bombs[ROWS][COLS];
    Player pl;
    Player pl2;
    int lives;
    int lives2;
    int selected_players;
    int player_count;
    int winner;
    int anim_ticks;
} Game;

const Game *game_state(void);
void game_net_enable(int enabled);
int game_net_enabled(void);
void game_net_invite(void);
void game_net_wait(void);
void game_net_start(void);
void game_net_menu(void);
void game_net_reconnect(void);
void game_net_resume(void);
void game_net_set_state(const Game *state);
void game_net_note(const char *text);
const char *game_net_note_text(void);
