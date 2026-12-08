/*
 * Dude Tested antenna analysis for NanoVNA-D
 *
 * Finds the SWR dip in the current S11 sweep (with sub-point interpolation),
 * the 2:1 bandwidth, open / flat-response cases, and keeps the band presets
 * and their saved-calibration lookup. The full-screen interface
 * (vna_modules/dt_ui.c) draws the results.
 *
 * This file is included from measure.c (inside plot.c).
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3, or (at your option)
 * any later version.
 */
#ifdef __DT_ANALYZER__

//------------------------------------------------------------------------------
// Band presets (ITU Region 2 / US edges). Menu groups: see DT_BAND_* in nanovna.h
//------------------------------------------------------------------------------
const dt_band_t dt_bands[DT_BAND_COUNT] = {
  {  1800000,   2000000, "160m"},
  {  3500000,   4000000, "80m" },
  {  5330500,   5406500, "60m" },
  {  7000000,   7300000, "40m" },
  { 10100000,  10150000, "30m" },
  { 14000000,  14350000, "20m" },
  { 18068000,  18168000, "17m" },
  { 21000000,  21450000, "15m" },
  { 24890000,  24990000, "12m" },
  { 28000000,  29700000, "10m" },
  { 50000000,  54000000, "6m"  },
  {144000000, 148000000, "2m"  },
  {222000000, 225000000, "1.25m"},
  {420000000, 450000000, "70cm"},
  {902000000, 928000000, "33cm"},
  {1240000000U, 1300000000U, "23cm"},
  // LoRa / ISM (Meshtastic, sensors, gateways)
  {433050000, 434790000, "LoRa 433"},
  {863000000, 870000000, "LoRa 868"},
  {902000000, 928000000, "LoRa 915"},
  // Other services (antenna checks)
  {118000000, 137000000, "Airband"},
  {151820000, 154600000, "MURS"},
  {156000000, 162025000, "Marine"},
  {462550000, 467725000, "GMRS/FRS"},
  { 26965000,  27405000, "CB"},
};

freq_t dt_target_freq = 0;   // 0 = use sweep center
int8_t dt_band = -1;         // -1 = no band preset

#define DT_DIP_BELOW   0x01  // minimum at first point: real dip is below the sweep
#define DT_DIP_ABOVE   0x02  // minimum at last point: real dip is above the sweep
#define DT_BW_VALID    0x04  // SWR <= 2 somewhere
#define DT_BW_EDGE_LO  0x08  // 2:1 region runs off the low end of the sweep
#define DT_BW_EDGE_HI  0x10  // 2:1 region runs off the high end of the sweep
#define DT_FLAT        0x20  // no real dip (dummy load, broadband or very lossy feedline)
#define DT_OPEN        0x40  // total reflection everywhere: open / short / nothing connected
#define DT_VALID       0x80

#define DT_SWR_OK      2.0f
#define DT_FLAT_DELTA  0.05f

static struct {
  freq_t f_dip;
  freq_t bw_lo, bw_hi;
  float  swr, r, x;
  uint8_t flags;
} dt;

//------------------------------------------------------------------------------
// Analysis of the current sweep
//------------------------------------------------------------------------------
static float dt_swr_at(int i) { return swr(i, measured[0][i]); }

// Frequency where SWR crosses 'level' between points i (inside) and j (outside)
static freq_t dt_cross(int i, int j, float level) {
  float si = dt_swr_at(i), sj = dt_swr_at(j);
  float t = vna_isinff(sj) ? 0.0f : (level - si) / (sj - si);
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  int32_t df = (int32_t)getFrequency(j) - (int32_t)getFrequency(i);
  return getFrequency(i) + (int32_t)(t * df);
}

// Easter egg: a perfect 1.00:1 real dip earns DUDE APPROVED for 4 seconds,
// re-armed once SWR climbs back to 1.02 or higher
#define DT_STAMP_SWR      1.005f
#define DT_STAMP_REARM    1.02f
#define DT_STAMP_MS       4000
static systime_t dt_stamp_until = 0;
static bool      dt_stamp_armed = true;

static void dt_stamp_update(void) {
  bool real_dip = (dt.flags & DT_VALID) && !(dt.flags & (DT_OPEN | DT_FLAT | DT_DIP_BELOW | DT_DIP_ABOVE));
  if (real_dip && dt.swr < DT_STAMP_SWR) {
    if (dt_stamp_armed) {
      dt_stamp_until = chVTGetSystemTimeX() + MS2ST(DT_STAMP_MS);
      if (dt_stamp_until == 0) dt_stamp_until = 1;
      dt_stamp_armed = false;
    }
  } else if (!real_dip || dt.swr >= DT_STAMP_REARM)
    dt_stamp_armed = true;
}

static bool dt_stamp_visible(void) {
  return dt_stamp_until != 0 && (int32_t)(dt_stamp_until - chVTGetSystemTimeX()) > 0;
}

static void prepare_dt_analyzer(uint8_t type, uint8_t update_mask) {
  (void)type;
  if (!(update_mask & MEASURE_UPD_SWEEP)) return;
  int n = sweep_points, imin = 0;
  float smin = INFINITY, smax = 0.0f;
  for (int i = 0; i < n; i++) {
    float s = dt_swr_at(i);
    if (s < smin) { smin = s; imin = i; }
    if (s > smax) smax = s;
  }
  dt.flags = DT_VALID;
  dt.swr = smin;
  if (vna_isinff(smin)) {                            // nothing usable to measure
    dt.flags |= DT_OPEN;
    dt_stamp_update();
    return;
  }
  if (smax - smin < DT_FLAT_DELTA) dt.flags |= DT_FLAT;
  dt.r = resistance(imin, measured[0][imin]);
  dt.x = reactance(imin, measured[0][imin]);
  dt.f_dip = getFrequency(imin);
  if (imin == 0)          dt.flags |= DT_DIP_BELOW;
  else if (imin == n - 1) dt.flags |= DT_DIP_ABOVE;
  else {
    // Parabolic fit through 3 points around the minimum for a finer dip frequency
    float y0 = dt_swr_at(imin - 1), y1 = smin, y2 = dt_swr_at(imin + 1);
    float den = y0 - 2.0f * y1 + y2;
    if (!vna_isinff(y0) && !vna_isinff(y2) && den > 0.0f) {
      float d = 0.5f * (y0 - y2) / den;
      if (d > -0.5f && d < 0.5f)
        dt.f_dip = getFrequency(imin) + (int32_t)(d * (float)getFrequencyStep());
    }
  }
  if (smin <= DT_SWR_OK) {                           // 2:1 bandwidth around the dip
    int l = imin, r = imin;
    dt.flags |= DT_BW_VALID;
    while (l > 0     && dt_swr_at(l - 1) <= DT_SWR_OK) l--;
    while (r < n - 1 && dt_swr_at(r + 1) <= DT_SWR_OK) r++;
    if (l == 0)     { dt.bw_lo = getFrequency(0);     dt.flags |= DT_BW_EDGE_LO; }
    else              dt.bw_lo = dt_cross(l, l - 1, DT_SWR_OK);
    if (r == n - 1) { dt.bw_hi = getFrequency(n - 1); dt.flags |= DT_BW_EDGE_HI; }
    else              dt.bw_hi = dt_cross(r, r + 1, DT_SWR_OK);
  }
  dt_stamp_update();
}

//------------------------------------------------------------------------------
// Results for the full-screen interface
//------------------------------------------------------------------------------
void dt_analyze(dt_result_t *out) {
  prepare_dt_analyzer(0, MEASURE_UPD_SWEEP);
  out->flags = dt.flags;
  out->swr = dt.swr; out->r = dt.r; out->x = dt.x;
  out->f_dip = dt.f_dip; out->bw_lo = dt.bw_lo; out->bw_hi = dt.bw_hi;
  out->stamp = dt_stamp_visible();
}

//------------------------------------------------------------------------------
// Reference impedance: calibration is always against the 50 ohm LOAD; in 75 ohm
// mode SWR and the Smith chart are worked out against 75 ohm instead.
//------------------------------------------------------------------------------
float dt_port_z(void) { return (DT_CFG_FLAGS_RAW & DT_FLAG_Z75) ? 75.0f : 50.0f; }

static void dt_rereference(const float *v, float *o) {
  float z = dt_port_z();
  if (z == 50.0f) { o[0] = v[0]; o[1] = v[1]; return; }
  // Z = 50 (1 + G) / (1 - G), then G' = (Z - z) / (Z + z)
  float dr = 1.0f - v[0], di = -v[1], l = dr * dr + di * di;
  if (l < 1e-12f) { o[0] = 1; o[1] = 0; return; }
  float zr = 50.0f * (2.0f * dr / l - 1.0f), zi = 50.0f * (2.0f * v[1] / l);
  float nr = zr - z, mr = zr + z, ml = mr * mr + zi * zi;
  o[0] = (nr * mr + zi * zi) / ml;
  o[1] = (zi * mr - nr * zi) / ml;
}

void dt_point(int i, float *gr, float *gi, float *r, float *x) {
  if (i < 0) i = 0;
  if (i >= sweep_points) i = sweep_points - 1;
  const float *v = measured[0][i];
  float g[2];
  dt_rereference(v, g);
  *gr = g[0]; *gi = g[1];
  *r = resistance(i, v); *x = reactance(i, v);
}

void dt_at_freq(freq_t f, float *s, float *r, float *x) {
  int i = 0;
  if (frequency1 > frequency0 && sweep_points >= 2 && f > frequency0)
    i = f >= frequency1 ? sweep_points - 1
                        : (int)(((uint64_t)(f - frequency0) * (sweep_points - 1) + (frequency1 - frequency0) / 2) / (frequency1 - frequency0));
  const float *v = measured[0][i];
  *s = swr(i, v); *r = resistance(i, v); *x = reactance(i, v);
}

float dt_swr_point(int i) {
  if (i < 0) i = 0;
  if (i >= sweep_points) i = sweep_points - 1;
  return dt_swr_at(i);
}

float dt_swr_at_freq(freq_t f) {
  if (frequency1 <= frequency0 || sweep_points < 2) return dt_swr_point(0);
  if (f <= frequency0) return dt_swr_point(0);
  if (f >= frequency1) return dt_swr_point(sweep_points - 1);
  return dt_swr_point((int)((uint64_t)(f - frequency0) * (sweep_points - 1) / (frequency1 - frequency0)));
}

//------------------------------------------------------------------------------
// Band selection
//------------------------------------------------------------------------------
void dt_enter(void) {
  // One SWR trace on S11, other traces off
  set_trace_type(0, TRC_SWR, 0);
  for (int t = 1; t < TRACES_MAX; t++)
    if (trace[t].enabled) set_trace_enable(t, false);
  if (!trace[0].enabled) set_trace_enable(0, true);
  dt.flags = 0;
  plot_set_measure_mode(MEASURE_DT_ANALYZER);
}

// Saved slot whose calibration covers [lo, hi] with the smallest span
static int dt_find_cal_slot(freq_t lo, freq_t hi) {
  int best = -1;
  freq_t best_span = 0;
  for (int id = 0; id < SAVEAREA_MAX; id++) {
    const properties_t *p = get_properties(id);
    if (p == NULL || !(p->_cal_status & CALSTAT_APPLY)) continue;
    if (p->_cal_frequency0 > lo || p->_cal_frequency1 < hi) continue;
    freq_t span = p->_cal_frequency1 - p->_cal_frequency0;
    if (best < 0 || span < best_span) { best = id; best_span = span; }
  }
  return best;
}

int dt_cal_slot_for(freq_t lo, freq_t hi) { return dt_find_cal_slot(lo, hi); }

//------------------------------------------------------------------------------
// Cable Check. With the far end open, a cable's reflection keeps its size but
// its phase turns steadily with frequency: the slope gives the round-trip delay,
// so the length once the velocity factor is known. The phase at 0 Hz says open
// (0) or short (180 deg), and the size gives the loss: half the return loss.
//------------------------------------------------------------------------------
static float dt_wrap(float a) {
  while (a >  VNA_PI) a -= 2 * VNA_PI;
  while (a < -VNA_PI) a += 2 * VNA_PI;
  return a;
}

static float dt_loss_at(freq_t f) {
  int n = sweep_points, i = 0;
  if (frequency1 > frequency0 && f > frequency0)
    i = f >= frequency1 ? n - 1 : (int)((uint64_t)(f - frequency0) * (n - 1) / (frequency1 - frequency0));
  float m = 0; int k = 0;                            // average a few points: steadier
  for (int j = i - 2; j <= i + 2; j++) if (j >= 0 && j < n) { m += vna_sqrtf(measured[0][j][0] * measured[0][j][0] + measured[0][j][1] * measured[0][j][1]); k++; }
  m /= k;
  if (m > 1) m = 1;
  if (m < 1e-4f) m = 1e-4f;
  return -vna_log10f_x_10(m);                        // one way: half of -20 log10 |G|
}

float dt_cable_loss_at(freq_t f) { return dt_loss_at(f); }

void dt_cable_analyze(dt_cable_t *c, freq_t f_lo, freq_t f_hi) {
  int n = sweep_points;
  c->flags = 0;
  if (n < 8) return;
  // Least squares on the unwrapped phase against frequency (MHz, for float range)
  float prev = 0, unw = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, mag = 0, maxstep = 0;
  for (int i = 0; i < n; i++) {
    const float *v = measured[0][i];
    float ph = vna_atan2f(v[1], v[0]);
    if (i) {
      float d = dt_wrap(ph - prev);
      if (d < 0 ? -d > maxstep : d > maxstep) maxstep = d < 0 ? -d : d;
      unw += d;
    } else unw = ph;
    prev = ph;
    float x = getFrequency(i) * 1e-6f;
    sx += x; sy += unw; sxx += x * x; sxy += x * unw;
    mag += vna_sqrtf(v[0] * v[0] + v[1] * v[1]);
  }
  mag /= n;
  float den = n * sxx - sx * sx;
  if (den <= 0) return;
  float slope = (n * sxy - sx * sy) / den;           // rad per MHz
  float icpt = (sy - slope * sx) / n;                // phase at 0 Hz
  c->flags = DT_CABLE_VALID;
  if (mag < 0.3f) c->flags |= DT_CABLE_LOADED;       // most of the signal is absorbed at the far end
  if (maxstep > 0.75f * VNA_PI) c->flags |= DT_CABLE_ALIAS;
  float e = dt_wrap(icpt);
  if (e > VNA_PI / 2 || e < -VNA_PI / 2) c->flags |= DT_CABLE_SHORT;
  c->delay = -slope / (2 * VNA_PI) * 1e-6f;          // seconds, round trip
  if (c->delay < 0) c->delay = 0;
  c->f_lo = f_lo; c->f_hi = f_hi;
  c->loss_lo = dt_loss_at(f_lo);
  c->loss_hi = dt_loss_at(f_hi);
}

int dt_band_cal_slot(int b) {
  if (b < 0 || b >= DT_BAND_COUNT) return -1;
  return dt_find_cal_slot(dt_bands[b].lo, dt_bands[b].hi);
}

int dt_any_cal_slot(void) {
  for (int id = 0; id < SAVEAREA_MAX; id++) {
    const properties_t *p = get_properties(id);
    if (p && (p->_cal_status & CALSTAT_APPLY)) return id;
  }
  return -1;
}

//------------------------------------------------------------------------------
// Tune mode: one frequency, measured over and over
//------------------------------------------------------------------------------
static int8_t dt_tune_slot = -2;

void dt_tune_reset(void) { dt_tune_slot = -2; }

// Sweep only f (a short CW sweep, averaged); loads the calibration that covers it.
// Returns the slot in use, or -1 if no calibration covers f.
int dt_tune_set(freq_t f) {
  int slot = dt_find_cal_slot(f, f);
  if (slot >= 0 && slot != dt_tune_slot) load_properties(slot);
  dt_tune_slot = slot;
  set_sweep_points(SWEEP_POINTS_MIN);
  set_sweep_frequency(ST_CW, f);
  return slot;
}

// Average of the last sweep at the tune frequency
void dt_tune_read(float *s, float *r, float *x) {
  float g[2] = {0.0f, 0.0f};
  int n = sweep_points;
  for (int i = 0; i < n; i++) { g[0] += measured[0][i][0]; g[1] += measured[0][i][1]; }
  g[0] /= n; g[1] /= n;
  *s = swr(0, g); *r = resistance(0, g); *x = reactance(0, g);
}

//------------------------------------------------------------------------------
// Import calibrations kept in the stock NanoVNA-D layout (7 slots of 16 KB,
// 401 points, just below the config page). That is where a seller's factory
// calibration, or one made in DipStick 0.6, lives. Each valid one is resampled
// to this build's points and saved to a free slot, marked as imported.
//------------------------------------------------------------------------------
uint32_t dt_old_checksum(const uint32_t *p, uint32_t len) {   // same sum as data_storage.c
  uint32_t v = 0;
  for (len /= 4; len; len--) v = ((v >> 31) | (v << 1)) + *p++;
  return v;
}

#if defined(NANOVNA_F303)
#define DT_OLD_SLOTS   7
#define DT_OLD_SIZE    0x4000
#define DT_OLD_POINTS  401
#define DT_OLD_BASE    (FLASH_START_ADDRESS + FLASH_TOTAL_SIZE - SAVE_CONFIG_SIZE - DT_OLD_SLOTS * DT_OLD_SIZE)

_Static_assert(offsetof(properties_t, _cal_data) + CAL_TYPE_COUNT * DT_OLD_POINTS * 8 + 4 <= DT_OLD_SIZE, "stock record fits its slot");


int dt_import_old_cal(void) {
  const uint32_t hdr = offsetof(properties_t, _cal_data);
  const uint32_t len = hdr + CAL_TYPE_COUNT * DT_OLD_POINTS * 2 * sizeof(float);
  int done = 0;
  for (int j = 0; j < DT_OLD_SLOTS; j++) {
    const uint8_t *src = (const uint8_t *)(DT_OLD_BASE + j * DT_OLD_SIZE);
    const properties_t *h = (const properties_t *)src;        // header fields only
    if (h->magic != PROPERTIES_MAGIC || !(h->_cal_status & CALSTAT_APPLY)) { DT_LOG("import %d: none", j); continue; }
    int n_old = h->_cal_sweep_points;
    if (n_old < 2 || n_old > DT_OLD_POINTS || h->_cal_frequency1 <= h->_cal_frequency0) continue;
    if (dt_old_checksum((const uint32_t *)src, len) != *(const uint32_t *)(src + len)) { DT_LOG("import %d: bad sum", j); continue; }
    // Already here (imported before, or the same range calibrated again)?
    bool have = false;
    for (int id = 0; id < SAVEAREA_MAX && !have; id++) {
      const properties_t *p = get_properties(id);
      have = p && p->_cal_frequency0 == h->_cal_frequency0 && p->_cal_frequency1 == h->_cal_frequency1;
    }
    if (have) { DT_LOG("import %d: have %u-%u", j, h->_cal_frequency0, h->_cal_frequency1); continue; }
    int dst = -1;                                             // a free slot, from the top
    for (int id = SAVEAREA_MAX - 1; id >= 0 && dst < 0; id--) if (!get_properties(id)) dst = id;
    if (dst < 0) break;
    memcpy(&current_props, src, hdr);
    int n_new = n_old <= SWEEP_POINTS_MAX ? n_old : SWEEP_POINTS_MAX;
    const float *oc = (const float *)(src + hdr);              // [CAL_TYPE_COUNT][DT_OLD_POINTS][2]
    for (int k = 0; k < CAL_TYPE_COUNT; k++)
      for (int i = 0; i < n_new; i++) {
        // same frequency grid, fewer points: linear between the two nearest old points
        uint32_t num = (uint32_t)i * (n_old - 1);
        int a = num / (n_new - 1), b = a + 1 < n_old ? a + 1 : a;
        float t = (float)(num % (n_new - 1)) / (float)(n_new - 1);
        for (int c = 0; c < 2; c++)
          current_props._cal_data[k][i][c] = oc[(k * DT_OLD_POINTS + a) * 2 + c] * (1.0f - t) +
                                             oc[(k * DT_OLD_POINTS + b) * 2 + c] * t;
      }
    current_props._cal_sweep_points = n_new;
    if (current_props._sweep_points > SWEEP_POINTS_MAX) current_props._sweep_points = SWEEP_POINTS_MAX;
    for (int m = 0; m < MARKERS_MAX; m++)                     // marker positions from the longer sweep
      if (current_props._markers[m].index >= n_new) current_props._markers[m].index = n_new - 1;
    current_props._reserved = DT_CAL_IMPORTED;
    dt_cal_repair();
    caldata_save(dst);
    DT_LOG("import %d: %u-%u %dpt -> slot %d", j, h->_cal_frequency0, h->_cal_frequency1, n_old, dst);
    done++;
  }
  if (done) { int s = dt_any_cal_slot(); if (s >= 0) load_properties(s); }
  return done;
}
#elif defined(NANOVNA_H_DT)
// NanoVNA-H: no import from the previous firmware yet (TODO: NanoVNA-D / NanoVNA-X layouts)
int dt_import_old_cal(void) { return 0; }
#endif

//------------------------------------------------------------------------------
// Calibration spike repair. Right after the signal generator changes mode
// (300 MHz on the H4) the first few readings can be taken before it settles,
// leaving a short run of nonsense error terms. Any point more than 0.1 away
// from the median of its 7 neighbours is replaced by a straight line between
// the nearest good points. Real steps between modes are far smaller than that.
// Returns the number of points repaired.
//------------------------------------------------------------------------------
static float dt_med7(float *v, int n) {
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && v[j] < v[j - 1]; j--) { float t = v[j]; v[j] = v[j - 1]; v[j - 1] = t; }
  return v[n / 2];
}

int dt_cal_repair(void) {
  static uint8_t bad[SWEEP_POINTS_MAX];
  int n = cal_sweep_points, fixed = 0;
  if (n > SWEEP_POINTS_MAX) n = SWEEP_POINTS_MAX;
  for (int k = 0; k < 3; k++) {                      // directivity, source match, tracking
    float (*x)[2] = current_props._cal_data[k];
    for (int i = 0; i < n; i++) {
      float re[7], im[7];
      int lo = i - 3 < 0 ? 0 : i - 3, hi = i + 4 > n ? n : i + 4, m = 0;
      for (int j = lo; j < hi; j++, m++) { re[m] = x[j][0]; im[m] = x[j][1]; }
      float dr = x[i][0] - dt_med7(re, m), di = x[i][1] - dt_med7(im, m);
      bad[i] = dr * dr + di * di > 0.01f;
    }
    for (int i = 0; i < n; i++) {
      if (!bad[i]) continue;
      int a = i - 1, b = i + 1;
      while (a >= 0 && bad[a]) a--;
      while (b < n && bad[b]) b++;
      for (int c = 0; c < 2; c++) {
        float v;
        if (a < 0 && b >= n) v = x[i][c];
        else if (a < 0) v = x[b][c];
        else if (b >= n) v = x[a][c];
        else { float t = (float)(i - a) / (float)(b - a); v = x[a][c] * (1.0f - t) + x[b][c] * t; }
        x[i][c] = v;
      }
      fixed++;
    }
  }
  if (fixed) DT_LOG("cal repair: %d points", fixed);
  return fixed;
}

// Returns saved slot that was loaded, or -1 if none matched
int dt_select_band(int b) {
  if (b < 0 || b >= DT_BAND_COUNT) return -1;
  freq_t lo = dt_bands[b].lo, hi = dt_bands[b].hi;
  freq_t margin = (hi - lo) / 2;                     // show half a band each side
  freq_t start = lo - margin, stop = hi + margin;
  // Prefer a slot covering the whole view, then one covering at least the band
  int slot = dt_find_cal_slot(start, stop);
  if (slot < 0) slot = dt_find_cal_slot(lo, hi);
  DT_LOG("band %d slot %d", b, slot);
  if (slot >= 0) load_properties(slot);
  else cal_status &= ~CALSTAT_APPLY;                 // a calibration for another range would be wrong here: show NO CAL
  set_sweep_frequency(ST_START, start);
  set_sweep_frequency(ST_STOP,  stop);
  dt_band = b;
  dt_target_freq = lo + (hi - lo) / 2;
  dt_enter();
  return slot;
}

#endif // __DT_ANALYZER__
