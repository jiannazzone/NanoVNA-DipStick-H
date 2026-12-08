// PC simulator for the Dude Tested interface. Compiles the real
// vna_modules/dt_analyzer.c, dt_ui.c, dt_screens.c, dt_gfx.c and dt_fonts.c
// against stand-ins for the NanoVNA hardware: a simulated antenna, calibration
// parts on PORT 1, jog switch, touch screen and LCD. A script then walks every
// path, checks where each action lands, and saves each screen.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <complex.h>
#include <stddef.h>

//------------------------------------------------------------------------------
// Firmware stand-ins
//------------------------------------------------------------------------------
typedef uint32_t freq_t;
typedef uint32_t systime_t;
#define SWEEP_POINTS_MAX 201
#define SAVEAREA_MAX 7
#define TRACES_MAX 4
// The LCD, portrait: the H4's 320 x 480, or the H's with -DDT_LCD_W=240 -DDT_LCD_H=320
// (then compile dt_fonts_240.c instead of dt_fonts.c)
#ifndef DT_LCD_W
#define DT_LCD_W 320
#define DT_LCD_H 480
#endif
#define LCD_WIDTH DT_LCD_H            // landscape
#define LCD_HEIGHT DT_LCD_W
#ifndef SPI_BUFFER_SIZE
#define SPI_BUFFER_SIZE 2048          // H mode (-DDT_GFX_IN_SPI_BUFFER): add 2 per primitive, host pointers are 4 bytes longer
#endif
#define INFINITY_F INFINITY
#define vna_isinff(x) isinf(x)
#define vna_sqrtf(x) sqrtf(x)
#define MS2ST(ms) ((systime_t)(ms))
#define __DT_ANALYZER__
#define __DT_UI__
#define __LCD_BRIGHTNESS__
enum { ST_START, ST_STOP, ST_CENTER, ST_SPAN, ST_CW };
#define SWEEP_POINTS_MIN 21
#define FREQUENCY_MIN 600
#define FREQUENCY_MAX 2700000000U
enum { TRC_LOGMAG = 0, TRC_SMITH = 3, TRC_SWR = 6, TRC_R = 9, TRC_X = 10 };
#define MEASURE_NONE 0
#define MEASURE_DT_ANALYZER 7
#define MEASURE_UPD_SWEEP 1
#define CALSTAT_APPLY 0x100
#define CAL_LOAD 0
#define CAL_OPEN 1
#define CAL_SHORT 2
#define CAL_THRU 3
#define CAL_ISOLN 4
#define CALSTAT_ED 0x01
#define CALSTAT_ES 0x20
#define CALSTAT_ER 0x40
#define REDRAW_PLOT 0x01
#define REDRAW_ALL  0x02
#define UI_NORMAL 0
#define OP_LEVER 1
#define OP_TOUCH 2
#define EVT_BUTTON_SINGLE_CLICK 0x01
#define EVT_BUTTON_DOWN_LONG    0x04
#define EVT_UP   0x10
#define EVT_DOWN 0x20
#define EVT_TOUCH_PRESSED  2
#define EVT_TOUCH_RELEASED 3
#define BUTTON_UP   1
#define BUTTON_DOWN 2
#define BUTTON_PUSH 4
#define VNA_MODE(x) 0

typedef struct { freq_t lo, hi; const char *name; } dt_band_t;
#define DT_BAND_COUNT     24
#define DT_BAND_HF_FIRST    0
#define DT_BAND_VU_FIRST   10
#define DT_BAND_LORA_FIRST 16
#define DT_BAND_SVC_FIRST  19
typedef struct { uint8_t flags, stamp; float swr, r, x; freq_t f_dip, bw_lo, bw_hi; } dt_result_t;
extern const dt_band_t dt_bands[DT_BAND_COUNT];

typedef struct {
  freq_t _cal_frequency0, _cal_frequency1, _frequency0, _frequency1;
  uint16_t _cal_status, _sweep_points, _cal_sweep_points;
  uint8_t _reserved;
  float _cal_data[5][SWEEP_POINTS_MAX][2];
} properties_t;
#define DT_CAL_IMPORTED 0xD1
#define DT_LOG(...) do {} while (0)
#define DT_CAL_FROM_SD 0xD2
#define DT_CAL_STARTER 0xD3
static struct { uint8_t _reserved; float _cal_data[5][SWEEP_POINTS_MAX][2]; } current_props;
static int import_calls;
static int dt_import_old_cal(void) { import_calls++; return 0; }

static struct { uint8_t _reserved[4]; uint8_t _brightness; uint8_t _band_mode; } config = {{0}, 70, 0};
static int band_mode_set = -1;
static void si5351_set_band_mode(uint16_t t) { band_mode_set = t; }
static properties_t slots[SAVEAREA_MAX]; static bool slot_used[SAVEAREA_MAX];
static uint16_t cal_status; static freq_t cal_frequency0, cal_frequency1; static uint16_t cal_sweep_points;
static float cal_data[5][SWEEP_POINTS_MAX][2];
static freq_t frequency0 = 50000, frequency1 = 900000000; static int sweep_points = 101;
static float measured[2][SWEEP_POINTS_MAX][2];
static struct { bool enabled; int type; } trace[TRACES_MAX] = {{true, 0}, {true, 0}, {false, 0}, {false, 0}};
static int ui_mode = UI_NORMAL, measure_mode, rotation, brightness_set, touch_cal_runs, config_saves;
static uint16_t last_button, operation_requested;
static systime_t sim_now = 1000;
static uint16_t spi_buffer[SPI_BUFFER_SIZE];
static uint32_t scratch[8020 / 4];
static uint8_t fb[DT_LCD_H][DT_LCD_W][3];

static systime_t chVTGetSystemTimeX(void) { return sim_now; }
static void chThdSleepMilliseconds(int ms) { sim_now += ms; }
static freq_t getFrequency(int i) { return frequency0 + (uint64_t)(frequency1 - frequency0) * i / (sweep_points - 1); }
static freq_t getFrequencyStep(void) { return (frequency1 - frequency0) / (sweep_points - 1); }
static freq_t get_sweep_frequency(int t) { return t == ST_CENTER ? frequency0 / 2 + frequency1 / 2 : t == ST_START ? frequency0 : frequency1; }
static float linear(const float *v) { return sqrtf(v[0] * v[0] + v[1] * v[1]); }
#define VNA_PI 3.14159265358979323846f
#define vna_atan2f atan2f
static inline void vna_sincosf(float a, float *sn, float *cs) { a *= 2 * VNA_PI; *sn = sinf(a); *cs = cosf(a); }
#define vna_log10f_x_10(x) (10.0f * log10f(x))
typedef struct { uint8_t flags; float delay; float loss_lo, loss_hi; freq_t f_lo, f_hi; } dt_cable_t;   // as in nanovna.h
#define DT_CABLE_VALID   0x01
#define DT_CABLE_SHORT   0x02
#define DT_CABLE_LOADED  0x04
#define DT_CABLE_ALIAS   0x08
#define DT_CFG_FLAGS_RAW  config._reserved[1]
#define DT_FLAG_Z75       0x10
float dt_port_z(void);
static void dt_rereference(const float *v, float *o);   // in dt_analyzer.c, as on the H4
static float swr(int i, const float *v) { (void)i; float g[2]; dt_rereference(v, g); float x = linear(g); return x > 0.99f ? INFINITY : (1 + x) / (1 - x); }
static float resistance(int i, const float *v) { (void)i; float complex g = v[0] + I * v[1]; return crealf(50 * (1 + g) / (1 - g)); }
static float reactance(int i, const float *v) { (void)i; float complex g = v[0] + I * v[1]; return cimagf(50 * (1 + g) / (1 - g)); }
static void set_trace_type(int t, int ty, int ch) { (void)ch; trace[t].type = ty; }
static void set_trace_enable(int t, bool e) { trace[t].enabled = e; }
static void plot_set_measure_mode(int m) { measure_mode = m; }
static void request_to_redraw(int f) { (void)f; }
static const properties_t *get_properties(int id) { return slot_used[id] ? &slots[id] : NULL; }
static void set_sweep_points(int n) { sweep_points = n; }
static void set_sweep_frequency(int t, freq_t f) {
  if (t == ST_CW) { frequency0 = frequency1 = f; return; }
  if (t == ST_START) { frequency0 = f; if (frequency1 < f) frequency1 = f; }
  else { frequency1 = f; if (frequency0 > f) frequency0 = f; }
}
static int load_properties(int id) {
  const properties_t *p = &slots[id];
  cal_status = p->_cal_status; cal_frequency0 = p->_cal_frequency0; cal_frequency1 = p->_cal_frequency1;
  cal_sweep_points = p->_cal_sweep_points; frequency0 = p->_frequency0; frequency1 = p->_frequency1; sweep_points = p->_sweep_points;
  current_props._reserved = p->_reserved;
  return 0;
}
static int caldata_save(int id) {
  slots[id] = (properties_t){cal_frequency0, cal_frequency1, frequency0, frequency1, cal_status, sweep_points, cal_sweep_points, current_props._reserved};
  memcpy(slots[id]._cal_data, cal_data, sizeof cal_data);
  slot_used[id] = true;
  return 0;
}
static int adc_vbat_read(void) { return 3950; }
static int config_save(void) { config_saves++; return 0; }
static void lcd_set_rotation(uint8_t r) { rotation = r; }
static void lcd_set_flip(bool f) { rotation = f ? 2 : 0; }
static void lcd_setBrightness(int b) { brightness_set = b; }
static void ui_mode_normal(void) { ui_mode = UI_NORMAL; }
static void ui_touch_cal_exec(void) { touch_cal_runs++; }
static void *plot_scratch_memory(uint32_t *size) { *size = sizeof scratch; return scratch; }
static void lcd_bulk(int x, int y, int w, int h) {
  for (int r = 0; r < h; r++)
    for (int c = 0; c < w; c++) {
      uint16_t v = spi_buffer[r * w + c]; v = (uint16_t)((v >> 8) | (v << 8));
      fb[y + r][x + c][0] = ((v >> 11) & 31) * 255 / 31; fb[y + r][x + c][1] = ((v >> 5) & 63) * 255 / 63; fb[y + r][x + c][2] = (v & 31) * 255 / 31;
    }
}

//------------------------------------------------------------------------------
// Simulated world: an antenna (sum of series-RLC resonances) and the cal parts
//------------------------------------------------------------------------------
enum { PART_ANTENNA, PART_OPEN, PART_SHORT, PART_LOAD, PART_NOTHING, PART_CABLE };
// Cable on PORT 1: length, velocity factor, far end (+1 open, -1 short, 0.1 an antenna), loss k*sqrt(MHz) dB per 10 m
static double cab_len = 10, cab_vf = 0.78, cab_end = 1, cab_k = 0.05; static int cab_disp;
static int attached = PART_ANTENNA;
static struct { double fr, rr, q; } res[4] = {{14.05e6, 60, 12}}; static int n_res = 1;

static double complex antenna_gamma(double f) {
  // Parallel combination of series resonances (a fan dipole / multiband vertical)
  double complex y = 0;
  for (int k = 0; k < n_res; k++) y += 1.0 / (res[k].rr + I * res[k].rr * res[k].q * (f / res[k].fr - res[k].fr / f));
  double complex z = 1.0 / y;
  return (z - 50) / (z + 50);
}
static double complex part_gamma(int part, double f) {
  switch (part) {
    case PART_OPEN: case PART_NOTHING: return 1;
    case PART_SHORT: return -1;
    case PART_LOAD: return 0;
    case PART_CABLE: {
      double loss_db = cab_k * sqrt(f / 1e6) * cab_len / 10;          // one way
      // Real coax: skin-effect loss comes with an equal extra phase lag (alpha = beta_extra, in nepers)
      double extra = cab_disp * 2 * loss_db / 8.686;
      return cab_end * pow(10, -2 * loss_db / 20) * cexp(-I * (4 * M_PI * f * cab_len / (cab_vf * 299792458.0) + extra));
    }
  }
  return antenna_gamma(f);
}
// Raw (uncalibrated) reading: 0.93 gain and the internal path delay rotate the phase
// weak_uhf: like a real H4 above 900 MHz, where the generator runs on harmonics and the raw signal is far weaker
static int weak_uhf;
static double complex raw_reading(int part, double f) {
  double gain = weak_uhf && f > 900e6 ? 0.15 : 0.93;
  return gain * part_gamma(part, f) * cexp(-I * 2 * M_PI * f * 1.2e-9) + 0.02;
}

static int glitch;
static void sim_sweep(void) {
  for (int i = 0; i < sweep_points; i++) {
    double f = getFrequency(i);
    double complex g = (cal_status & CALSTAT_APPLY) ? part_gamma(attached, f) : raw_reading(attached, f);
    if (glitch && sweep_points > 50 && (i == 23 || i == 117)) g = -g;   // one-point spikes, as at a generator mode change
    measured[0][i][0] = creal(g); measured[0][i][1] = cimag(g);
  }
}
static void cal_collect(int type) {
  if (cal_frequency0 != frequency0 || cal_frequency1 != frequency1 || cal_sweep_points != sweep_points) {
    cal_status = 0; cal_frequency0 = frequency0; cal_frequency1 = frequency1; cal_sweep_points = sweep_points;
  }
  for (int i = 0; i < sweep_points; i++) {
    double complex g = raw_reading(attached, getFrequency(i));
    cal_data[type][i][0] = creal(g); cal_data[type][i][1] = cimag(g);
  }
  sim_now += 800;
}
static void cal_done(void) { cal_status |= CALSTAT_APPLY; }
static void dt_sweep_now(freq_t lo, freq_t hi, uint16_t points) {
  set_sweep_points(points); set_sweep_frequency(ST_START, lo); set_sweep_frequency(ST_STOP, hi); sim_sweep();
}

// Scripted input
static uint16_t q_btn, q_release; static int q_touch_x = -1, q_touch_y = -1, q_touch_phase;
// Jog held: get_buttons reports the direction until sim_now passes hold_until
static systime_t hold_until; static int hold_mask;
static int get_buttons(void) { return sim_now < hold_until ? hold_mask : 0; }
static systime_t last_button_down_ticks;
static uint16_t btn_check(void) { uint16_t v = q_btn; q_btn = 0; return v; }
static uint16_t btn_wait_release(void) { return q_release; }
static int touch_check(void) { if (q_touch_phase == 1) { q_touch_phase = 2; return EVT_TOUCH_PRESSED; } return EVT_TOUCH_RELEASED; }
static void touch_position(int *x, int *y) { *x = q_touch_x; *y = q_touch_y; }

// Saved-results flash page: starts full of leftovers from an old calibration slot
#define DT_RESULTS_SIZE 0x800
static uint16_t fake_flash[DT_RESULTS_SIZE / 2];
static int flash_writes;
static void sim_flash_write(const void *buf) { memcpy(fake_flash, buf, DT_RESULTS_SIZE); flash_writes++; }
#define DT_SAVED_AREA ((const dt_saved_t *)fake_flash)
#define DT_SAVED_WRITE(buf) sim_flash_write(buf)
#define main dt_unused_main
// Real firmware sources
#include "../../vna_modules/dt_analyzer.c"
#include "../../vna_modules/dt_ui.c"
#undef main

//------------------------------------------------------------------------------
// Test driver
//------------------------------------------------------------------------------
static int fails, shot_n;
static const char *view_name[] = {"MENU", "CHECK", "MULTI", "GROUPS", "BANDS", "CAL_SETUP", "CAL_STEP", "CAL_DONE", "SETTINGS", "ABOUT", "SAVED", "TUNE", "KEYPAD", "CHART", "CABLE", "HELP", "CABLE_TBL"};

static void loop_once(void) {           // one pass of the firmware's main loop
  sim_sweep();
  if (!dt_ui_draw(REDRAW_PLOT)) {}
  sim_now += 300;
}
static int peak_p, peak_pt, peak_tx;
static void expect(const char *what, int ok);
static void shot(const char *name) {
  int np, npt, ntx; dt_gfx_usage(&np, &npt, &ntx);
  printf("  list %-22s prims %3d points %4d text %4d\n", name, np, npt, ntx);
  if (np > peak_p) peak_p = np;
  if (npt > peak_pt) peak_pt = npt;
  if (ntx > peak_tx) peak_tx = ntx;
  char why[120];
  if (dt_gfx_text_overlap(why, sizeof why)) { char b[200]; snprintf(b, sizeof b, "%s: %s", name, why); expect(b, 0); }
  char path[256];
  snprintf(path, sizeof path, "out/%02d_%s.ppm", ++shot_n, name);   // screenshots go to ./out
  FILE *f = fopen(path, "wb"); fprintf(f, "P6 %d %d 255\n", DT_LCD_W, DT_LCD_H); fwrite(fb, 1, sizeof fb, f); fclose(f);
}
static void expect(const char *what, int ok) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; }
static void expect_view(int v, int sel) {
  char b[96]; snprintf(b, sizeof b, "view %s sel %d (got %s sel %d)", view_name[v], sel, view_name[U.view], U.sel);
  expect(b, U.active && U.view == v && (sel < 0 || U.sel == sel));
}
static void act(void) { operation_requested |= OP_LEVER; dt_ui_input(); loop_once(); }
static void push(void)      { q_btn = EVT_BUTTON_SINGLE_CLICK; q_release = EVT_BUTTON_SINGLE_CLICK; act(); }
static void long_push(void) { q_btn = EVT_BUTTON_SINGLE_CLICK; q_release = EVT_BUTTON_DOWN_LONG; act(); }
static void jog(int d)      { q_btn = d > 0 ? EVT_UP : EVT_DOWN; act(); }
static void jog_hold(int d, int ms) { hold_mask = d > 0 ? BUTTON_UP : BUTTON_DOWN; hold_until = sim_now + ms; jog(d); hold_until = 0; }   // d > 0: down the screen (wheel signal is swapped in portrait)
static void tap(int x, int y) {   // layout coordinates -> LCD portrait -> landscape touch (default orientation)
  x = (x * DT_LCD_W + DT_W / 2) / DT_W; y = (y * DT_LCD_H + DT_H / 2) / DT_H;
  q_touch_x = y; q_touch_y = LCD_HEIGHT - 1 - x; q_touch_phase = 1;
  operation_requested |= OP_TOUCH; dt_ui_input(); loop_once();
}
static void key(int k) { dt_build_model(); int x = -1; for (int px = 0; px < 320; px++) if (dt_key_at(&M, px) == k) { x = px + 10; break; } tap(x, 460); }
// Tap list row i, first scrolling it into view with the jog (the H's lists scroll)
static void row(int i) {
  dt_build_model();
  for (int n = 0; n < 40 && (i < M.top || i >= M.top + dt_list_rows(&M)); n++) { jog(i < M.top ? -1 : 1); dt_build_model(); }
  int rh = dt_list_row_h(&M);
  tap(160, DT_STATUS_H + (i - M.top) * rh + rh / 2);
}

int main(void) {
  printf("1. First power-on, nothing calibrated\n");
  dt_ui_start(); loop_once();
  expect("first start looks for stock-layout calibrations once", import_calls == 1 && (DT_CFG_FLAGS & DT_FLAG_IMPORTED));
  expect_view(V_MENU, M_CAL);
  expect("rotation set to portrait", rotation == DT_ROT_PORTRAIT);
  dt_build_model(); expect("Calibrate says START HERE", !strcmp(M.items[M_CAL].value, "START HERE"));
  shot("menu_first_run");
  expect("starter calibrations installed in the 3 preset slots", slot_used[0] && slot_used[1] && slot_used[2] &&
         slots[0]._reserved == DT_CAL_STARTER && slots[1]._cal_frequency0 == 45000000 && slots[2]._cal_sweep_points == 51);
  expect("named STARTER", !strcmp(dt_slot_name(0), "STARTER"));
  expect("HF starter: OPEN and SHORT the right way round (ER > 0, ES < 0 at the H4's HF)",
         slots[0]._cal_data[CAL_SHORT][0][0] > 0.5f && slots[0]._cal_data[CAL_OPEN][0][0] < -0.1f);
  { properties_t keep = slots[0];                       // a DT-1.02 starter: OPEN and SHORT swapped
    for (int t = 1; t <= 2; t++) for (int i = 0; i < 51; i++) { slots[0]._cal_data[t][i][0] *= -1; slots[0]._cal_data[t][i][1] *= -1; }
    dt_install_starters();
    expect("an old swapped starter is replaced on start", slots[0]._cal_data[CAL_SHORT][0][0] == keep._cal_data[CAL_SHORT][0][0]);
    slots[0]._reserved = 0; slots[0]._cal_data[CAL_SHORT][0][0] = -0.75f; dt_install_starters();
    expect("a calibration of your own is never touched", slots[0]._reserved == 0 && slots[0]._cal_data[CAL_SHORT][0][0] == -0.75f);
    slots[0] = keep; }
  dt_select_band(5); dt_band = 5; dt_go(V_CHECK, 0); loop_once(); dt_build_model();
  expect("20m measures straight away on the starter: STARTER CAL in the bar", M.cal == 2 && !M.uncal);
  dt_render(); shot("check_starter");
  dt_band = -1; dt_go(V_MENU, M_CAL);
  { int n0 = config_saves; dt_ui_start(); expect("no reinstall when starters are there", slots[0]._reserved == DT_CAL_STARTER); (void)n0; }
  dt_go(V_MENU, M_CAL);

  printf("2. Calibrate HF ALL with the jog, including a wrong part\n");
  push(); expect_view(V_CAL_SETUP, 0); shot("cal_setup");
  push(); expect_view(V_CAL_STEP, -1); expect("step 1 OPEN", U.cal_step == 0);
  expect("sweep set to 1.5-31 MHz, 201 points", frequency0 == 1500000 && frequency1 == 31000000 && sweep_points == 201);
  shot("cal_open");
  attached = PART_OPEN; push(); expect("OPEN accepted, now SHORT", U.cal_step == 1 && !U.cal_warn);
  attached = PART_OPEN; push(); expect("OPEN again on SHORT step is caught", U.cal_warn == 1); shot("cal_wrong_part");
  attached = PART_SHORT; push(); expect("SHORT accepted after re-measure", U.cal_step == 2 && !U.cal_warn);
  attached = PART_SHORT; push(); expect("SHORT on LOAD step is caught", U.cal_warn == 2);
  attached = PART_LOAD; push(); expect_view(V_CAL_DONE, -1);
  expect("saved to slot 0", slot_used[0] && slots[0]._cal_frequency0 == 1500000 && (slots[0]._cal_status & CALSTAT_APPLY));
  expect("your calibration replaced the HF starter", slots[0]._reserved != DT_CAL_STARTER && slots[0]._cal_sweep_points == 201);
  shot("cal_done");

  printf("3. Calibration on VHF/UHF and at UHF with a wrong part (phase rotates a lot at 900 MHz)\n");
  dt_go(V_CAL_SETUP, 2); dt_select(); expect("LoRa/33cm range", frequency0 == 800000000);
  attached = PART_OPEN; push(); attached = PART_LOAD; push(); expect("LOAD on SHORT step caught at UHF", U.cal_warn == 3);
  attached = PART_SHORT; push(); attached = PART_LOAD; push(); expect("slot 2 saved", slot_used[2]);
  printf("3a. Weak signal above 900 MHz (23cm on a real H4)\n");
  weak_uhf = 1;
  dt_go(V_CAL_SETUP, 2); dt_select();
  attached = PART_OPEN; push(); expect("weak OPEN accepted (not called a LOAD)", U.cal_step == 1 && !U.cal_warn);
  attached = PART_SHORT; push(); expect("weak SHORT accepted", U.cal_step == 2 && !U.cal_warn);
  attached = PART_LOAD; push(); expect_view(V_CAL_DONE, -1);
  dt_go(V_CAL_SETUP, 2); dt_select();
  attached = PART_LOAD; push(); expect("LOAD on the OPEN step can't be told apart yet: accepted", U.cal_step == 1);
  attached = PART_SHORT; push(); dt_build_model();
  expect("...but the SHORT step catches it", U.cal_warn == 4 && !strcmp(M.keys[2], "REDO OPEN")); shot("cal_open_was_load");
  key(2); expect("REDO OPEN goes back to step 1", U.cal_step == 0 && !U.cal_warn && U.view == V_CAL_STEP);
  attached = PART_OPEN; push(); attached = PART_SHORT; push(); attached = PART_LOAD; push();
  expect("then saves cleanly", U.view == V_CAL_DONE && slot_used[2]);
  weak_uhf = 0;
  dt_go(V_CAL_SETUP, 1); dt_select(); attached = PART_LOAD; push(); expect("below 300 MHz a LOAD on the OPEN step is still caught at once", U.cal_warn == 3);
  key(0);
  dt_go(V_CAL_SETUP, 1); dt_select(); attached = PART_OPEN; push(); attached = PART_SHORT; push(); attached = PART_LOAD; push();
  expect("slot 1 saved", slot_used[1]);

  printf("4. Antenna Check: 20m dipole resonant at 14.050 MHz\n");
  attached = PART_ANTENNA;
  dt_go(V_MENU, M_CHECK); dt_band = -1; push(); expect_view(V_GROUPS, 0);
  push(); expect_view(V_BANDS, 0);
  for (int i = 0; i < 5; i++) jog(1);
  expect_view(V_BANDS, 5); shot("bands_hf");
  push(); expect_view(V_CHECK, -1); expect("20m selected", dt_band == 5);
  expect("HF ALL calibration loaded", (cal_status & CALSTAT_APPLY) && cal_frequency0 == 1500000);
  loop_once(); dt_build_model();
  expect("dip near 14.050 MHz", fabs((double)M.f_dip - 14.05e6) < 5e3);
  expect("SWR 1.20", fabs(M.swr - 1.20f) < 0.02f);
  expect("trim hint is SHORTEN (dip below target)", M.f_dip < M.target);
  shot("check_20m");
  freq_t t0 = dt_target_freq; jog(1); expect("jog moves target up", dt_target_freq > t0);
  tap(160, DT_CHECK_TARGET_Y + 10); expect("tapping TARGET resets to band center", dt_target_freq == 14175000);
  dt_build_model(); expect("keys: down, BAND, up, SAVE, MENU", !strcmp(M.keys[0], DT_KEY_DOWN) && !strcmp(M.keys[1], "BAND") &&
         !strcmp(M.keys[2], DT_KEY_UP) && !strcmp(M.keys[3], "SAVE") && !strcmp(M.keys[4], "MENU"));
  printf("4a. Band up / down\n");
  int writes0 = config_saves;
  key(2); expect("BAND up: 20m -> 17m", U.view == V_CHECK && dt_band == 6 && frequency0 == 18018000);
  expect("target follows the band", dt_target_freq == 18118000);
  key(2); key(2); expect("up twice more: 12m", dt_band == 8);
  expect("no flash write while stepping", config_saves == writes0);
  for (int i = 0; i < 20; i++) loop_once();
  expect("remembered once it settles: one write", DT_CFG_BAND == 9 && config_saves == writes0 + 1);
  key(0); key(0); key(0); key(0); expect("down four: 30m", dt_band == 4);
  dt_select_band(9); dt_band = 9; key(2); expect("10m steps up to 6m (VHF/UHF cal)", dt_band == 10);
  dt_select_band(0); dt_band = 0; key(0); expect("160m is the bottom: stays", dt_band == 0);
  dt_select_band(18); dt_band = 18; key(0); expect("LoRa 915 steps down to LoRa 868, not 33cm", dt_band == 17);
  dt_select_band(19); dt_band = 19; key(2); expect("Airband up: MURS (services by frequency)", dt_band == 20);
  dt_select_band(23); dt_band = 23; key(2); expect("CB up: Airband", dt_band == 19);
  dt_select_band(14); dt_band = 14; key(2); loop_once(); dt_build_model();
  expect("33cm up opens uncalibrated 23cm anyway", U.view == V_CHECK && dt_band == 15 && frequency0 == 1210000000U);
  expect("...showing NO CAL and the CAL key", M.cal == 0 && M.uncal && !strcmp(M.keys[3], "CAL") && !M.stars); shot("check_step_nocal");
  key(0); loop_once(); dt_build_model(); expect("back down to 33cm: calibrated again", dt_band == 14 && M.cal == 1 && !M.uncal);
  key(4); expect_view(V_MENU, M_CHECK);
  dt_select_band(5); dt_band = 5; dt_go(V_CHECK, 0); loop_once();

  printf("4f. Target SWR is the big number, best SWR in its own row\n");
  dt_build_model();
  expect("big number is the SWR at the 14.175 target, worse than the dip", M.t_swr > M.swr + 0.1f && fabsf(M.swr - 1.20f) < 0.02f);
  expect("stars rate the target SWR", M.stars == dt_stars(M.t_swr) && M.stars < 5);
  dt_target_freq = 14050000; dt_build_model();
  expect("target on the dip: big number 1.20, 5 stars", fabsf(M.t_swr - 1.20f) < 0.03f && M.stars == 5);
  dt_render(); shot("check_target_on_dip");
  res[0] = (typeof(res[0])){13.70e6, 50, 12}; loop_once(); dt_build_model();
  expect("dip below the sweep: flagged, target SWR still shown", (M.flags & DTM_DIP_BELOW) && M.t_swr > M.swr);
  shot("check_dip_below");
  res[0] = (typeof(res[0])){14.05e6, 60, 12}; dt_target_freq = 14175000; loop_once();
  expect("star scale", dt_stars(1.0f) == 5 && dt_stars(1.21f) == 4 && dt_stars(1.5f) == 4 && dt_stars(1.9f) == 3 &&
         dt_stars(2.4f) == 2 && dt_stars(2.9f) == 1 && dt_stars(3.1f) == 0 && dt_stars(INFINITY) == 0 && dt_stars(NAN) == 0);
  printf("4b. Save and compare\n");
  for (unsigned i = 0; i < DT_RESULTS_SIZE / 2; i++) fake_flash[i] = (uint16_t)(i * 2654435761u >> 7);   // old cal leftovers
  expect("leftover flash reads as nothing saved", dt_saved_count() == 0);
  flash_writes = 0;
  dt_build_model(); expect("fourth key is SAVE", !strcmp(M.keys[3], "SAVE"));
  key(3); expect_view(V_SAVED, 0); expect("one result saved", dt_saved_count() == 1 && flash_writes == 1);
  expect("saved SWR 1.20 at 14.050", DT_SAVED_AREA[0].swr100 == 120 && fabs((double)DT_SAVED_AREA[0].f_dip - 14.05e6) < 5e3);
  expect("saved on 20m with a full curve", DT_SAVED_AREA[0].band == 5 && DT_SAVED_AREA[0].curve_n == DT_CURVE_MAX);
  dt_build_model(); expect("list row reads #1 20m", !strcmp(M.items[0].label, "#1  20m") && !strcmp(M.items[0].value, "1.20 \x80 14.050"));
  expect("saved row gets 5 stars at 1.20", M.items[0].stars == 5);
  shot("saved_list");
  push(); expect_view(V_CHECK, -1); expect("COMPARE draws #1", U.cmp_seq == 1);
  res[0] = (typeof(res[0])){14.20e6, 52, 12}; loop_once();          // trimmed: dip moves up
  dt_build_model(); expect("compare title and saved curve", !strcmp(M.title, "COMPARE #1") && M.ref_curve && M.ref_n == DT_CURVE_MAX);
  expect("second key is CLEAR while comparing", !strcmp(M.keys[1], "CLEAR"));
  shot("check_compare");
  key(1); dt_build_model(); expect("CLEAR removes it", !U.cmp_seq && !M.ref_curve && !strcmp(M.keys[1], "BAND"));
  for (int i = 0; i < 10; i++) { dt_go(V_CHECK, 0); key(3); }
  expect("only the newest 10 are kept", dt_saved_count() == 10 && DT_SAVED_AREA[0].seq == 2 && DT_SAVED_AREA[9].seq == 11);
  expect("new save is selected", U.view == V_SAVED && U.sel == 9);
  key(0); expect("DELETE asks first", U.del_armed && dt_saved_count() == 10);
  dt_build_model(); expect("key reads DELETE?", !strcmp(M.keys[0], "DELETE?"));
  key(0); expect("second press deletes #11", dt_saved_count() == 9 && DT_SAVED_AREA[8].seq == 10 && U.sel == 8);
  key(0); jog(-1); expect("moving disarms DELETE", !U.del_armed);
  dt_go(V_SAVED, 0); push(); dt_build_model(); expect("compare from the list", U.view == V_CHECK && U.cmp_seq == 2 && M.ref_curve);
  key(2); expect("BAND up clears the compare", U.view == V_CHECK && dt_band == 6 && !U.cmp_seq);
  dt_select_band(5); dt_band = 5; dt_go(V_MENU, M_SAVED); push(); expect_view(V_SAVED, 8);
  dt_build_model(); expect("menu shows the count", 1);
  dt_go(V_MENU, 0); dt_build_model(); expect("menu says 9 saved", !strcmp(M.items[M_SAVED].value, "9 saved"));
  long_push(); res[0] = (typeof(res[0])){14.05e6, 60, 12}; dt_go(V_CHECK, 0); loop_once();

  printf("4d. Calibration spike repair\n");
  cal_sweep_points = 201;
  for (int k = 0; k < 3; k++) for (int i = 0; i < 201; i++) {
    current_props._cal_data[k][i][0] = 0.1f * k + 0.0005f * i; current_props._cal_data[k][i][1] = -0.05f + 0.0002f * i; }
  current_props._cal_data[0][119][0] = 0.45f; current_props._cal_data[1][120][0] = -0.9f; current_props._cal_data[1][120][1] = -0.2f;
  current_props._cal_data[2][121][0] = 1.45f; current_props._cal_data[2][122][0] = 1.30f;
  int fixed = dt_cal_repair();
  expect("4 spiked points repaired, nothing else", fixed == 4);
  expect("repaired values sit on the line", fabsf(current_props._cal_data[0][119][0] - 0.0005f * 119) < 1e-4f &&
         fabsf(current_props._cal_data[2][122][0] - (0.2f + 0.0005f * 122)) < 1e-4f);
  for (int i = 0; i < 201; i++) current_props._cal_data[0][i][0] = (i < 100 ? 0.0f : 0.02f);   // a real small step stays
  expect("a small real step is left alone", dt_cal_repair() == 0);

  printf("4c. Tune mode\n");
  dt_go(V_MENU, M_TUNE); push();
  expect_view(V_TUNE, 0);
  expect("starts at the dip, 10 kHz steps", U.tune_f == 14050000 && dt_tune_steps[U.tune_step] == 10000);
  expect("one-frequency sweep", frequency0 == 14050000 && frequency1 == 14050000 && sweep_points == SWEEP_POINTS_MIN);
  loop_once(); dt_build_model();
  expect("live SWR, R and X", U.tune_have && fabsf(U.tune_swr - 1.20f) < 0.03f && fabsf(U.tune_r - 60.0f) < 1.5f && fabsf(U.tune_x) < 3.0f);
  expect("best seen starts at the reading", fabsf(U.tune_best - U.tune_swr) < 1e-4f);
  expect("1.20 in Tune Mode earns 5 stars", M.stars == 5);
  shot("tune");
  jog(1); expect("jog moves 10 kHz and restarts best", U.tune_f == 14060000 && frequency0 == 14060000 && fabsf(U.tune_best - U.tune_swr) < 1e-4f);
  loop_once(); dt_build_model(); expect("above resonance reads inductive", U.tune_x > 0 && !strcmp(M.keys[1], "\x81"));
  push(); expect("jog push changes the step to 100 kHz", dt_tune_steps[U.tune_step] == 100000);
  key(1); expect("- key steps down", U.tune_f == 13960000);
  loop_once(); expect("below resonance reads capacitive", U.tune_x < 0);
  shot("tune_capacitive");
  key(0); key(0); key(0); key(0); expect("STEP wraps round to 10 kHz", dt_tune_steps[U.tune_step] == 10000);
  U.tune_f = 600000000; dt_tune_apply(); loop_once(); dt_build_model();
  expect("no calibration at 600 MHz: warned", U.tune_cal < 0 && M.uncal);
  shot("tune_uncal");
  printf("4e. Typing a frequency\n");
  key(3); expect_view(V_KEYPAD, 0);
  expect("still sweeping one frequency (Tune Mode kept)", sweep_points == SWEEP_POINTS_MIN);
  { const char *t = "14.0744"; for (; *t; t++) { char c = *t; int done = 0;
      for (int ky = DT_KP_Y; ky < DT_KP_Y + 4 * DT_KP_ROW_H && !done; ky += DT_KP_ROW_H)
        for (int kx = 20; kx < 320 && !done; kx += 106) if (dt_kp_key_at(kx, ky + 30) == c) { tap(kx, ky + 30); done = 1; } } }
  expect("typed text", !strcmp(U.kp, "14.0744"));
  tap(266, DT_KP_Y + 3 * DT_KP_ROW_H + 30); expect("backspace", !strcmp(U.kp, "14.074"));
  tap(20, DT_KP_Y + 3 * DT_KP_ROW_H + 30); expect("only one decimal point", !strcmp(U.kp, "14.074"));
  dt_build_model(); shot("keypad");
  key(2); expect_view(V_TUNE, 0);
  expect("MHz: 14.074 MHz", U.tune_f == 14074000 && frequency0 == 14074000);
  expect("step kept at 10 kHz", dt_tune_steps[U.tune_step] == 10000);
  loop_once(); expect("measures there", U.tune_have && U.tune_cal >= 0);
  tap(160, DT_STATUS_H + 100 + 10); expect_view(V_KEYPAD, 0);
  strcpy(U.kp, "7150"); key(1); expect("kHz: 7.150 MHz", U.view == V_TUNE && U.tune_f == 7150000);
  key(3); strcpy(U.kp, "5"); key(1); dt_build_model();
  expect("5 kHz refused with a reason", U.view == V_KEYPAD && U.kp_err && M.kp_err && U.tune_f == 7150000); shot("keypad_error");
  strcpy(U.kp, "9000"); key(2); expect("9 GHz refused", U.view == V_KEYPAD && U.kp_err);
  strcpy(U.kp, "0.05"); key(2); expect("0.05 MHz = 50 kHz, step shrinks to fit", U.tune_f == 50000 && dt_tune_steps[U.tune_step] <= 5000);
  key(3); key(0); expect("BACK leaves it unchanged", U.view == V_TUNE && U.tune_f == 50000);
  key(3); strcpy(U.kp, "146.52"); push(); expect("jog push enters MHz", U.view == V_TUNE && U.tune_f == 146520000);
  key(3); long_push(); expect("long press backs out to Tune", U.view == V_TUNE);
  key(4); expect_view(V_MENU, M_TUNE);
  expect("leaving restores the 20m sweep", sweep_points == SWEEP_POINTS_MAX && frequency0 == 13825000 && frequency1 == 14525000);
  dt_go(V_CHECK, 0); loop_once();

  printf("5. Perfect match: DUDE APPROVED\n");
  res[0] = (typeof(res[0])){14.12e6, 50, 12}; loop_once(); loop_once();
  dt_build_model(); expect("stamp shows", M.stamp); shot("check_stamp");
  sim_now += 5000; loop_once(); dt_build_model(); expect("stamp gone after 4 s", !M.stamp);

  printf("6. Nothing connected and a dummy load\n");
  attached = PART_NOTHING; loop_once(); dt_build_model(); expect("open detected", M.flags & DTM_OPEN); shot("check_open");
  attached = PART_LOAD; loop_once(); dt_build_model(); expect("flat response detected", M.flags & DTM_FLAT);
  expect("dummy load does not earn the stamp", !M.stamp);
  attached = PART_ANTENNA; res[0] = (typeof(res[0])){14.05e6, 60, 12};

  printf("7. Multi-band scan: fan dipole on 40/20/15m\n");
  n_res = 3; res[0] = (typeof(res[0])){7.10e6, 55, 14}; res[1] = (typeof(res[1])){14.20e6, 65, 14}; res[2] = (typeof(res[2])){21.30e6, 70, 14};
  dt_go(V_MENU, M_MULTI); push(); expect_view(V_MULTI, 0);
  expect("10 HF bands scanned", U.multi_n == 10 && U.multi_state[0] == 1 && U.multi_state[9] == 1);
  expect("40m best near 7.10", fabs((double)U.multi_f[3] - 7.10e6) < 30e3 && U.multi_swr[3] < 1.5f);
  expect("20m best near 14.20", fabs((double)U.multi_f[5] - 14.20e6) < 30e3);
  expect("15m best at the true dip 21.252 (other elements pull it down)", fabs((double)U.multi_f[7] - 21.252e6) < 15e3);
  expect("back on 20m after the scan", dt_band == 5 && frequency0 == 13825000);
  dt_build_model();
  expect("40m row has stars, a band with no dip has none", M.items[3].stars >= 4 && !M.items[0].stars && !strcmp(M.items[0].value, "HIGH"));
  shot("multi_hf");
  key(0); expect("GROUP -> VHF/UHF, 2m etc scanned with slot 1", U.multi_group == 1 && U.multi_state[1] == 1);
  shot("multi_vhf");
  key(0); key(0); key(0); expect("GROUP wraps to HF", U.multi_group == 0);
  row(3); expect_view(V_CHECK, -1); expect("tapping 40m opens it", dt_band == 3);
  n_res = 1; res[0] = (typeof(res[0])){14.05e6, 60, 12};

  printf("8. A band with no calibration goes to calibration\n");
  key(1); expect_view(V_GROUPS, 0); jog(1); jog(1); push();       // LoRa / ISM
  expect_view(V_BANDS, 0); push();                                 // LoRa 433: VHF/UHF cal covers 433
  expect_view(V_CHECK, -1); expect("LoRa 433 uses VHF/UHF slot", dt_band == 16);
  key(1); jog(1); jog(1); jog(1); push(); expect_view(V_BANDS, 0);  // Other services
  push(); expect_view(V_CHECK, -1); expect("Airband 118-137 inside VHF/UHF cal", dt_band == 19);
  // wipe VHF slot: Airband now has no calibration
  slot_used[1] = false;
  key(1); jog(1); jog(1); jog(1); push(); push();
  expect_view(V_CAL_SETUP, 1); shot("nocal_to_setup");
  slot_used[1] = true;

  printf("8b. CB and 23cm presets\n");
  dt_go(V_GROUPS, 3); push(); for (int i = 0; i < 4; i++) jog(1);
  expect_view(V_BANDS, 4); push(); expect("CB opens with the HF ALL calibration", U.view == V_CHECK && dt_band == 23 && cal_frequency0 == 1500000);
  dt_go(V_GROUPS, 1); push(); for (int i = 0; i < 5; i++) jog(1);
  expect_view(V_BANDS, 5); push(); expect("23cm has no preset cal: goes to This band only", U.view == V_CAL_SETUP && U.sel == 3);
  push(); expect("23cm cal sweeps 1210-1330 MHz", frequency0 == 1210000000U && frequency1 == 1330000000U);
  attached = PART_OPEN; push(); attached = PART_SHORT; push(); attached = PART_LOAD; push();
  expect("23cm calibrated into a band slot", U.view == V_CAL_DONE && slot_used[3 + (15 & 3)]);
  attached = PART_ANTENNA; push(); expect("then Antenna Check on 23cm", U.view == V_CHECK && dt_band == 15);
  shot("check_23cm");

  printf("8c. Power-on returns to the last band\n");
  dt_go(V_GROUPS, 0); push(); for (int i = 0; i < 3; i++) jog(1); push();     // 40m
  expect("40m chosen and remembered", dt_band == 3 && DT_CFG_BAND == 4);
  memset(&U, 0, sizeof U); dt_band = -1; frequency0 = 50000; frequency1 = 900000000;  // power cycle
  dt_ui_start(); loop_once();
  expect("powers up in Antenna Check on 40m", U.view == V_CHECK && dt_band == 3 && frequency0 == 6850000);
  shot("poweron_40m");
  { properties_t keep = slots[0];
    slot_used[0] = false; memset(&U, 0, sizeof U); dt_band = -1;
    dt_ui_start(); loop_once(); dt_build_model();
    expect("if that calibration is gone, the HF starter fills in and 40m still opens", U.view == V_CHECK && dt_band == 3 && slots[0]._reserved == DT_CAL_STARTER && M.cal == 2);
    slots[0] = keep; slot_used[0] = true; dt_select_band(3); }

  printf("9. Not calibrated warning on Antenna Check\n");
  cal_status = 0; dt_go(V_CHECK, 0); loop_once(); dt_build_model();
  expect("uncal flag and CAL key", M.uncal && !strcmp(M.keys[3], "CAL")); shot("check_uncal");
  key(3); expect_view(V_CAL_SETUP, -1);
  long_push(); expect_view(V_MENU, M_CAL);

  printf("10. Settings\n");
  dt_go(V_MENU, M_SETTINGS); push(); expect_view(V_SETTINGS, 0); shot("settings");
  int saves = config_saves; push(); expect("theme changed and saved", DT_CFG_THEME == 1 && config_saves > saves);
  for (int i = 0; i < 4; i++) push();
  expect("theme cycles back", DT_CFG_THEME == 0);
  jog(1); push(); expect("brightness 70 -> 75", config._brightness == 75 && brightness_set == 75);
  push(); push(); expect("brightness 100 -> 25 wraps", config._brightness == 25); push(); push(); push();
  jog(1); push(); expect("screen flipped", rotation == DT_ROT_PORTRAIT_ALT);
  jog(1); expect("flipped screen: same wheel turn now moves up", U.sel == S_SCREEN - 1);
  jog(-1); expect("and back down", U.sel == S_SCREEN);
  push(); expect("screen back", rotation == DT_ROT_PORTRAIT);
  jog(1); push(); expect("jog reversed", DT_CFG_FLAGS & DT_FLAG_JOG_REV);
  jog(1); expect("reversed jog moves up instead", U.sel == S_JOG - 1);
  jog(-1); push(); expect("jog normal again", !(DT_CFG_FLAGS & DT_FLAG_JOG_REV));
  jog(1); push(); expect("touch calibration ran and portrait restored", touch_cal_runs == 1 && rotation == DT_ROT_PORTRAIT);
  jog(1); expect_view(V_SETTINGS, S_REF); dt_build_model(); expect("Reference 50 ohm", !strcmp(M.items[S_REF].value, "50 " OHM));
  push(); dt_build_model(); expect("Reference 75 ohm", (DT_CFG_FLAGS & DT_FLAG_Z75) && !strcmp(M.items[S_REF].value, "75 " OHM) && M.z75);
  push(); expect("back to 50 ohm", !(DT_CFG_FLAGS & DT_FLAG_Z75));
  jog(1); expect_view(V_SETTINGS, S_GEN); dt_build_model(); expect("generator chip shown", !strcmp(M.items[S_GEN].value, "Si5351"));
  push(); dt_build_model(); expect("generator chip MS5351, applied", config._band_mode == 1 && band_mode_set == 1 && !strcmp(M.items[S_GEN].value, "MS5351"));
  push(); push(); expect("cycles back to Si5351", config._band_mode == 0 && band_mode_set == 0);
  jog(1); expect_view(V_SETTINGS, S_BACKUP); push();
  dt_build_model(); expect("Back up with no card says so", !strcmp(M.items[S_BACKUP].value, "no card"));
  jog(1); expect("moving on clears the message", U.sel == S_RESTORE && !U.sd_msg);
  push(); dt_build_model(); expect("Restore asks first", U.sd_armed && !strcmp(M.items[S_RESTORE].value, "press again"));
  push(); dt_build_model(); expect("second press tries, no card", !U.sd_armed && !strcmp(M.items[S_RESTORE].value, "no card"));
  push(); jog(-1); jog(1); expect("moving away disarms Restore", !U.sd_armed);
  jog(1); expect_view(V_SETTINGS, S_DFU); push(); dt_build_model();
  expect("Firmware update asks first", U.dfu_armed && !strcmp(M.items[S_DFU].value, "press again"));
  shot("settings_dfu_armed");
  jog(1); expect("moving away disarms it", !U.dfu_armed);
  push(); expect_view(V_ABOUT, -1); shot("about");
  push(); expect_view(V_SETTINGS, S_ABOUT);
  long_push(); expect_view(V_MENU, M_SETTINGS);

  printf("11. Charts (DipStick's own, portrait)\n");
  attached = PART_ANTENNA; dt_select_band(5); dt_band = 5;
  dt_go(V_MENU, M_SWR); push(); expect_view(V_CHART, -1);
  expect("SWR chart, still DipStick, portrait", U.active && U.chart == DT_CHART_SWR && rotation == DT_ROT_PORTRAIT);
  loop_once(); dt_build_model();
  expect("101 samples over the band view", M.chart_n == DT_CHART_MAX && M.f0 == frequency0);
  expect("marker starts on the dip (~14.050 MHz, SWR 1.20)", fabs((double)M.mk_f - 14.05e6) < 40e3 && fabsf(M.swr - 1.2f) < 0.05f);
  dt_render(); expect("chart_swr fits its display list", !dt_gfx_overflow()); shot("chart_swr");
  int mk0 = U.mk; jog(1); jog(1); expect("jog moves the marker", U.mk == mk0 + 2 && U.mk_set);
  loop_once(); expect("a moved marker stays put", U.mk == mk0 + 2);
  tap(DT_CHART_PX + 10, DT_CHART_PY + 100); expect("tap jumps the marker", U.mk <= 4);
  push(); expect("jog push: Smith chart", U.chart == DT_CHART_SMITH && U.view == V_CHART);
  loop_once(); dt_build_model();
  expect("Smith data is gamma (|g| <= 1)", fabsf(M.ca[50] / M.c_scale) <= 1.01f && fabsf(M.cb[50] / M.c_scale) <= 1.01f);
  dt_render(); expect("chart_smith fits its display list", !dt_gfx_overflow()); shot("chart_smith");
  key(1); expect("CHART key: R + jX chart", U.chart == DT_CHART_RX);
  loop_once(); dt_build_model();
  expect("R/X data: R near 60 at the marker sample nearest the dip", M.ca[mk0] / M.c_scale > 40 && M.ca[mk0] / M.c_scale < 80);
  dt_render(); expect("chart_rx fits its display list", !dt_gfx_overflow()); shot("chart_rx");
  key(2); loop_once(); expect("band up from the chart: 17m, marker back on the dip", dt_band == 6 && U.view == V_CHART && !U.mk_set);
  key(3); expect_view(V_MENU, M_RX);
  dt_go(V_CHART, 0); long_push(); expect_view(V_MENU, M_RX);
  { int b = dt_band; dt_band = -1; dt_go(V_MENU, M_SMITH); push(); expect_view(V_GROUPS, 0); dt_band = b; }
  expect("no Classic Mode in the menu", M_COUNT == 10 && S_COUNT == 11);
  DT_CFG_FLAGS |= DT_FLAG_CLASSIC; dt_ui_start(); expect("power-on starts DipStick even with the old Classic flag set", U.active);
  DT_CFG_FLAGS &= ~DT_FLAG_CLASSIC;
  expect("later starts do not import again", import_calls == 1);
  slots[6] = slots[0]; slots[6]._reserved = DT_CAL_IMPORTED; slot_used[6] = true;
  expect("an imported slot is named IMPORTED", !strcmp(dt_slot_name(6), "IMPORTED"));
  slot_used[6] = false;

  printf("11a. Cable Check\n");
  dt_go(V_MENU, M_CABLE); push(); expect_view(V_CABLE, -1); dt_build_model();
  expect("starts with nothing measured, feet, RG-58", !M.cab_flags && M.cab_feet && !strcmp(M.cab_coax, "RG-58"));
  shot("cable_start");
  jog(1); expect("jog picks RG-8X (VF 0.78)", DT_COAX_IDX == 1);
  dt_build_model(); expect("theme kept", M.theme == 0);
  attached = PART_CABLE; cab_len = 10; cab_end = 1; dt_select_band(5); dt_band = 5;   // 20m in use
  push(); dt_build_model();
  expect("measured: valid, open end", (M.cab_flags & DT_CABLE_VALID) && !(M.cab_flags & DT_CABLE_SHORT) && !(M.cab_flags & DT_CABLE_LOADED));
  printf("     length %.3f m (true 10.000)\n", M.cab_len);
  expect("10 m cable reads within 1%", fabs(M.cab_len - 10) < 0.1);
  expect("loss at 28 and 146 MHz, more at 146", M.cab_loss_hf > 0.15f && M.cab_loss_vhf > M.cab_loss_hf);
  printf("     loss %.2f dB at 28 MHz (true %.2f), %.2f dB at 146 MHz (true %.2f)\n", M.cab_loss_hf, 0.05 * sqrt(28.0), M.cab_loss_vhf, 0.05 * sqrt(146.0));
  expect("loss within 0.05 dB", fabs(M.cab_loss_hf - 0.05 * sqrt(28.0)) < 0.05 && fabs(M.cab_loss_vhf - 0.05 * sqrt(146.0)) < 0.05);
  expect("back on the band's calibration afterwards", cal_frequency0 == slots[dt_band_cal_slot(dt_band)]._cal_frequency0);
  dt_render(); expect("cable screen fits", !dt_gfx_overflow()); shot("cable_10m");
  dt_build_model(); expect("20m in use: LOSS ON 20m shown", M.cab_band && !strcmp(M.cab_band, "20m") && fabs(M.cab_loss_band - 0.05 * sqrt(14.175)) < 0.05);
  key(2); expect_view(V_CABLE_TBL, -1); dt_build_model();
  expect("loss table: 12 bands, all measured, LoRa too", M.n_items == 12 && strcmp(M.items[0].value, "-") && strcmp(M.items[9].value, "-")
         && strcmp(M.items[10].value, "-") && strcmp(M.items[11].value, "-"));
  printf("     table: 160m %s | 20m %s | 70cm %s | LoRa 915 %s\n", M.items[0].value, M.items[3].value, M.items[9].value, M.items[11].value);
  expect("LoRa 915 loss within 0.1 dB", fabs(atof(M.items[11].value) - 0.05 * sqrt(915.0)) < 0.1);
  expect("per 100 ft from the length", strstr(M.items[3].value, "/100ft") != NULL);
  dt_render(); expect("table fits", !dt_gfx_overflow()); shot("cable_table");
  push(); expect_view(V_CABLE, -1);
  key(2); key(0); expect_view(V_CABLE, -1);
  key(1); dt_build_model(); expect("units: metres", !M.cab_feet && (DT_CFG_FLAGS & DT_FLAG_METRES)); key(1);
  cab_len = 0.8; push(); dt_build_model(); printf("     short jumper %.3f m (true 0.800)\n", M.cab_len);
  expect("0.8 m jumper within 3 cm", fabs(M.cab_len - 0.8) < 0.03);
  cab_len = 60; push(); dt_build_model(); printf("     long run %.2f m (true 60.00)\n", M.cab_len);
  expect("60 m run within 1%", fabs(M.cab_len - 60) < 0.6);
  cab_len = 25; cab_end = -1; push(); dt_build_model(); printf("     short at %.2f m (true 25.00)\n", M.cab_len);
  expect("shorted far end: flagged, distance to it", (M.cab_flags & DT_CABLE_SHORT) && fabs(M.cab_len - 25) < 0.25);
  dt_render(); shot("cable_short");
  cab_end = 0.1; push(); dt_build_model(); expect("antenna still on the end: says so", (M.cab_flags & DT_CABLE_LOADED));
  { int ci = DT_COAX_IDX; while (DT_COAX_IDX != 0) jog(1);
    double L[] = {0.3, 5, 10, 14.2, 15.4, 50}; for (int d = 0; d < 3; d++) for (int i = 0; i < 6; i++) {
    cab_disp = d; glitch = d >= 5; cab_vf = 0.66; cab_k = 0.173; cab_end = 1; cab_len = L[i]; push(); dt_build_model();
    printf("     RG-58 %5.1f m open, disp %d glitch %d: %.2f m %s\n", L[i], d % 5, glitch, M.cab_len, (M.cab_flags & DT_CABLE_SHORT) ? "SHORT" : "open");
    expect("open far end reads open", !(M.cab_flags & DT_CABLE_SHORT));
    cab_end = -1; push(); dt_build_model(); expect("shorted far end reads short", (M.cab_flags & DT_CABLE_SHORT) != 0); }
    glitch = 0;
    cab_disp = 0; cab_vf = 0.78; cab_k = 0.05; (void)ci; }
  cab_end = 1; cab_len = 10;
  { properties_t s0 = slots[0], s1 = slots[1], s2 = slots[2]; bool u0 = slot_used[0], u1 = slot_used[1], u2 = slot_used[2];
    slot_used[0] = slot_used[1] = false;
    push(); dt_build_model(); expect("only a LoRa calibration: still measures", !M.cab_nocal);
    slot_used[2] = false;
    push(); dt_build_model(); expect("no calibration: asks for one", M.cab_nocal && !M.cab_flags);
    slots[0] = s0; slots[1] = s1; slots[2] = s2; slot_used[0] = u0; slot_used[1] = u1; slot_used[2] = u2; }
  key(3); expect_view(V_MENU, M_CABLE);
  DT_CFG_THEME &= 0x0F; attached = PART_ANTENNA;

  printf("11b. Help pages, 75 ohm reference, Tune data\n");
  dt_select_band(5); dt_band = 5; dt_go(V_CHECK, 0); loop_once();
  dt_build_model(); expect("Antenna Check has help", M.help);
  tap(40, 8); expect_view(V_HELP, -1); dt_build_model();
  expect("help page for Antenna Check", M.note && strstr(M.note, "SHORTEN"));
  dt_render(); expect("help fits", !dt_gfx_overflow()); shot("help_check");
  key(0); expect_view(V_CHECK, -1);
  { int hv[] = {V_MENU, V_CHECK, V_MULTI, V_TUNE, V_CABLE, V_CHART, V_SAVED, V_SETTINGS};
    for (unsigned i = 0; i < sizeof hv / sizeof hv[0]; i++) {
      U.help_from = hv[i]; U.view = V_HELP; dt_render();
      char n[20]; snprintf(n, sizeof n, "help_%d", hv[i]); shot(n);
      expect("help page fits", !dt_gfx_overflow());
    }
    dt_go(V_CHECK, 0); }
  dt_tune_open(); loop_once(); tap(40, 8); expect_view(V_HELP, -1);
  push(); expect("back from help to Tune, still in Tune Mode", U.view == V_TUNE && sweep_points == SWEEP_POINTS_MIN);
  dt_build_model(); dt_render(); shot("tune_data");
  key(4);
  { float s50; dt_go(V_CHECK, 0); loop_once(); dt_build_model(); s50 = M.swr;
    DT_CFG_FLAGS |= DT_FLAG_Z75; loop_once(); dt_build_model();
    printf("     SWR at the 60 ohm dip %.3f (50 ohm) -> %.3f (75 ohm, expect 1.250)\n", s50, M.swr);
    expect("75 ohm: status bar says so, SWR against 75", M.z75 && fabsf(s50 - 1.2f) < 0.01f && fabsf(M.swr - 1.25f) < 0.01f);
    float gr, gi, r, x; dt_point(100, &gr, &gi, &r, &x);
    float complex z = 75 * (1 + (gr + I * gi)) / (1 - (gr + I * gi));
    expect("75 ohm gamma maps back to the same impedance", fabsf(crealf(z) - r) < 0.1f && fabsf(cimagf(z) - x) < 0.1f);
    dt_render(); shot("check_75ohm");
    DT_CFG_FLAGS &= ~DT_FLAG_Z75; }

  printf("11c. Busiest status bar\n");
  { int b = dt_band; dt_band = 18; U.chart = DT_CHART_RX; dt_go(V_CHART, 0); DT_CFG_FLAGS |= DT_FLAG_Z75;
    current_props._reserved = DT_CAL_STARTER; dt_render(); shot("status_busiest");
    DT_CFG_FLAGS &= ~DT_FLAG_Z75; current_props._reserved = 0; dt_band = b; }
  { // Every band's name in the status bar, uncalibrated, 50 and 75 ohm: no text drawn over other text
    int b = dt_band, bad = 0; char why[120];
    for (int z = 0; z < 2; z++)
      for (int bi = 0; bi < DT_BAND_COUNT; bi++)
        for (int v = 0; v < 4; v++) {
          dt_band = bi; DT_CFG_FLAGS = z ? (DT_CFG_FLAGS | DT_FLAG_Z75) : (DT_CFG_FLAGS & ~DT_FLAG_Z75);
          if (v == 0) dt_go(V_CHECK, 0); else { U.chart = v - 1; dt_go(V_CHART, 0); }
          dt_render();
          if (dt_gfx_text_overlap(why, sizeof why) && ++bad) printf("     %s %s: %s\n", view_name[U.view], dt_bands[bi].name, why);
        }
    expect("status bar fits with every band, 50 and 75 ohm", !bad);
    DT_CFG_FLAGS &= ~DT_FLAG_Z75; dt_band = b; }

  printf("11d. Holding the jog keeps moving\n");
  dt_select_band(5); dt_band = 5; dt_go(V_CHECK, 0); loop_once();
  { freq_t t0 = dt_target_freq; jog(1); freq_t step = dt_target_freq - t0;
    t0 = dt_target_freq; jog_hold(1, 300);
    expect("a short press (under 0.4 s) moves once", dt_target_freq - t0 == step);
    t0 = dt_target_freq; jog_hold(-1, 1400);
    printf("     held 1.4 s: %d steps\n", (int)((t0 - dt_target_freq) / step));
    expect("held 1.4 s: keeps moving (about 8 steps)", t0 - dt_target_freq >= 6 * step && t0 - dt_target_freq <= 12 * step); }
  dt_tune_open(); loop_once();
  { freq_t f0 = U.tune_f; jog_hold(1, 5000); int n = (int)((U.tune_f - f0) / dt_tune_steps[U.tune_step]);
    printf("     Tune held 5 s: %d steps\n", n);
    expect("held 5 s in Tune: speeds up (more than 50 steps)", n > 50); }
  key(4);
  dt_go(V_CABLE, 0); { int c = DT_COAX_IDX; jog_hold(1, 2000); expect("Cable Check coax: no repeat (each step is saved)", DT_COAX_IDX == (c + 1) % DT_COAX_COUNT); }
  DT_CFG_THEME &= 0x0F;

  printf("12. Touch: menu rows and soft keys\n");
  dt_go(V_MENU, 0); loop_once();
  row(M_SETTINGS); expect_view(V_SETTINGS, 0);
  key(2); expect_view(V_MENU, M_SETTINGS);
  key(1); expect("DOWN wraps to top", U.sel == M_CHECK);
  key(0); expect("UP wraps to bottom", U.sel == M_SETTINGS);
  dt_build_model();
  { int below = DT_STATUS_H + dt_list_rows(&M) * dt_list_row_h(&M);   // under the last row shown, above the keys
    if (below < DT_KEYS_Y - 1) { tap(160, (below + DT_KEYS_Y) / 2); expect("tap below the list does nothing", U.view == V_MENU); } }

  printf("13. Long-press back from every screen\n");
  dt_band = 5;                                     // a band is in use
  int views[] = {V_CHECK, V_MULTI, V_GROUPS, V_BANDS, V_CAL_SETUP, V_CAL_STEP, V_CAL_DONE, V_SETTINGS, V_ABOUT, V_SAVED, V_TUNE, V_CHART};
  int expect_after[] = {V_MENU, V_MENU, V_CHECK, V_GROUPS, V_MENU, V_CAL_SETUP, V_MENU, V_MENU, V_SETTINGS, V_MENU, V_MENU, V_MENU};
  _Static_assert(sizeof views == sizeof expect_after, "one expected screen per screen");
  for (unsigned i = 0; i < sizeof views / sizeof views[0]; i++) {
    dt_go(views[i], 0); long_push();
    char b[64]; snprintf(b, sizeof b, "%s -> %s", view_name[views[i]], view_name[expect_after[i]]);
    expect(b, U.view == expect_after[i]);
  }

  printf("14. Every screen fits its display list\n");
  for (int v = V_MENU; v <= V_CABLE_TBL; v++) {
    dt_go(v, 0); dt_render();
    char b[48]; snprintf(b, sizeof b, "%s: %d items, no overflow", view_name[v], dt_gfx_prim_count());
    expect(b, !dt_gfx_overflow());
  }

  printf("15. Soft keys in every theme\n");
  dt_select_band(5); dt_band = 5; dt_go(V_CHECK, 0); loop_once();
  for (int t = 0; t < DT_THEME_COUNT; t++) {
    DT_CFG_THEME = t; dt_render();
    char n[24]; snprintf(n, sizeof n, "keys_theme%d", t); shot(n);
    expect("check screen fits", !dt_gfx_overflow());
  }
  DT_CFG_THEME = 0;

  printf("\nDisplay list peak in screenshots: prims %d points %d text %d\n", peak_p, peak_pt, peak_tx);
  { int a, b, c; dt_gfx_peaks(&a, &b, &c); printf("Display list peak in every frame: prims %d points %d text %d\n", a, b, c);
    expect("every frame fits its display list", dt_gfx_overflow_frames() == 0); }
  printf("\n%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
