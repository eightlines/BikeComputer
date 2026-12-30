#pragma once
#include <stdint.h>

typedef struct {
    uint8_t ch, w, h;
    int16_t x, y;  // top-left of the bitmap, relative to the pen on the baseline
    uint8_t advance;
    uint32_t offset;
} glyph_t;

typedef struct {
    const glyph_t *glyphs;
    int count;
    int cap_height;
    const uint8_t *data;
} font_t;

extern const font_t font_big;    // gear number: digits and "-"
extern const font_t font_bpm;    // heart rate: digits and "-"
extern const font_t font_mid;    // digits, space, "-", "/", ":" and the multiplication sign
extern const font_t font_ratio;  // digits, space, "-", ".", "/" and the multiplication sign
extern const font_t font_small;  // printable ASCII
