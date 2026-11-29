/*
 * Portable RGB565 framebuffer + drawing primitives.
 *
 * The game renders into a plain pixel buffer; each platform decides where
 * that buffer lives and how it reaches the screen (SDL texture, LTDC...).
 */
#pragma once
#include <stdint.h>

/* Shared display geometry: the native resolution of the DISC1 LCD. */
#define FRAME_W 240
#define FRAME_H 320

typedef struct {
    int w, h;
    uint16_t *px; /* w * h pixels, RGB565, little-endian */
} Framebuffer;

#define RGB565(r, g, b) \
    ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xF8) >> 3)))

void fb_clear(Framebuffer *fb, uint16_t color);
void fb_pixel(Framebuffer *fb, int x, int y, uint16_t color);
void fb_hline(Framebuffer *fb, int x, int y, int len, uint16_t color);
void fb_vline(Framebuffer *fb, int x, int y, int len, uint16_t color);
void fb_rect(Framebuffer *fb, int x, int y, int w, int h, uint16_t color);
void fb_rect_outline(Framebuffer *fb, int x, int y, int w, int h, uint16_t color);
void fb_disc(Framebuffer *fb, int cx, int cy, int r, uint16_t color);
void fb_text(Framebuffer *fb, int x, int y, const char *s, uint16_t color, int scale);

/* Width in pixels that fb_text() will occupy (for centering). */
int fb_text_width(const char *s, int scale);
