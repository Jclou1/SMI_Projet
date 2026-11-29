/*
 * Minimal ILI9341 command driver: switch the panel to RGB-DE mode so the
 * LTDC pixel stream becomes visible. Register sequence follows the ST
 * BSP for the 32F429I-DISCO/DISC1 board.
 *
 * NOTE: this is the one file that cannot be verified without the board.
 * If the screen stays dark/white, first re-check:
 *   - LCD power/backlight Enable line (PF10 on this board, active high),
 *   - the SPI5 clock phase if you change the CubeMX SPI settings,
 *   - gamma/0xC0-0xC7 power values for your specific panel revision.
 */
#include "ili9341.h"

#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"

extern SPI_HandleTypeDef hspi5; /* set up by MX_SPI5_Init() */

/* LCD-RGB control lines from the CubeMX project:
 *   PC2  = CSX  (chip select, active low)
 *   PD13 = WRX/DCX (0 = command byte, 1 = data byte) */
#define CSX_PORT GPIOC
#define CSX_PIN GPIO_PIN_2
#define DCX_PORT GPIOD
#define DCX_PIN GPIO_PIN_13

static void gpio_init(void) {
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    GPIO_InitTypeDef g = {0};
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;

    g.Pin = CSX_PIN;
    HAL_GPIO_Init(CSX_PORT, &g);
    g.Pin = DCX_PIN;
    HAL_GPIO_Init(DCX_PORT, &g);

    HAL_GPIO_WritePin(CSX_PORT, CSX_PIN, GPIO_PIN_SET);   /* deselected */
    HAL_GPIO_WritePin(DCX_PORT, DCX_PIN, GPIO_PIN_RESET);
}

static void cs_select(int sel) {
    HAL_GPIO_WritePin(CSX_PORT, CSX_PIN, sel ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

static void spi_tx(const uint8_t *b, uint16_t n) {
    HAL_SPI_Transmit(&hspi5, (uint8_t *)b, n, 100);
}

static void lcd_cmd(uint8_t c) {
    cs_select(1);
    HAL_GPIO_WritePin(DCX_PORT, DCX_PIN, GPIO_PIN_RESET); /* command */
    spi_tx(&c, 1);
    HAL_GPIO_WritePin(DCX_PORT, DCX_PIN, GPIO_PIN_SET);
    cs_select(0);
}

static void lcd_data(const uint8_t *d, uint16_t n) {
    cs_select(1);
    HAL_GPIO_WritePin(DCX_PORT, DCX_PIN, GPIO_PIN_SET); /* data */
    spi_tx(d, n);
    cs_select(0);
}

/* One register write: command byte + payload + settle delay. */
typedef struct {
    uint8_t cmd;
    uint8_t data[15];
    uint8_t len;
    uint8_t delay_ms;
} Reg;

static const Reg INIT_SEQ[] = {
    {0x11, {0}, 0, 120}, /* exit sleep - must come first, 120 ms */
    {0xCB, {0x39, 0x2C, 0x00, 0x34, 0x02}, 5, 0},  /* power control A   */
    {0xCF, {0x00, 0xC1, 0x30}, 3, 0},              /* power control B   */
    {0xE8, {0x85, 0x00, 0x78}, 3, 0},              /* driver timing A   */
    {0xEA, {0x00, 0x00}, 2, 0},                    /* driver timing B   */
    {0xED, {0x64, 0x03, 0x12, 0x81}, 4, 0},        /* power on sequence */
    {0xF7, {0x20}, 1, 0},                          /* pump ratio        */
    {0xC0, {0x23}, 1, 0},                          /* VRH               */
    {0xC1, {0x10}, 1, 0},                          /* GVDD              */
    {0xC5, {0x3E, 0x28}, 2, 0},                    /* VCOM              */
    {0xC7, {0x86}, 1, 0},                          /* VCOMH             */
    {0x36, {0x48}, 1, 0},                          /* MADCTL: portrait, BGR */
    {0x3A, {0x55}, 1, 0},                          /* 16 bpp (MCU + RGB) */
    {0xB0, {0x00}, 1, 0},                          /* RGB interface: DE mode */
    {0xB1, {0x00, 0x18}, 2, 0},                    /* frame rate        */
    {0xB6, {0x08, 0x82, 0x27}, 3, 0},              /* display function  */
    {0x26, {0x01}, 1, 0},                          /* gamma set         */
    {0xE0, {0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00}, 15, 0}, /* gamma + */
    {0xE1, {0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F}, 15, 0}, /* gamma - */
    {0x29, {0}, 0, 20}, /* display on */
};

void ili9341_init(void) {
    gpio_init();

    for (unsigned i = 0; i < sizeof INIT_SEQ / sizeof INIT_SEQ[0]; i++) {
        const Reg *r = &INIT_SEQ[i];
        lcd_cmd(r->cmd);
        if (r->len)
            lcd_data(r->data, r->len);
        if (r->delay_ms)
            osDelay(r->delay_ms);
    }
}
