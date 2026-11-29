/*
 * STM32 input seam.
 *
 * The PC backend fills the abstract button bitfield from the keyboard;
 * on the board, board_input_get() is the single place to do the same.
 * It is intentionally the ONLY function you need to implement to make
 * the game controllable on hardware.
 */
#pragma once
#include <stdint.h>

#include "game_api.h" /* BTN_COUNT */

/* Fill held[0..BTN_COUNT-1] with 1 for every button currently held. */
void board_input_get(uint8_t *held);
