/*
 * STM32 platform backend (STM32F429I-DISC1, FreeRTOS).
 *
 * - Framebuffer: the LTDC layer configured by CubeMX scans out SDRAM at
 *   0xD0000000 continuously, so "presenting" is free: the game draws
 *   straight into video memory.
 * - Time: HAL_GetTick (1 ms), paced with osDelay inside the game task.
 * - Input: delegated to board_input_get() in input_stm32.c.
 */
#include <string.h>

#include "board_input.h"
#include "cmsis_os2.h"
#include "platform.h"
#include "stm32f4xx_hal.h"

#include "bomber.h" /* GAME_W / GAME_H */

/* Framebuffer: first bytes of the 8 MiB SDRAM, as configured in CubeMX
 * (LTDC layer 0, FBStartAdress 0xD0000000, RGB565, 240x320). */
static Framebuffer fb = {GAME_W, GAME_H, (uint16_t *)0xD0000000};

Framebuffer *plat_framebuffer(void) { return &fb; }

uint32_t plat_now_ms(void) { return HAL_GetTick(); }

uint32_t plat_seed(void) {
    /* Uptime + CRC unit output is plenty for a game RNG. */
    return HAL_GetTick() ^ 0x9E3779B9u ^ (uint32_t)CRC->DR;
}

bool plat_should_quit(void) { return false; /* firmware never quits */ }

void plat_present(Framebuffer *f) {
    (void)f; /* LTDC streams the SDRAM continuously - nothing to push */
}

void plat_yield(void) { osDelay(1); }

void plat_poll_input(Input *in) {
    memset(in->held, 0, BTN_COUNT);
    board_input_get(in->held);
}
