/*
 * Portable game loop: fixed 60 Hz logic ticks, rendering as often as
 * possible. Identical behavior on every target; the only target-specific
 * part is the set of plat_* functions it calls (see platform.h).
 */
#include "platform.h"

#include <string.h>

/* Edge detection: pressed[] = held this tick && not held last tick. */
static void input_commit(Input *in) {
    static uint8_t prev[BTN_COUNT];
    for (int i = 0; i < BTN_COUNT; i++)
        in->pressed[i] = (uint8_t)(in->held[i] && !prev[i]);
    memcpy(prev, in->held, sizeof prev);
}

int app_main(void) {
    Framebuffer *fb = plat_framebuffer();
    Input in;
    memset(&in, 0, sizeof in);

    game_init(plat_seed());

    uint32_t prev_ms = plat_now_ms();
    uint32_t acc = 0;

    while (!plat_should_quit()) {
        uint32_t now = plat_now_ms();
        acc += now - prev_ms;
        prev_ms = now;
        if (acc > 200) /* don't build up a backlog after a stall (debugger, ...) */
            acc = 200;

        memset(in.held, 0, sizeof in.held);
        plat_poll_input(&in);
        input_commit(&in);

        while (acc >= GAME_TICK_MS) {
            game_update(&in);
            acc -= GAME_TICK_MS;
        }

        game_render(fb);
        plat_present(fb);
        plat_yield();
    }
    return 0;
}
