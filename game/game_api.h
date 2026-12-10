#pragma once

#include <stdint.h>

#include "framebuffer.h"

#define GAME_TICK_HZ 60
#define GAME_TICK_MS (1000 / GAME_TICK_HZ)

#define MAX_PLAYERS 4

typedef enum {
    BTN_UP,
    BTN_DOWN,
    BTN_LEFT,
    BTN_RIGHT,
    BTN_A,
    BTN_B,
    BTN_START,
    BTN_COUNT
} Btn;

typedef struct {
    uint8_t held[MAX_PLAYERS][BTN_COUNT];
    uint8_t pressed[MAX_PLAYERS][BTN_COUNT];
} Input;

void game_init(uint32_t seed);
void game_update(const Input *in);
void game_render(Framebuffer *fb);
