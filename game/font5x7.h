/*
 * Tiny 5x7 bitmap font (classic "glcdfont" style, column-major:
 * each byte is one column, bit 0 = top pixel).
 * Covers ASCII 0x20..0x5F (space, punctuation, digits, A-Z), which is all
 * the game needs. Uppercase fallback for lowercase input is done by fb_text.
 */
#pragma once
#include <stdint.h>

#define FONT_W 5
#define FONT_H 7

/* Returns 5-byte glyph data, or NULL for characters with no glyph. */
const uint8_t *font5x7_glyph(char c);
