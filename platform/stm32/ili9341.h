/*
 * ILI9341 panel bring-up for the STM32F429I-DISC1 display.
 *
 * On this board the LCD controller is wired two ways at once:
 *   - SPI5        -> command interface (register writes)
 *   - LTDC pins   -> RGB565 parallel pixel stream
 * CubeMX already initializes LTDC + DMA2D + SDRAM (framebuffer at
 * 0xD0000000) and SPI5. The only missing step is telling the ILI9341
 * to accept the external RGB pixel stream - that is what this driver does.
 */
#pragma once

void ili9341_init(void); /* call once, after the kernel is running */
