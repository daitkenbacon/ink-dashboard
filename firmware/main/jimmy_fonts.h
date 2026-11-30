#pragma once
#include <stdint.h>
typedef struct {uint32_t offset;int16_t x,y;uint16_t w,h,advance;} glyph_t;
typedef struct {const uint8_t *bits;const glyph_t *glyphs;uint16_t height;} bitmap_font_t;
extern const bitmap_font_t jf_tiny;
extern const bitmap_font_t jf_meta;
extern const bitmap_font_t jf_body;
extern const bitmap_font_t jf_medium;
extern const bitmap_font_t jf_headline;
extern const bitmap_font_t jf_strip;
extern const bitmap_font_t jf_weather;
extern const bitmap_font_t jf_time;
