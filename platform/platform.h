/*
 * Contract between the portable game loop (platform/app.c) and each target
 * platform. Implement these six functions per target:
 *
 *   platform/pc/main.c      -> SDL2 window, keyboard, frame pacing
 *   platform/stm32 (all .c) -> LTDC/SDRAM framebuffer, FreeRTOS timing,
 *                              input seam (board_input.h)
 *
 * The game itself (game/) never calls any of these directly: it only sees
 * the Input bitfield and the Framebuffer it renders into.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "game_api.h"

Framebuffer *plat_framebuffer(void);   /* backend-owned pixel buffer         */
void plat_poll_input(Input *in);       /* fill in->held[] for this frame     */
uint32_t plat_now_ms(void);            /* millisecond uptime                 */
uint32_t plat_seed(void);              /* entropy for the game RNG           */
bool plat_should_quit(void);           /* true = leave the game loop         */
void plat_present(Framebuffer *fb);    /* push the frame to the screen       */
void plat_yield(void);                 /* hand time back to the OS / pace    */

/* Portable main loop, provided by platform/app.c. Each backend's entry
 * point (SDL main, FreeRTOS task) calls this and it returns on quit. */
int app_main(void);
