#include <string.h>

#include "cmsis_os2.h"
#include "FreeRTOS.h"
#include "task.h"
#include "guitar.h"
#include "lcd_driver.h"
#include "main.h"
#include "numpad.h"
#include "platform.h"
#include "spi.h"
#include "uart.h"
#include "usbh_core.h"

#define DIRECTION_HOLD_MS 60u
#define ESCAPE_TIMEOUT_MS 100u
#define MAX_INPUT_BYTES 128u

#define FRAMEBUFFER_FRONT 0xD0000000u
#define FRAMEBUFFER_BACK (FRAMEBUFFER_FRONT + FRAME_W * FRAME_H * sizeof(uint16_t))

extern LTDC_HandleTypeDef hltdc;
extern USBH_HandleTypeDef hUsbHostHS;

static Framebuffer fb = {FRAME_W, FRAME_H, (uint16_t *)FRAMEBUFFER_BACK};
static uint32_t last_direction[2][4];
static uint8_t direction_active[2][4];
static uint8_t escape_state;
static uint32_t escape_started;
/* Etat d'entree partage entre NumpadTask, GuitarTask (producteurs) et
 * GameTask (consommateur) : protege par input_mutex, pas par une section
 * critique, afin de synchroniser deux taches differentes (ou plus). */
static uint32_t numpad_pressed;
static uint32_t guitar_pressed;
static uint32_t guitar_held;

static osMutexId_t input_mutex;
static const osMutexAttr_t input_mutex_attr = {
    .name = "InputMutex",
    .attr_bits = osMutexPrioInherit,
};

static void numpad_input(char key) {
    Btn btn;
    switch (key) {
    case '2': btn = BTN_UP; break;
    case '8': btn = BTN_DOWN; break;
    case '4': btn = BTN_LEFT; break;
    case '6': btn = BTN_RIGHT; break;
    case '5': btn = BTN_A; break;
    case '*': btn = BTN_B; break;
    case '#': btn = BTN_START; break;
    default: return;
    }
    if (osMutexAcquire(input_mutex, osWaitForever) == osOK)
    {
        numpad_pressed |= 1u << btn;
        osMutexRelease(input_mutex);
    }
}

static void guitar_input(GuitarEventType_t event, uint8_t frets,
                         uint8_t changed_frets, GuitarStrumDirection_t strum) {
    uint32_t pressed = 0;
    uint32_t held = 0;

    if (frets & GUITAR_FRET_YELLOW) held |= 1u << BTN_LEFT;
    if (frets & GUITAR_FRET_BLUE) held |= 1u << BTN_RIGHT;
    if (event == GUITAR_EVENT_FRET_PRESSED) {
        if (changed_frets & GUITAR_FRET_GREEN) pressed |= 1u << BTN_A;
        if (changed_frets & GUITAR_FRET_RED) pressed |= 1u << BTN_START;
        if (changed_frets & GUITAR_FRET_YELLOW) pressed |= 1u << BTN_LEFT;
        if (changed_frets & GUITAR_FRET_BLUE) pressed |= 1u << BTN_RIGHT;
        if (changed_frets & GUITAR_FRET_ORANGE) pressed |= 1u << BTN_B;
    } else if (event == GUITAR_EVENT_STRUM) {
        if (strum == GUITAR_STRUM_UP) pressed |= 1u << BTN_UP;
        if (strum == GUITAR_STRUM_DOWN) pressed |= 1u << BTN_DOWN;
    }

    if (osMutexAcquire(input_mutex, osWaitForever) == osOK)
    {
        guitar_pressed |= pressed;
        guitar_held = held;
        osMutexRelease(input_mutex);
    }
}

void STM32_InputInit(void) {
    input_mutex = osMutexNew(&input_mutex_attr);
    if (input_mutex == NULL)
        Error_Handler();
    Numpad_SetGameCallback(numpad_input);
    Guitar_SetGameCallback(guitar_input);
}

static void lcd_register(uint8_t reg, const uint8_t *data, unsigned len) {
    HAL_GPIO_WritePin(WRX_DCX_GPIO_Port, WRX_DCX_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(CSX_GPIO_Port, CSX_Pin, GPIO_PIN_RESET);
    SPI_Transmit(&reg, 1);
    HAL_GPIO_WritePin(CSX_GPIO_Port, CSX_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(WRX_DCX_GPIO_Port, WRX_DCX_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(CSX_GPIO_Port, CSX_Pin, GPIO_PIN_RESET);
    SPI_Transmit((uint8_t *)data, len);
    HAL_GPIO_WritePin(CSX_GPIO_Port, CSX_Pin, GPIO_PIN_SET);
}

Framebuffer *plat_framebuffer(void) {
    static const uint8_t memory_access[] = {0xC8};
    static const uint8_t rgb_interface[] = {0xC2};
    static const uint8_t display_function[] = {0x0A, 0xA7, 0x27, 0x04};
    static const uint8_t interface_control[] = {0x01, 0x00, 0x06};

    memset((void *)FRAMEBUFFER_FRONT, 0, FRAME_W * FRAME_H * sizeof(uint16_t));
    fb_clear(&fb, 0);
    lcd_register(LCD_MAC, memory_access, sizeof memory_access);
    lcd_register(LCD_RGB_INTERFACE, rgb_interface, sizeof rgb_interface);
    lcd_register(LCD_DFC, display_function, sizeof display_function);
    lcd_register(LCD_INTERFACE, interface_control, sizeof interface_control);
    LCD_SetAddress(0, 0, FRAME_W - 1, FRAME_H - 1);
    return &fb;
}

uint32_t plat_now_ms(void) { return HAL_GetTick(); }

uint32_t plat_seed(void) { return HAL_GetTick() ^ 0x9E3779B9u ^ CRC->DR; }

bool plat_should_quit(void) { return false; }

void plat_present(Framebuffer *f) {
    if (HAL_LTDC_SetAddress(&hltdc, (uint32_t)f->px, 0) != HAL_OK)
        Error_Handler();
    f->px = f->px == (uint16_t *)FRAMEBUFFER_FRONT
                ? (uint16_t *)FRAMEBUFFER_BACK : (uint16_t *)FRAMEBUFFER_FRONT;
}

void plat_yield(void) { osDelay(1); }

static void direction(Input *in, int player, Btn btn, uint32_t now) {
    if (!direction_active[player][btn] ||
        now - last_direction[player][btn] >= DIRECTION_HOLD_MS)
        in->pressed[player][btn] = 1;
    last_direction[player][btn] = now;
    direction_active[player][btn] = 1;
}

static void input_byte(Input *in, uint8_t byte, uint32_t now) {
    if (escape_state && now - escape_started >= ESCAPE_TIMEOUT_MS)
        escape_state = 0;

    if (escape_state == 1) {
        escape_state = 0;
        if (byte == '[' || byte == 'O') {
            escape_state = 2;
            return;
        }
    }
    if (escape_state == 2) {
        escape_state = 0;
        switch (byte) {
        case 'A': direction(in, 1, BTN_UP, now); break;
        case 'B': direction(in, 1, BTN_DOWN, now); break;
        case 'C': direction(in, 1, BTN_RIGHT, now); break;
        case 'D': direction(in, 1, BTN_LEFT, now); break;
        }
        return;
    }

    switch (byte) {
    case 0x1b: escape_state = 1; escape_started = now; break;
    case 'w': case 'W': direction(in, 0, BTN_UP, now); break;
    case 's': case 'S': direction(in, 0, BTN_DOWN, now); break;
    case 'a': case 'A': direction(in, 0, BTN_LEFT, now); break;
    case 'd': case 'D': direction(in, 0, BTN_RIGHT, now); break;
    case 'e': case 'E': in->pressed[0][BTN_A] = 1; break;
    case 'b': case 'B': in->pressed[0][BTN_B] = 1; break;
    case ' ': in->pressed[1][BTN_A] = 1; break;
    case '\r': case '\n': in->pressed[0][BTN_START] = 1; break;
    }
}

void plat_poll_input(Input *in) {
    uint32_t now = plat_now_ms();
    uint32_t pressed = 0, held = 0;
    uint8_t byte;
    memset(in, 0, sizeof *in);

    if (osMutexAcquire(input_mutex, osWaitForever) == osOK)
    {
        if (!hUsbHostHS.device.is_connected) {
            guitar_pressed = 0;
            guitar_held = 0;
        }
        pressed = numpad_pressed | guitar_pressed;
        held = guitar_held;
        numpad_pressed = 0;
        guitar_pressed = 0;
        osMutexRelease(input_mutex);
    }

    for (int btn = 0; btn < BTN_COUNT; btn++) {
        in->pressed[0][btn] = (pressed >> btn) & 1u;
        in->held[0][btn] = (held >> btn) & 1u;
    }

    for (unsigned i = 0; i < MAX_INPUT_BYTES && UART5_LireOctet(&byte); i++)
        input_byte(in, byte, now);
}
