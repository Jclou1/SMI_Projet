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
        memcpy(in.held2, polled.held2, sizeof in.held2);
        for (int i = 0; i < BTN_COUNT; i++) {
            in.pressed[i] |= polled.pressed[i];
            in.pressed2[i] |= polled.pressed2[i];
        }

        while (acc >= GAME_TICK_MS) {
#ifdef STM32F429xx
            if (!multiplayer_update(&in, now))
#endif
                game_update(&in);
            memset(in.pressed, 0, sizeof in.pressed);
            memset(in.pressed2, 0, sizeof in.pressed2);
            acc -= GAME_TICK_MS;
        }

        game_render(fb);
        plat_present(fb);
        plat_yield();
    }
    return 0;
}
