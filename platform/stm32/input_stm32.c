/*
 * STM32 input sources - NOT IMPLEMENTED YET (by design, see README).
 *
 * Everything routes through board_input_get(), which currently reports
 * "no buttons". Implement whichever sources you want below; the game and
 * the rest of the platform don't care where buttons come from.
 */
#include "board_input.h"

#include "stm32f4xx_hal.h"

void board_input_get(uint8_t *held) {
    /* ---------------------------------------------------------------
     * Option 1: the blue user button (B1 = PA0) as an action button.
     *
     *   if (HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) == GPIO_PIN_SET)
     *       held[BTN_A] = 1;
     *
     * B1_Pin / B1_GPIO_Port are generated in Core/Inc/main.h.
     *
     * Option 2: L3GD20 gyroscope (SPI5, CS = PC1 "NCS_MEMS_SPI").
     *   Read X/Y rate, threshold against +-THRESH_DPS to drive
     *   BTN_LEFT/RIGHT/UP/DOWN. SPI5 is already initialized by CubeMX
     *   (see platform/stm32/ili9341.c for raw SPI5 access).
     *
     * Option 3: USB Host CDC (already in the CubeMX project).
     *   The CDC receive callback delivers bytes from a companion device;
     *   map characters to buttons, e.g. 'u'/'d'/'l'/'r' -> directions,
     *   'a' -> BTN_A, 's' -> BTN_START.
     * --------------------------------------------------------------- */
    (void)held;
}
