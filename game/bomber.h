/*
 * BOMBER - a small bomb-dropping game, portable game core.
 *
 * Pure C: no HAL, no FreeRTOS, no SDL. Everything the game knows about the
 * outside world is an Input bitfield, a Framebuffer, and a tick counter.
 */
#pragma once
#include <stdint.h>

/* Playfield geometry: 15x17 tiles of 16px below a 48px HUD = 240x320. */
#define TILE 16
#define COLS 15
#define ROWS 17
#define HUD_H 48
#define GAME_W (COLS * TILE)           /* 240  */
#define GAME_H (HUD_H + ROWS * TILE)   /* 320  */

#define MAX_BOMBS 4
#define MAX_ENEMIES 4

typedef enum { T_EMPTY, T_HARD, T_SOFT, T_EXIT } Tile;
typedef enum { ST_MENU, ST_PLAY, ST_WIN, ST_LOSE } GameState;

typedef struct {
    int tx, ty;  /* grid cell */
    int fuse;    /* ticks left; <= 0 means the slot is free */
} Bomb;

typedef struct {
    float x, y;     /* pixel center inside the playfield */
    int tx, ty;     /* cell the enemy is in / leaving */
    int ttx, tty;   /* cell the enemy walks toward */
    int dx, dy;     /* walking direction */
    int alive;
} Enemy;

typedef struct {
    float x, y;   /* pixel center inside the playfield */
    int alive;
    int on_bomb;  /* standing on the tile of the bomb just dropped */
    int bomb_tx, bomb_ty;
} Player;

typedef struct {
    GameState state;
    uint32_t rng;

    Tile tiles[ROWS][COLS];
    uint8_t flames[ROWS][COLS]; /* ticks left on burning cells */
    Bomb bombs[MAX_BOMBS];
    int max_bombs;
    Player pl;
    Enemy enemies[MAX_ENEMIES];
    int n_enemies;

    int exit_tx, exit_ty; /* cell hiding the exit door */
    int time_left;        /* ticks */
    int score;
    int anim;             /* free-running tick counter for animations */
} Game;

/* The renderer reads the state through this. */
const Game *game_state(void);
