/*
 * Dude Tested UI drawing layer, see dt_gfx.h
 * GPL v3 or later, same as NanoVNA-D.
 */
#include <string.h>
#include <math.h>
#ifdef DT_GFX_PEAKS
#include <stdio.h>
#endif
#include "dt_gfx.h"

#ifndef DT_MAX_PRIMS
#define DT_MAX_PRIMS   150
#endif
#ifndef DT_MAX_POINTS
#define DT_MAX_POINTS  1200                     // int16 coordinates: two 101-point traces plus grid arcs
#endif
#define DT_TEXT_POOL  2048

enum { P_RECT, P_TEXT, P_POLY, P_LINE, P_HDASH, P_VDASH, P_BITS, P_CIRCLE };

// 20 bytes on the MCU: one pointer, the box, the color and four small fields
typedef struct {
  union {
    const char    *s;                    // text: s[0..b), font f
    struct { uint16_t first, n; } p;     // polygon / line: points[first..first+2n)
    const uint8_t *bits;                 // 1-bit image: b modules square, f bytes a row, scale a
    struct { int16_t cx, cy; } o;        // circle center, 1/16 px; radius w (1/16 px), thickness a
  } u;
  int16_t  x, y, w, h;                   // bounding box (rect / dash) or text origin
  dt_color_t c;
  uint8_t  type;
  uint8_t  a, b, f;                      // dash on / off, thickness, scale, text length, font, stride
} dt_prim_t;

// Fonts by index, so a text primitive holds one byte instead of a pointer
static const dt_font_t *const fonts[] = {&dt_font_huge, &dt_font_title, &dt_font_big, &dt_font_body,
                                         &dt_font_bodyb, &dt_font_small, &dt_font_star16, &dt_font_star24};
static uint8_t font_index(const dt_font_t *f) {
  for (uint8_t i = 0; i < sizeof fonts / sizeof fonts[0]; i++) if (fonts[i] == f) return i;
  return 3;                                                  // body
}

//------------------------------------------------------------------------------
// Layout to LCD. Primitives are scaled as they are added, so rendering and the
// display list work in LCD pixels. Edges are scaled, not sizes, so shapes that
// touch in the layout still touch; nothing drawn shrinks to nothing.
//------------------------------------------------------------------------------
#if DT_SCALED
static int scale_to(int v, int to, int from) {                // nearest, also below zero
  int n = v * to + from / 2;
  return n >= 0 ? n / from : -((from - 1 - n) / from);
}
#define SX(x) scale_to(x, DT_LCD_W, DT_W)
#define SY(y) scale_to(y, DT_LCD_H, DT_H)
// Line thickness: 1 and 2 stay as they are (traces stay bold), thicker ones shrink
static int thick_px(int t) { return t <= 2 ? t : (3 * t + 2) / 4; }
// Line box heights of the layout's fonts (the H4's), to centre the H's in them
static const uint8_t layout_h[] = {88, 36, 25, 17, 17, 15, 21, 30};

void dt_lcd_to_layout(int *x, int *y) { *x = scale_to(*x, DT_W, DT_LCD_W); *y = scale_to(*y, DT_H, DT_LCD_H); }
// Scaling up and back down by the same ratio returns the same LCD pixel
int dt_lcd_dx(int x, int px) { return scale_to(SX(x) + px, DT_W, DT_LCD_W); }
int dt_lcd_dy(int y, int px) { return scale_to(SY(y) + px, DT_H, DT_LCD_H); }
int dt_bits_px(int scale) { int s = (scale * DT_LCD_H + DT_H / 2) / DT_H; return s < 1 ? 1 : s; }
#else
int dt_lcd_dx(int x, int px) { return x + px; }
int dt_lcd_dy(int y, int px) { return y + px; }
int dt_bits_px(int scale) { return scale; }
#define SX(x) (x)
#define SY(y) (y)
#define thick_px(t) (t)
void dt_lcd_to_layout(int *x, int *y) { (void)x; (void)y; }
#endif

// Box edges to LCD: at least one pixel each way when the box has any size
static void scale_box(int *x, int *y, int *w, int *h) {
  int x0 = SX(*x), x1 = SX(*x + *w), y0 = SY(*y), y1 = SY(*y + *h);
  if (x1 <= x0) x1 = x0 + 1;
  if (y1 <= y0) y1 = y0 + 1;
  *x = x0; *y = y0; *w = x1 - x0; *h = y1 - y0;
}

// Display list storage lives in caller-provided memory (on the H4 it borrows the
// classic graph's point cache, so it costs no RAM of its own)
static dt_prim_t *prims;
static int16_t   *points;
static char      *text_pool;
static int        max_prims, max_points, max_text;
static int        n_prims, n_points, n_text, overflow;

void dt_gfx_set_memory(void *mem, uint32_t size) {
  uint8_t *m = (uint8_t *)mem;
  uint32_t pr = DT_MAX_PRIMS * sizeof(dt_prim_t), pt = DT_MAX_POINTS * sizeof(int16_t);
  if (size < pr + pt + 64) { prims = NULL; return; }
  prims  = (dt_prim_t *)m;                  max_prims = DT_MAX_PRIMS;
  points = (int16_t *)(m + pr);             max_points = DT_MAX_POINTS;
  text_pool = (char *)(m + pr + pt);
  max_text = size - pr - pt;
  if (max_text > DT_TEXT_POOL) max_text = DT_TEXT_POOL;
}
static dt_color_t bg_color;

static dt_prim_t *add(uint8_t type, dt_color_t c) {
  if (!prims || n_prims >= max_prims) { overflow = 1; return NULL; }
  dt_prim_t *p = &prims[n_prims++];
  p->type = type;
  p->c = c;
  return p;
}

void dt_gfx_begin(dt_color_t background) {
  n_prims = n_points = n_text = overflow = 0;
  bg_color = background;
}

int dt_gfx_prim_count(void) { return n_prims; }
void dt_gfx_usage(int *np, int *npt, int *ntx) { *np = n_prims; *npt = n_points; *ntx = n_text; }
#ifdef DT_GFX_PEAKS
static int peak_prims, peak_points, peak_text, overflow_frames;
void dt_gfx_peaks(int *np, int *npt, int *ntx) { *np = peak_prims; *npt = peak_points; *ntx = peak_text; }
int dt_gfx_overflow_frames(void) { return overflow_frames; }
#endif
int dt_gfx_overflow(void)   { return overflow; }

const char *dt_strdup(const char *s) {
  int len = strlen(s) + 1;
  if (!prims || n_text + len > max_text) { overflow = 1; return ""; }
  char *d = &text_pool[n_text];
  memcpy(d, s, len);
  n_text += len;
  return d;
}

void dt_rect(int x, int y, int w, int h, dt_color_t c) {
  if (w <= 0 || h <= 0) return;
  scale_box(&x, &y, &w, &h);
  dt_prim_t *p = add(P_RECT, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = w; p->h = h;
}

void dt_frame(int x, int y, int w, int h, int t, dt_color_t c) {
  dt_rect(x, y, w, t, c);
  dt_rect(x, y + h - t, w, t, c);
  dt_rect(x, y + t, t, h - 2 * t, c);
  dt_rect(x + w - t, y + t, t, h - 2 * t, c);
}

void dt_hline(int x, int y, int w, int t, dt_color_t c) { dt_rect(x, y, w, t, c); }
void dt_vline(int x, int y, int h, int t, dt_color_t c) { dt_rect(x, y, t, h, c); }

void dt_hdash(int x, int y, int w, int t, int on, int off, dt_color_t c) {
  scale_box(&x, &y, &w, &t);
#if DT_SCALED
  on = SX(on) > 0 ? SX(on) : 1; off = SX(off) > 0 ? SX(off) : 1;
#endif
  dt_prim_t *p = add(P_HDASH, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = w; p->h = t; p->a = on; p->b = off;
}

void dt_vdash(int x, int y, int h, int t, int on, int off, dt_color_t c) {
  scale_box(&x, &y, &t, &h);
#if DT_SCALED
  on = SY(on) > 0 ? SY(on) : 1; off = SY(off) > 0 ? SY(off) : 1;
#endif
  dt_prim_t *p = add(P_VDASH, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = t; p->h = h; p->a = on; p->b = off;
}

static dt_prim_t *add_points(uint8_t type, const int16_t *xy, int n, dt_color_t c) {
  if (n < 2 || n_points + 2 * n > max_points) { overflow = 1; return NULL; }
  dt_prim_t *p = add(type, c);
  if (!p) return NULL;
  int minx = 32767, miny = 32767, maxx = -32768, maxy = -32768;
  int16_t *dst = &points[n_points];
  for (int i = 0; i < n; i++) {
    int x = SX(xy[2 * i]), y = SY(xy[2 * i + 1]);
    if (xy != dst || DT_SCALED) { dst[2 * i] = x; dst[2 * i + 1] = y; }
    if (x < minx) minx = x;
    if (x > maxx) maxx = x;
    if (y < miny) miny = y;
    if (y > maxy) maxy = y;
  }
  p->u.p.first = n_points; p->u.p.n = n;
  n_points += 2 * n;
  p->x = minx; p->y = miny; p->w = maxx - minx + 1; p->h = maxy - miny + 1;
  return p;
}

void dt_poly(const int16_t *xy, int n, dt_color_t c) { add_points(P_POLY, xy, n, c); }

// Room for n points in the display list itself, to fill in place before
// dt_poly / dt_polyline with the same pointer (they then copy nothing)
int16_t *dt_points(int n) {
  if (!prims || n < 2 || n_points + 2 * n > max_points) { overflow = 1; return NULL; }
  return &points[n_points];
}

void dt_bits(int x, int y, const uint8_t *bits, int n, int stride, int scale, dt_color_t c) {
  if (n <= 0 || scale <= 0) return;
#if DT_SCALED
  x = SX(x); y = SY(y);
  scale = dt_bits_px(scale);                               // square modules, at least one pixel
#endif
  dt_prim_t *p = add(P_BITS, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = p->h = n * scale; p->a = scale;
  p->u.bits = bits; p->b = n; p->f = stride;
}

void dt_polyline(const int16_t *xy, int n, int thick, dt_color_t c) {
  thick = thick_px(thick);
  dt_prim_t *p = add_points(P_LINE, xy, n, c);
  if (!p) return;
  p->a = thick;
  p->x -= thick; p->y -= thick; p->w += 2 * thick; p->h += 2 * thick;
}

void dt_circle(int cx16, int cy16, int r16, int thick, dt_color_t c) {
  if (r16 <= 0 || thick <= 0) return;
#if DT_SCALED
  cx16 = cx16 * DT_LCD_W / DT_W; cy16 = cy16 * DT_LCD_H / DT_H;
  r16 = r16 * DT_LCD_H / DT_H;                             // radius: see DT_XR()
  thick = thick_px(thick);
#endif
  dt_prim_t *p = add(P_CIRCLE, c);
  if (!p) return;
  int ext = r16 + thick * 8 + 15;                      // outer edge, rounded up (1/16 px)
  p->x = (cx16 - ext) >> 4; p->y = (cy16 - ext) >> 4;
  p->w = p->h = (2 * ext >> 4) + 2;
  p->a = thick;
  p->u.o.cx = cx16; p->u.o.cy = cy16; p->w = r16;
}

static const dt_glyph_t *glyph(const dt_font_t *f, uint8_t ch) {
  if (ch < f->first || ch > f->last) ch = '?';
  if (ch < f->first || ch > f->last) return NULL;
  return &f->g[ch - f->first];
}

static int lcd_text_width(const dt_font_t *f, const char *s, int n) {
  int w = 0;
  for (; n > 0 && *s; s++, n--) {
    const dt_glyph_t *g = glyph(f, (uint8_t)*s);
    if (g) w += g->adv;
  }
  return w;
}
int dt_text_width_n(const dt_font_t *f, const char *s, int n) {
  int w = lcd_text_width(f, s, n);
#if DT_SCALED
  w = (w * DT_W + DT_LCD_W - 1) / DT_LCD_W;                // layout pixels, rounded up
#endif
  return w;
}
int dt_text_width(const dt_font_t *f, const char *s) { return dt_text_width_n(f, s, 0x7fff); }

void dt_text_n(int x, int y, const dt_font_t *f, dt_color_t c, int align, const char *s, int n) {
  if (!s || !*s || n <= 0) return;
  if (n > 255) n = 255;
  int w = lcd_text_width(f, s, n);
#if DT_SCALED
  x = SX(x);
  y = SY(y) + ((layout_h[font_index(f)] * DT_LCD_H / DT_H) - f->height) / 2;   // centred in the scaled line box
#endif
  if (align == DT_CENTER) x -= w / 2;
  else if (align == DT_RIGHT) x -= w;
  dt_prim_t *p = add(P_TEXT, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = w; p->h = f->height;
  p->u.s = s; p->b = n; p->f = font_index(f);
}

void dt_text(int x, int y, const dt_font_t *f, dt_color_t c, int align, const char *s) {
  if (s) dt_text_n(x, y, f, c, align, s, strlen(s));
}

//------------------------------------------------------------------------------
// Rendering
//------------------------------------------------------------------------------
static uint16_t *band;          // current band buffer
static int band_y, band_h;

#define SWAP16(v) ((uint16_t)(((v) >> 8) | ((v) << 8)))

static inline void put(int x, int y, dt_color_t c) {
  if ((unsigned)x >= DT_LCD_W) return;
  y -= band_y;
  if ((unsigned)y >= (unsigned)band_h) return;
  band[y * DT_LCD_W + x] = SWAP16(c);
}

static void fill(int x, int y, int w, int h, dt_color_t c) {
  int x1 = x + w, y1 = y + h;
  if (x < 0) x = 0;
  if (x1 > DT_LCD_W) x1 = DT_LCD_W;
  if (y < band_y) y = band_y;
  if (y1 > band_y + band_h) y1 = band_y + band_h;
  uint16_t v = SWAP16(c);
  for (; y < y1; y++) {
    uint16_t *row = &band[(y - band_y) * DT_LCD_W];
    for (int i = x; i < x1; i++) row[i] = v;
  }
}

// Blend color c over the band pixel with alpha a (0..15)
static inline void blend(int x, int y, dt_color_t c, int a) {
  if (a <= 0 || (unsigned)x >= DT_LCD_W) return;
  y -= band_y;
  if ((unsigned)y >= (unsigned)band_h) return;
  uint16_t *d = &band[y * DT_LCD_W + x];
  if (a >= 15) { *d = SWAP16(c); return; }
  uint16_t b = SWAP16(*d);
  int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  int fr = c >> 11, fg = (c >> 5) & 63, fb = c & 31;
  int r = (fr * a + br * (15 - a) + 7) / 15;
  int g = (fg * a + bg * (15 - a) + 7) / 15;
  int bl = (fb * a + bb * (15 - a) + 7) / 15;
  *d = SWAP16((uint16_t)((r << 11) | (g << 5) | bl));
}

static void draw_glyph(int gx, int gy, const dt_font_t *f, const dt_glyph_t *g, dt_color_t c) {
  int w = g->w, h = g->h;
  if (w == 0 || h == 0) return;
  int r0 = band_y - gy, r1 = band_y + band_h - gy;    // rows inside this band
  if (r0 < 0) r0 = 0;
  if (r1 > h) r1 = h;
  if (r0 >= r1) return;
  const uint8_t *d = f->bits + g->off;
  if (!f->rle) {
    for (int r = r0; r < r1; r++)
      for (int col = 0; col < w; col++) {
        int i = r * w + col;
        int a = (i & 1) ? (d[i >> 1] & 15) : (d[i >> 1] >> 4);
        if (a) blend(gx + col, gy + r, c, a);
      }
    return;
  }
  // Run-length: byte = value << 4 | (run - 1); decode from the start, skip rows above the band
  int pos = 0, end = r1 * w, start = r0 * w;
  while (pos < end) {
    uint8_t v = *d++;
    int a = v >> 4, n = (v & 15) + 1;
    if (a && pos + n > start) {
      for (int k = 0; k < n; k++) {
        int i = pos + k;
        if (i < start || i >= end) continue;
        blend(gx + i % w, gy + i / w, c, a);
      }
    }
    pos += n;
  }
}

static void draw_text(const dt_prim_t *p) {
  int x = p->x;
  const dt_font_t *f = fonts[p->f];
  const char *s = p->u.s;
  for (int n = p->b; n > 0 && *s; s++, n--) {
    const dt_glyph_t *g = glyph(f, (uint8_t)*s);
    if (!g) continue;
    draw_glyph(x + g->xo, p->y + g->yo, f, g, p->c);
    x += g->adv;
  }
}

// Even-odd scanline fill, sampling each row at its center
static void draw_poly(const dt_prim_t *p) {
  const int16_t *xy = &points[p->u.p.first];
  int n = p->u.p.n;
  int ya = p->y > band_y ? p->y : band_y;
  int yb = p->y + p->h < band_y + band_h ? p->y + p->h : band_y + band_h;
  for (int y = ya; y < yb; y++) {
    float sy = y + 0.5f, xs[16];
    int k = 0;
    for (int i = 0; i < n && k < 16; i++) {
      float x0 = xy[2 * i], y0 = xy[2 * i + 1];
      float x1 = xy[2 * ((i + 1) % n)], y1 = xy[2 * ((i + 1) % n) + 1];
      if ((y0 <= sy && y1 > sy) || (y1 <= sy && y0 > sy))
        xs[k++] = x0 + (sy - y0) * (x1 - x0) / (y1 - y0);
    }
    for (int i = 1; i < k; i++)                         // sort (k is tiny)
      for (int j = i; j > 0 && xs[j] < xs[j - 1]; j--) { float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
    for (int i = 0; i + 1 < k; i += 2) {
      int xa = (int)(xs[i] + 0.5f), xb = (int)(xs[i + 1] + 0.5f);
      fill(xa, y, xb - xa, 1, p->c);
    }
  }
}

// Thick line: step along the major axis, square brush
static void draw_line(const dt_prim_t *p) {
  const int16_t *xy = &points[p->u.p.first];
  int t = p->a, h0 = t / 2;
  for (int i = 0; i + 1 < p->u.p.n; i++) {
    int x0 = xy[2 * i], y0 = xy[2 * i + 1], x1 = xy[2 * i + 2], y1 = xy[2 * i + 3];
    int ymin = (y0 < y1 ? y0 : y1) - t, ymax = (y0 > y1 ? y0 : y1) + t;
    if (ymax < band_y || ymin >= band_y + band_h) continue;
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
    if (steps == 0) steps = 1;
    for (int s = 0; s <= steps; s++) {
      int x = x0 + (dx * s + (dx >= 0 ? steps / 2 : -steps / 2)) / steps;
      int y = y0 + (dy * s + (dy >= 0 ? steps / 2 : -steps / 2)) / steps;
      fill(x - h0, y - h0, t, t, p->c);
    }
  }
}

static void draw_dash(const dt_prim_t *p) {
  int period = p->a + p->b;
  if (p->type == P_HDASH) {
    for (int x = 0; x < p->w; x++)
      if (x % period < p->a) fill(p->x + x, p->y, 1, p->h, p->c);
  } else {
    int ya = p->y > band_y ? p->y : band_y;
    int yb = p->y + p->h < band_y + band_h ? p->y + p->h : band_y + band_h;
    for (int y = ya; y < yb; y++)
      if ((y - p->y) % period < p->a) fill(p->x, y, p->w, 1, p->c);
  }
}

// Circle outline: a ring of the given thickness, as one or two spans per row
static int round_px(float x) {                       // floorf(x + 0.5f), without libm
  x += 0.5f;
  int i = (int)x;
  return x < i ? i - 1 : i;
}

static void span(float xa, float xb, int y, dt_color_t c) {
  int a = round_px(xa), b = round_px(xb);
  if (b <= a) b = a + 1;                               // never a gap in the ring
  fill(a, y, b - a, 1, c);
}

static void draw_circle(const dt_prim_t *p) {
  float cx = p->u.o.cx / 16.0f, cy = p->u.o.cy / 16.0f, r = p->w / 16.0f;
  float ro = r + p->a * 0.5f, ri = r - p->a * 0.5f;
  int ya = p->y > band_y ? p->y : band_y;
  int yb = p->y + p->h < band_y + band_h ? p->y + p->h : band_y + band_h;
  for (int y = ya; y < yb; y++) {
    float dy = y + 0.5f - cy, d2 = dy * dy;
    if (d2 >= ro * ro) continue;
    float xo = dt_sqrtf(ro * ro - d2);
    if (ri > 0 && d2 < ri * ri) {
      float xi = dt_sqrtf(ri * ri - d2);
      span(cx - xo, cx - xi, y, p->c);
      span(cx + xi, cx + xo, y, p->c);
    } else
      span(cx - xo, cx + xo, y, p->c);
  }
}

// 1-bit image: runs of set modules in the rows that cross this band
static void draw_bits(const dt_prim_t *p) {
  int s = p->a, n = p->b;
  for (int r = 0; r < n; r++) {
    int y = p->y + r * s;
    if (y >= band_y + band_h || y + s <= band_y) continue;
    const uint8_t *row = p->u.bits + r * p->f;
    for (int c = 0; c < n;) {
      if (!(row[c >> 3] & (0x80 >> (c & 7)))) { c++; continue; }
      int e = c;
      while (e < n && (row[e >> 3] & (0x80 >> (e & 7)))) e++;
      fill(p->x + c * s, y, (e - c) * s, s, p->c);
      c = e;
    }
  }
}

void dt_gfx_render(int y0, int y1, uint16_t *buf, int buf_pixels, dt_flush_t flush) {
  int bh = buf_pixels / DT_LCD_W;
  if (bh < 1 || !prims) return;
  if (y0 < 0) y0 = 0;
  if (y1 > DT_LCD_H) y1 = DT_LCD_H;
  band = buf;
#ifdef DT_GFX_PEAKS
  if (n_prims > peak_prims) peak_prims = n_prims;
  if (n_points > peak_points) peak_points = n_points;
  if (n_text > peak_text) peak_text = n_text;
  if (overflow) overflow_frames++;
#endif
  for (band_y = y0; band_y < y1; band_y += bh) {
    band_h = (band_y + bh <= y1) ? bh : y1 - band_y;
    fill(0, band_y, DT_LCD_W, band_h, bg_color);
    for (int i = 0; i < n_prims; i++) {
      const dt_prim_t *p = &prims[i];
      if (p->y >= band_y + band_h || p->y + p->h <= band_y) continue;   // not in this band
      switch (p->type) {
        case P_RECT:  fill(p->x, p->y, p->w, p->h, p->c); break;
        case P_TEXT:  draw_text(p); break;
        case P_POLY:  draw_poly(p); break;
        case P_LINE:  draw_line(p); break;
        case P_HDASH:
        case P_VDASH: draw_dash(p); break;
        case P_BITS:  draw_bits(p); break;
        case P_CIRCLE: draw_circle(p); break;
      }
    }
    flush(band_y, band_h, buf);
  }
}

#ifdef DT_GFX_PEAKS
// The ink of a text primitive: the box its glyphs cover, in LCD pixels
static void text_ink(const dt_prim_t *p, int *x0, int *y0, int *x1, int *y1) {
  const dt_font_t *f = fonts[p->f];
  int x = p->x;
  *x0 = *y0 = 1 << 14; *x1 = *y1 = -(1 << 14);
  for (int n = 0; n < p->b && p->u.s[n]; n++) {
    const dt_glyph_t *g = glyph(f, (uint8_t)p->u.s[n]);
    if (!g) continue;
    if (g->w && g->h) {
      if (x + g->xo < *x0) *x0 = x + g->xo;
      if (x + g->xo + g->w > *x1) *x1 = x + g->xo + g->w;
      if (p->y + g->yo < *y0) *y0 = p->y + g->yo;
      if (p->y + g->yo + g->h > *y1) *y1 = p->y + g->yo + g->h;
    }
    x += g->adv;
  }
}

int dt_gfx_text_overlap(char *out, int len) {
  for (int i = 0; i < n_prims; i++) {
    if (prims[i].type != P_TEXT) continue;
    int a0, b0, a1, b1;
    text_ink(&prims[i], &a0, &b0, &a1, &b1);
    for (int j = i + 1; j < n_prims; j++) {
      if (prims[j].type != P_TEXT) continue;
      int c0, d0, c1, d1;
      text_ink(&prims[j], &c0, &d0, &c1, &d1);
      bool hidden = false;                       // under a box drawn between them (it is covered)
      for (int k = i + 1; k < j && !hidden; k++)
        hidden = prims[k].type == P_RECT && prims[k].x <= a0 && prims[k].y <= b0 &&
                 prims[k].x + prims[k].w >= a1 && prims[k].y + prims[k].h >= b1;
      if (!hidden && a0 < c1 && c0 < a1 && b0 < d1 && d0 < b1) {
        snprintf(out, len, "\"%.*s\" overlaps \"%.*s\"", prims[i].b, prims[i].u.s, prims[j].b, prims[j].u.s);
        return 1;
      }
    }
  }
  return 0;
}
#endif
