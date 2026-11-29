#include "framebuffer.h"
#include "font5x7.h"

#include <math.h>
#include <string.h>

static inline int in_bounds(const Framebuffer *fb, int x, int y) {
    return x >= 0 && y >= 0 && x < fb->w && y < fb->h;
}

void fb_clear(Framebuffer *fb, uint16_t color) {
    for (int i = 0; i < fb->w * fb->h; i++)
        fb->px[i] = color;
}

void fb_pixel(Framebuffer *fb, int x, int y, uint16_t color) {
    if (in_bounds(fb, x, y))
        fb->px[y * fb->w + x] = color;
}

void fb_hline(Framebuffer *fb, int x, int y, int len, uint16_t color) {
    for (int i = 0; i < len; i++)
        fb_pixel(fb, x + i, y, color);
}

void fb_vline(Framebuffer *fb, int x, int y, int len, uint16_t color) {
    for (int i = 0; i < len; i++)
        fb_pixel(fb, x, y + i, color);
}

void fb_rect(Framebuffer *fb, int x, int y, int w, int h, uint16_t color) {
    for (int j = 0; j < h; j++)
        fb_hline(fb, x, y + j, w, color);
}

void fb_rect_outline(Framebuffer *fb, int x, int y, int w, int h, uint16_t color) {
    fb_hline(fb, x, y, w, color);
    fb_hline(fb, x, y + h - 1, w, color);
    fb_vline(fb, x, y, h, color);
    fb_vline(fb, x + w - 1, y, h, color);
}

void fb_disc(Framebuffer *fb, int cx, int cy, int r, uint16_t color) {
    for (int dy = -r; dy <= r; dy++) {
        int half = (int)sqrtf((float)(r * r - dy * dy));
        fb_hline(fb, cx - half, cy + dy, half * 2 + 1, color);
    }
}

int fb_text_width(const char *s, int scale) {
    int n = 0;
    while (*s++)
        n++;
    return n > 0 ? n * (FONT_W + 1) * scale - scale : 0;
}

void fb_text(Framebuffer *fb, int x, int y, const char *s, uint16_t color, int scale) {
    while (*s) {
        char c = *s++;
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A'); /* the font is uppercase only */
        const uint8_t *glyph = font5x7_glyph(c);
        if (!glyph) {
            x += (FONT_W + 1) * scale;
            continue;
        }
        for (int col = 0; col < FONT_W; col++)
            for (int row = 0; row < FONT_H; row++)
                if (glyph[col] & (1u << row))
                    fb_rect(fb, x + col * scale, y + row * scale, scale, scale, color);
        x += (FONT_W + 1) * scale;
    }
}
