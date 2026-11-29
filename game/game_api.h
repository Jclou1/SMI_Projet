/*
 * Contract between the portable game and the platform it runs on.
 *
 * The platform (platform/pc, platform/stm32, ...) owns the event loop and
 * calls these three functions. The game never touches SDL, HAL, or FreeRTOS.
 */
#pragma once
#include <stdint.h>

#include "framebuffer.h"

/* Fixed logic rate: the platform calls game_update() exactly GAME_TICK_HZ
 * times per second (see platform/app.c) and renders as often as it can. */
#define GAME_TICK_HZ 60
#define GAME_TICK_MS (1000 / GAME_TICK_HZ)

/* Abstract buttons: every platform maps its real devices onto these. */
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
    uint8_t held[BTN_COUNT];    /* set by the platform's plat_poll_input()  */
    uint8_t pressed[BTN_COUNT]; /* edge-detected each tick by platform/app.c */
} Input;

void game_init(uint32_t seed);        /* called once, before the first tick */
void game_update(const Input *in);    /* one fixed logic tick               */
void game_render(Framebuffer *fb);    /* draw the current state             */
