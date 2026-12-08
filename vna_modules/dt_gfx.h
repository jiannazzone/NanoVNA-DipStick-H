/*
 * Dude Tested UI drawing layer: a small display list rendered in horizontal
 * strips (bands) into one pixel buffer, then sent to the LCD. Everything in a
 * band is composed before it is sent, so anti-aliased text blends into the
 * real background and nothing flickers.
 *
 * Pure C with no firmware dependencies, so it also runs on a PC to render
 * pixel-exact previews.
 *
 * GPL v3 or later, same as NanoVNA-D.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "dt_fonts.h"

#define DT_W 320
#define DT_H 480

// The LCD. Every screen is laid out at DT_W x DT_H; on a smaller LCD (the 2.8"
// NanoVNA-H: 240 x 320) dt_gfx scales the layout as it is drawn, 3/4 across and
// 2/3 down, and the fonts are cut for that size (dt_fonts_240.c).
#ifndef DT_LCD_W
#define DT_LCD_W DT_W
#define DT_LCD_H DT_H
#endif
#define DT_SCALED (DT_LCD_W != DT_W || DT_LCD_H != DT_H)
// A horizontal length in layout pixels that draws as long as r vertical ones
// (a circle's radius across): r on the H4, 8/9 r on the H
#define DT_XR(r) ((r) * (float)(DT_LCD_H * DT_W) / (float)(DT_H * DT_LCD_W))
// Touch: LCD portrait pixels to layout pixels
void dt_lcd_to_layout(int *x, int *y);

// Math for DipStick's screens. On the H (no FPU, 116 KB of flash) libm's float
// functions would add about 2 KB; the firmware's own (vna_math.c) are linked
// already. Elsewhere, and in the simulator, libm.
#ifdef NANOVNA_H_DT
float vna_sqrtf(float x);
float vna_atan2f(float y, float x);
float vna_log10f_x_10(float x);
#define dt_sqrtf(x)     vna_sqrtf(x)
#define dt_atan2f(y, x) vna_atan2f(y, x)
#define dt_log10f(x)    (0.1f * vna_log10f_x_10(x))
#else
#define dt_sqrtf(x)     sqrtf(x)
#define dt_atan2f(y, x) atan2f(y, x)
#define dt_log10f(x)    log10f(x)
#endif

typedef uint16_t dt_color_t;                 // standard RGB565
#define DT_RGB(r, g, b) ((dt_color_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

enum { DT_LEFT = 0, DT_CENTER = 1, DT_RIGHT = 2 };

// Memory for the display list (prims, points, text). Must be set before the
// first frame; DT_GFX_MEMORY bytes are enough for any screen.
#define DT_GFX_MEMORY 7168
void dt_gfx_set_memory(void *mem, uint32_t size);

// Start a new frame (clears the display list)
void dt_gfx_begin(dt_color_t background);

// Primitives (coordinates in layout pixels, DT_W x DT_H)
void dt_rect(int x, int y, int w, int h, dt_color_t c);
void dt_frame(int x, int y, int w, int h, int t, dt_color_t c);
void dt_hline(int x, int y, int w, int t, dt_color_t c);
void dt_vline(int x, int y, int h, int t, dt_color_t c);
void dt_hdash(int x, int y, int w, int t, int on, int off, dt_color_t c);
void dt_vdash(int x, int y, int h, int t, int on, int off, dt_color_t c);
void dt_poly(const int16_t *xy, int n, dt_color_t c);                 // filled polygon, n points
void dt_polyline(const int16_t *xy, int n, int thick, dt_color_t c);  // open line, n points
// Room for n points (x, y pairs) in the display list, NULL if full: fill it, then
// pass it to dt_poly / dt_polyline (no copy, no buffer of the caller's own)
int16_t *dt_points(int n);
void dt_circle(int cx16, int cy16, int r16, int thick, dt_color_t c);  // outline; center and radius in 1/16 px
// 1-bit image (n x n modules, rows of `stride` bytes, MSB first, 1 = drawn), each module scale x scale px
void dt_bits(int x, int y, const uint8_t *bits, int n, int stride, int scale, dt_color_t c);
int  dt_bits_px(int scale);          // a module's size on the LCD (scale, unless the layout is scaled)
// The layout x (y) that lands px LCD pixels right of (below) where layout x (y) does:
// for shapes that must come out an exact LCD size (x + px when nothing is scaled)
int  dt_lcd_dx(int x, int px);
int  dt_lcd_dy(int y, int px);
// Text: y is the top of the font's line box; x is the anchor for the alignment
// The string is referenced, not copied: it must stay valid until the frame is
// rendered (a literal, the model's, or one from dt_strdup)
void dt_text(int x, int y, const dt_font_t *f, dt_color_t c, int align, const char *s);
void dt_text_n(int x, int y, const dt_font_t *f, dt_color_t c, int align, const char *s, int n);   // first n chars
int  dt_text_width(const dt_font_t *f, const char *s);               // in layout pixels
int  dt_text_width_n(const dt_font_t *f, const char *s, int n);
// Copy a string into the frame's text pool (for strings built on the stack)
const char *dt_strdup(const char *s);

// Render LCD rows [y0, y1) through a pixel buffer of buf_pixels pixels.
// flush() receives each finished band: pixels are byte-swapped RGB565, ready for the LCD.
typedef void (*dt_flush_t)(int y, int h, const uint16_t *buf);
void dt_gfx_render(int y0, int y1, uint16_t *buf, int buf_pixels, dt_flush_t flush);

// Frame statistics (for tests)
int dt_gfx_prim_count(void);
int dt_gfx_overflow(void);
// Display list in use by this frame: primitives, point coordinates (int16), text pool bytes
void dt_gfx_usage(int *prims, int *points, int *text);
#ifdef DT_GFX_PEAKS
void dt_gfx_peaks(int *prims, int *points, int *text);   // largest over every frame rendered (tests)
int  dt_gfx_overflow_frames(void);                        // frames that did not fit (tests)
// Text drawn over other text in this frame: the first pair's strings in out, 0 if none (tests)
int  dt_gfx_text_overlap(char *out, int len);
#endif
