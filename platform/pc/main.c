/*
 * PC platform backend: SDL2 window + keyboard, 60 fps pacing.
 * The portable game loop (platform/app.c) drives everything else.
 *
 * Controls: arrows/WASD move, Space (or Z/E) drops a bomb,
 * Enter starts, Esc quits.
 */
#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "../platform.h"

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static Framebuffer pc_fb;
static uint8_t input_held[BTN_COUNT]; /* last-known keyboard state */
static int quit_requested;
static uint32_t next_present;

/* ---- plat_* implementation ------------------------------------------------- */

Framebuffer *plat_framebuffer(void) { return &pc_fb; }

uint32_t plat_now_ms(void) { return SDL_GetTicks(); }

uint32_t plat_seed(void) {
    return (uint32_t)time(NULL) ^ SDL_GetTicks() ^ (uint32_t)getpid();
}

bool plat_should_quit(void) { return quit_requested; }

void plat_present(Framebuffer *f) {
    SDL_UpdateTexture(tex, NULL, f->px, f->w * 2);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
    next_present = SDL_GetTicks() + GAME_TICK_MS; /* pace to the tick rate */
}

void plat_yield(void) {
    uint32_t now = SDL_GetTicks();
    if (now < next_present)
        SDL_Delay(next_present - now);
    else
        next_present = now; /* we're late: resync instead of bursting */
}

/* ---- input ------------------------------------------------------------------ */
static const struct { SDL_Keycode key; Btn btn; } KEYMAP[] = {
    {SDLK_UP, BTN_UP},          {SDLK_w, BTN_UP},
    {SDLK_DOWN, BTN_DOWN},      {SDLK_s, BTN_DOWN},
    {SDLK_LEFT, BTN_LEFT},      {SDLK_a, BTN_LEFT},
    {SDLK_RIGHT, BTN_RIGHT},    {SDLK_d, BTN_RIGHT},
    {SDLK_SPACE, BTN_A},        {SDLK_z, BTN_A},
    {SDLK_LSHIFT, BTN_B},       {SDLK_q, BTN_B},
    {SDLK_RETURN, BTN_START},   {SDLK_KP_ENTER, BTN_START},
};

static void set_key(SDL_Keycode key, int down) {
    for (size_t i = 0; i < sizeof KEYMAP / sizeof KEYMAP[0]; i++)
        if (KEYMAP[i].key == key)
            input_held[KEYMAP[i].btn] = (uint8_t)down;
}

static void poll_events(void) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_QUIT:
            quit_requested = 1;
            break;
        case SDL_KEYDOWN:
            if (ev.key.repeat)
                break;
            if (ev.key.keysym.sym == SDLK_ESCAPE)
                quit_requested = 1;
            set_key(ev.key.keysym.sym, 1);
            break;
        case SDL_KEYUP:
            set_key(ev.key.keysym.sym, 0);
            break;
        default:
            break;
        }
    }
}

void plat_poll_input(Input *in) {
    poll_events();
    memcpy(in->held, input_held, sizeof in->held);
}

/* ---- init -------------------------------------------------------------------- */
static SDL_Renderer *make_renderer(void) {
    /* Accelerated first; fall back to software (works headless / in VMs). */
    SDL_Renderer *r = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    return r ? r : SDL_CreateRenderer(win, -1, 0);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0"); /* crisp pixels */

    win = SDL_CreateWindow("Bomber", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           FRAME_W * 2, FRAME_H * 2, SDL_WINDOW_SHOWN);
    if (!win) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return 1;
    }
    ren = make_renderer();
    if (!ren) {
        SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
        return 1;
    }
    SDL_RenderSetLogicalSize(ren, FRAME_W, FRAME_H); /* 2x integer scaling */

    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565,
                            SDL_TEXTUREACCESS_STREAMING, FRAME_W, FRAME_H);
    if (!tex) {
        SDL_Log("SDL_CreateTexture failed: %s", SDL_GetError());
        return 1;
    }

    pc_fb.w = FRAME_W;
    pc_fb.h = FRAME_H;
    pc_fb.px = malloc((size_t)FRAME_W * FRAME_H * 2);
    if (!pc_fb.px) {
        SDL_Log("out of memory");
        return 1;
    }

    app_main(); /* the portable game loop; returns when plat_should_quit() */

    free(pc_fb.px);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
