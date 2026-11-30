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
typedef enum { ST_MENU, ST_PLAY, ST_LOSE } GameState;

typedef struct {
    float x, y;
    int alive;
} Player;

typedef struct {
    GameState state;
    uint32_t rng;
    Tile tiles[ROWS][COLS];
    uint8_t flames[ROWS][COLS];
    uint8_t bombs[ROWS][COLS];
    Player pl;
    int lives;
    int anim_ticks;
} Game;

const Game *game_state(void);
