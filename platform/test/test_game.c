/*
 * Headless game-core test: compiles the portable game/ sources alone
 * (no SDL, no HAL) and drives game_update()/game_render() with scripted
 * input. Run via `just test`.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "bomber.h"
#include "game_api.h"

static uint16_t px[FRAME_W * FRAME_H];
static Framebuffer fb = {FRAME_W, FRAME_H, px};
static Input in;

/* Bomb fuse length is private to bomber.c; mirror the value here. */
#define FUSE (2 * GAME_TICK_HZ)

int main(void) {
    game_init(42);
    assert(game_state()->state == ST_MENU);
    game_render(&fb); /* menu must render without crashing */

    /* START starts the game */
    memset(&in, 0, sizeof in);
    in.pressed[BTN_START] = 1;
    game_update(&in);
    memset(&in, 0, sizeof in);
    assert(game_state()->state == ST_PLAY);

    /* walls stop the player: spawn (1,1) cell center is at x=24,
     * the left border wall stops the hitbox around x=22 */
    for (int i = 0; i < 120; i++) {
        in.held[BTN_LEFT] = 1;
        game_update(&in);
        memset(&in, 0, sizeof in);
    }
    assert(game_state()->pl.x > 21.5f && game_state()->pl.x < 23.0f);

    /* walking right moves freely */
    for (int i = 0; i < 30; i++) {
        in.held[BTN_RIGHT] = 1;
        game_update(&in);
        memset(&in, 0, sizeof in);
    }
    assert(game_state()->pl.x > 40.0f);

    /* dropping a bomb on yourself eventually kills you */
    in.pressed[BTN_A] = 1;
    game_update(&in);
    memset(&in, 0, sizeof in);
    int placed = 0;
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS; x++)
            if (game_state()->bombs[y][x] > 0)
                placed++;
    assert(placed == 1);

    for (int i = 0; i < FUSE + 10; i++)
        game_update(&in);
    assert(game_state()->state == ST_LOSE);
    game_render(&fb);

    /* back to menu, then a fresh game */
    in.pressed[BTN_START] = 1;
    game_update(&in);
    assert(game_state()->state == ST_MENU);
    in.pressed[BTN_START] = 1;
    game_update(&in);
    assert(game_state()->state == ST_PLAY);
    assert(game_state()->pl.alive == 1);

    printf("game core tests passed\n");
    return 0;
}
