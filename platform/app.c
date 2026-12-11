/*
 * Portable game loop: fixed 60 Hz logic ticks, rendering as often as
 * possible. Identical behavior on every target; the only target-specific
 * part is the set of plat_* functions it calls (see platform.h).
 */
#include "platform.h"

#ifdef STM32F429xx
#include "stm32/multiplayer.h"
#endif

#include <string.h>

int app_main(void) {
    Framebuffer *fb = plat_framebuffer();
    Input in;
    memset(&in, 0, sizeof in);

    game_init(plat_seed());
#ifdef STM32F429xx
    multiplayer_init();
#endif

    uint32_t prev_ms = plat_now_ms();
    uint32_t acc = 0;
#ifdef STM32F429xx
    uint32_t last_present = prev_ms - GAME_TICK_MS;
    int redraw = 1;
#endif

    while (!plat_should_quit()) {
        uint32_t now = plat_now_ms();
        acc += now - prev_ms;
        prev_ms = now;
        if (acc > 200) /* don't build up a backlog after a stall (debugger, ...) */
            acc = 200;

        Input polled;
        memset(&polled, 0, sizeof polled);
        plat_poll_input(&polled);
        memcpy(in.held, polled.held, sizeof in.held);
        for (int i = 0; i < BTN_COUNT; i++)
            for (int p = 0; p < MAX_PLAYERS; p++)
                in.pressed[p][i] |= polled.pressed[p][i];

#ifdef STM32F429xx
        multiplayer_poll(now);
#endif
        while (acc >= GAME_TICK_MS) {
#ifdef STM32F429xx
            MultiplayerStep step = multiplayer_update(&in, now);
            if (step == MULTIPLAYER_WAITING) {
                memset(in.pressed, 0, sizeof in.pressed);
                break;
            }
            redraw = 1;
            if (step == MULTIPLAYER_LOCAL)
#endif
                game_update(&in);
            memset(in.pressed, 0, sizeof in.pressed);
            acc -= GAME_TICK_MS;
        }

#ifdef STM32F429xx
        if (redraw && now - last_present >= GAME_TICK_MS / 2)
#endif
        {
            game_render(fb);
            plat_present(fb);
#ifdef STM32F429xx
            last_present = plat_now_ms();
            redraw = 0;
#endif
        }
        plat_yield();
    }
    return 0;
}
