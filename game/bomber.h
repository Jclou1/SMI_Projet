/*
 * BOMBER - a small bomb-dropping game, portable game core.
 *
 * Pure C: no HAL, no FreeRTOS, no SDL. Everything the game knows about the
 * outside world is an Input bitfield, a Framebuffer, and a tick counter.
 */
#pragma once
#include <stdint.h>

/* Playfield geometry: 15x14 tiles of 16px between a 48px HUD on top and a
 * 48px overlay on the bottom (reserved for the future multiplayer UI)
 * = 240x320. */
#define TILE 16
#define COLS 15
#define ROWS 14
#define HUD_H 48
#define FOOTER_H 48
#define GAME_W (COLS * TILE)                    /* 240 */
#define GAME_H (HUD_H + ROWS * TILE + FOOTER_H) /* 320 */

#define START_LIVES 3

typedef enum { T_EMPTY, T_HARD, T_SOFT, T_EXIT } Tile;
typedef enum { ST_MENU, ST_PLAY, ST_WIN, ST_LOSE } GameState;

typedef struct {
    float x, y;   /* pixel center inside the playfield */
    int alive;
} Player;

typedef struct {
    GameState state;
    uint32_t rng;

    Tile tiles[ROWS][COLS];
    uint8_t flames[ROWS][COLS]; /* ticks left on burning cells */
    uint8_t bombs[ROWS][COLS];  /* fuse ticks left; 0 = no bomb here */
    Player pl;
    int lives; /* tries left, including the current one */

    int exit_tx, exit_ty; /* cell hiding the exit door */
    int anim;             /* free-running tick counter for animations */
} Game;

/* The renderer reads the state through this. */
const Game *game_state(void);
