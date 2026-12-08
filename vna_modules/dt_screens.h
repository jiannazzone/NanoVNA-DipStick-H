/*
 * Dude Tested UI screens. Builds each screen's display list from a plain data
 * model (dt_model_t), so the same code draws on the NanoVNA-H4 and on a PC.
 * GPL v3 or later, same as NanoVNA-D.
 */
#pragma once
#include "dt_gfx.h"

typedef struct {
  const char *name;
  dt_color_t bg, panel, text, strong, muted, para, border, rule, accent, accent_text,
             on_accent, good, warn, trace_color, band_fill, two_line;
} dt_theme_t;

#define DT_THEME_COUNT 5
extern const dt_theme_t dt_themes[DT_THEME_COUNT];

enum {
  DT_SCR_MENU = 0,     // main menu
  DT_SCR_CHECK,        // antenna check
  DT_SCR_LIST,         // generic list (band groups, bands, calibration setup, settings)
  DT_SCR_CAL_STEP,     // calibration: attach OPEN / SHORT / LOAD
  DT_SCR_CAL_DONE,     // calibration saved
  DT_SCR_ABOUT,        // version and credits
  DT_SCR_TUNE,         // one frequency, live
  DT_SCR_KEYPAD,       // type a frequency
  DT_SCR_CHART,        // SWR, Smith or R / X chart with a marker
  DT_SCR_CABLE,        // cable length, loss and far end
  DT_SCR_HELP,         // help text for a screen (note), paragraphs split by '\n'
};

enum { DT_CHART_SWR = 0, DT_CHART_SMITH, DT_CHART_RX, DT_CHART_COUNT };

// Analyzer result flags (same meaning as in dt_analyzer.c)
#define DTM_DIP_BELOW  0x01
#define DTM_DIP_ABOVE  0x02
#define DTM_BW_VALID   0x04
#define DTM_BW_EDGE_LO 0x08
#define DTM_BW_EDGE_HI 0x10
#define DTM_FLAT       0x20
#define DTM_OPEN       0x40
#define DTM_VALID      0x80

#define DT_LIST_MAX   12
// Glyphs outside ASCII in the DipStick fonts
#define OHM    "\x7f"
#define MDOT   "\x80"
#define MINUS  "\x81"
#define NDASH  "\x83"

#define DT_CURVE_MAX  64
#define DT_CHART_MAX  101
// Chart samples are stored as 16-bit value * scale: SWR to 32 (the chart tops out at 10), gamma to +-1,
// R and X to +-5461 ohm (past the R + jX chart's top scale, 5000)
#define DT_CHART_SCALE_SWR    1000.0f
#define DT_CHART_SCALE_SMITH  16384.0f
#define DT_CHART_SCALE_RX     6.0f
static inline int16_t dt_chart_q(float v, float scale) {
  v *= scale;
  if (!(v < 32767.0f)) return 32767;                     // also infinity and NaN
  if (v < -32767.0f) return -32767;
  return (int16_t)(v + (v < 0 ? -0.5f : 0.5f));
}

typedef struct {
  const char *label;
  const char *value;     // right-hand text, may be NULL
  uint8_t value_good;    // draw value in the "good" color
  uint8_t value_warn;    // draw value in the "warn" color
  uint8_t stars;         // 1-5: star rating drawn left of the value, 0 none
} dt_item_t;

typedef struct {
  uint8_t screen, theme;
  // status bar
  const char *title;           // e.g. "ANTENNA CHECK"
  const char *band;            // e.g. "20m" or NULL
  int8_t cal;                  // 1 ok, 2 starter (approximate), 0 none, -1 not shown
  uint8_t help;                // a help page exists: tap the title for it
  uint8_t z75;                 // 75 ohm reference in use
  int8_t battery;              // percent, -1 unknown
  // keys along the bottom (up to 5, last one is the main action); NULL = unused.
  // DT_KEY_DOWN / DT_KEY_UP draw as a triangle instead of text.
  const char *keys[5];
  uint8_t key_wide_last;       // 1: last key takes double width (3 keys)
  // antenna check
  uint8_t flags;
  float swr, r, x, swr_edge_lo, swr_edge_hi;   // swr: best (at the dip); r, x: at the dip
  float t_swr, t_r, t_x;       // at the target frequency (the big number and the impedance row)
  uint32_t f_dip, bw, target, f0, f1, band_lo, band_hi;
  union {                      // one or the other per screen (the model is rebuilt for each view)
    float curve[DT_CURVE_MAX];   // antenna check: SWR across the sweep
    struct {                     // charts, as value * c_scale (dt_chart_q): SWR / gamma real / R
      int16_t ca[DT_CHART_MAX];  //                                          -   / gamma imag / X
      int16_t cb[DT_CHART_MAX];
    };
  };
  float c_scale;
  uint8_t curve_n;
  uint8_t stamp;               // DUDE APPROVED easter egg visible
  uint8_t uncal;               // no calibration loaded: show a warning instead of the trim hint
  uint8_t stars;               // star rating of the dip, 0 none
  // saved result drawn under the live curve (compare)
  const uint16_t *ref_curve;   // SWR x100 per point, NULL = none
  uint8_t ref_n;
  uint32_t ref_f0, ref_f1;
  const char *ref_label;       // e.g. "#3  1.20 @ 14.050"
  // tune mode (uses swr, r, x, uncal; flags DTM_VALID / DTM_OPEN)
  uint32_t tune_f, tune_step;
  float tune_best;             // lowest SWR seen at this frequency, 0 = none
  // charts (also use f0, f1, band_lo, band_hi; marker values in swr, r, x)
  uint8_t chart, chart_n, mk;  // chart type, samples, marker sample
  uint32_t mk_f;               // marker frequency (ca, cb: with curve above)
  // cable check
  uint8_t cab_flags;           // DT_CABLE_* (0 = not measured yet), plus busy below
  uint8_t cab_busy, cab_feet, cab_nocal;
  float cab_len;               // metres
  float cab_vf;
  const char *cab_coax;
  float cab_loss_hf, cab_loss_vhf;   // dB one way at 28 and 146 MHz, < 0 = not measured
  const char *cab_band;        // band in use, for the "LOSS ON" row (NULL: none or not measured)
  float cab_loss_band;
  uint8_t cab_band_hf;         // the band in use is below 45 MHz
  // keypad
  const char *kp_text;         // digits typed so far
  const char *kp_err;          // why the last entry was refused, or NULL
  // list screens (menu, bands, setup, settings)
  dt_item_t items[DT_LIST_MAX];
  uint8_t n_items, sel, numbered;   // sel 0xFF: a table, nothing to select
  uint8_t top;                 // first row shown (lists scroll on the H)
  const char *note;            // description under the list
  // calibration
  uint8_t cal_step;            // 0 open, 1 short, 2 load
  uint8_t cal_done_mask;       // bit per finished step
  uint8_t cal_warn;            // 0 none, else what the part reads like: 1 open, 2 short, 3 load; 4 the OPEN step was a load
  uint8_t cal_busy;            // measuring now
  const char *cal_name;        // e.g. "HF ALL"
  uint32_t cal_lo, cal_hi;
  uint16_t cal_points;
  const char *cal_bands;       // e.g. "160m - 10m"
  const char *cal_band_list[12];
  uint8_t cal_band_n;
  // about
  const char *version;
} dt_model_t;

// Build the display list for the model's screen (call dt_gfx_render after)
void dt_screen_build(const dt_model_t *m);

// Layout constants shared with touch handling
#define DT_STATUS_H   22
// The soft keys: 36 px tall on the H4; on the H 48 layout px (32 on its LCD), easier to hit
#if DT_SCALED
#define DT_KEYS_Y     432
#else
#define DT_KEYS_Y     444
#endif
#define DT_KEYS_H     (DT_H - DT_KEYS_Y)
#define DT_MENU_ROW_H 36
#define DT_CHECK_ROW_H    29                              // Antenna Check detail rows
#define DT_CHECK_TARGET_Y (DT_STATUS_H + 100 + 4 * DT_CHECK_ROW_H)   // the TARGET row
// Charts: plot area (SWR and R/X use a frame inside it, Smith the whole height)
#define DT_CHART_Y    116
#define DT_CHART_H    296
#define DT_CHART_PX   12                                // SWR, R/X frame
#define DT_CHART_PY   (DT_CHART_Y + 4)
#define DT_CHART_PW   296
#define DT_CHART_PH   270
// Sample nearest a touch on the chart, or -1
int dt_chart_hit(const dt_model_t *m, int x, int y);

// Frequency keypad: 3 x 4 grid of 1-9, ".", 0, backspace
#define DT_KP_LEN     10
#define DT_KP_MIN     10000                             // 10 kHz
#define DT_KP_Y       128
#if DT_SCALED
#define DT_KP_ROW_H   73                                // clear of the H's taller keys
#else
#define DT_KP_ROW_H   76
#endif
// Key under a touch: '0'-'9', '.', '<' (backspace) or 0 for none
char dt_kp_key_at(int x, int y);
#define DT_KEY_DOWN   "\x01"
#define DT_KEY_UP     "\x02"
#define DT_LIST_ROW_H 38
// The H: rows of a list you select from are two lines, the label and its value
// below, tall enough to tap, and the list scrolls to keep the selection shown
#define DT_ROW2_H     68                                // six rows above the keys
// Row height of the model's list, and how many rows are shown from m->top.
// Drawing and touch both use these, so a tap lands on the row drawn there.
int dt_list_row_h(const dt_model_t *m);
int dt_list_rows(const dt_model_t *m);
// Which soft key a touch at x falls on (0..3), given the model's key layout
// Star rating for a band's best SWR: 5 at 1.2 or lower, 4 to 1.5, 3 to 2.0,
// 2 to 2.5, 1 to 3.0, 0 above 3
int dt_stars(float swr);
int dt_key_at(const dt_model_t *m, int x);

// Number formatting without printf (keeps float printf code out of flash)
char *dt_fmt_uint(char *p, uint32_t v);
char *dt_fmt_fixed(char *p, float v, int decimals);
char *dt_fmt_freq(char *p, uint32_t hz);     // "14.050 MHz", "595 kHz"
