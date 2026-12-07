// Host test for vna_modules/dt_cal_sd.c (DipStick on the NanoVNA-H: calibration
// slots on the SD card). Flash, the card and FatFs are simulated in memory.
//   cc -std=c11 -Wall -Wextra -I. -o /tmp/cal_sd_test tools/sim/cal_sd_test.c && /tmp/cal_sd_test
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stddef.h>

//------------------------------------------------------------------------------
// Firmware stand-ins
//------------------------------------------------------------------------------
#define SAVEAREA_MAX       7
#define SWEEP_POINTS_MAX   101
#define CAL_TYPE_COUNT     5
#define PROPERTIES_MAGIC   0x434f4e56
#define NO_SAVE_SLOT       ((uint16_t)(-1))
#define FLASH_PAGESIZE     0x800
#define DT_CAL_INDEX_SIZE  FLASH_PAGESIZE
#define SPI_BUFFER_SIZE    2048
typedef uint16_t pixel_t;
typedef uint32_t freq_t;

typedef struct {
  uint32_t magic;
  freq_t   _frequency0, _frequency1, _cal_frequency0, _cal_frequency1;
  uint16_t _sweep_points, _cal_sweep_points, _cal_status;
  uint8_t  _reserved, _velocity_factor;
  uint32_t _reserved1[7];
  float    _cal_data[CAL_TYPE_COUNT][SWEEP_POINTS_MAX][2];
  uint32_t checksum;
} properties_t;

properties_t current_props;
uint16_t lastsaveid;
pixel_t spi_buffer[SPI_BUFFER_SIZE];

// Flash: the copy (3 pages) and the index (1 page)
static uint8_t flash_copy[0x1800], flash_index[DT_CAL_INDEX_SIZE];
#define DT_CAL_COPY_ADDR  ((uintptr_t)flash_copy)
#define DT_CAL_INDEX_ADDR ((uintptr_t)flash_index)
static int flash_writes;
static void flash_program_half_word_buffer(uint16_t *dst, uint16_t *data, uint16_t size) {
  uint8_t *base = (uint8_t *)dst == flash_index ? flash_index : flash_copy;
  size_t area = base == flash_index ? sizeof flash_index : sizeof flash_copy;
  if (size > area) { printf("FAIL flash write overflows its area\n"); exit(1); }
  memset(base, 0xFF, area);                          // page erase
  memcpy(base, data, size);
  flash_writes++;
}
static void lcd_bulk_finish(void) {}

static uint32_t checksum(const void *start, size_t len) {   // as data_storage.c
  const uint32_t *p = start;
  uint32_t value = 0;
  len = (len + 3) / 4;
  while (len-- > 0) value = ((value >> 31) | (value << 1)) + *p++;
  return value;
}

// FatFs over a simulated card: one buffer per DIPSTICK/SLOTn.CAL
typedef unsigned UINT;
typedef enum { FR_OK = 0, FR_NOT_READY, FR_NO_FILE, FR_DISK_ERR } FRESULT;
typedef struct { uint8_t win[512]; int mounted; } FATFS;
typedef struct { int slot; uint32_t pos; bool write; uint8_t buf[512]; } FIL;
#define FA_READ          0x01
#define FA_WRITE         0x02
#define FA_CREATE_ALWAYS 0x08
#define fs_volume ((FATFS *)(((uint8_t *)&spi_buffer[SPI_BUFFER_SIZE]) - sizeof(FATFS)))
#define fs_file   ((FIL *)(((uint8_t *)&spi_buffer[SPI_BUFFER_SIZE]) - sizeof(FATFS) - sizeof(FIL)))

static bool card_in = true, card_write_fails = false;
static uint8_t card[SAVEAREA_MAX][sizeof(properties_t)];
static uint32_t card_size[SAVEAREA_MAX];
static int card_reads, card_mounts;

static FRESULT f_mount(FATFS *fs, const char *p, int o) { (void)fs; (void)p; (void)o; card_mounts++; return card_in ? FR_OK : FR_NOT_READY; }
static FRESULT f_mkdir(const char *p) { (void)p; return FR_OK; }
static FRESULT f_open(FIL *f, const char *name, int mode) {
  if (!card_in || strncmp(name, "DIPSTICK/SLOT", 13) || strcmp(name + 14, ".CAL")) return FR_NO_FILE;
  int s = name[13] - '0';
  if (s < 0 || s >= SAVEAREA_MAX) return FR_NO_FILE;
  if (!(mode & FA_CREATE_ALWAYS) && card_size[s] == 0) return FR_NO_FILE;
  f->slot = s; f->pos = 0; f->write = mode & FA_WRITE;
  if (f->write) card_size[s] = 0;
  return FR_OK;
}
static FRESULT f_write(FIL *f, const void *b, UINT n, UINT *w) {
  if (card_write_fails) { *w = 0; return FR_DISK_ERR; }
  memcpy(card[f->slot] + f->pos, b, n); f->pos += n; card_size[f->slot] = f->pos; *w = n; return FR_OK;
}
static FRESULT f_read(FIL *f, void *b, UINT n, UINT *r) {
  card_reads++;
  memcpy(b, card[f->slot] + f->pos, n); f->pos += n; *r = n; return FR_OK;
}
static FRESULT f_close(FIL *f) { (void)f; return FR_OK; }
#define f_size(f) (card_size[(f)->slot])

#include "vna_modules/dt_cal_sd.c"

//------------------------------------------------------------------------------
// Tests
//------------------------------------------------------------------------------
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// A distinct calibration per slot: range and error terms derived from `tag`
static void make_cal(int tag) {
  memset(&current_props, 0, sizeof current_props);
  current_props._cal_frequency0 = 1000000u * tag;
  current_props._cal_frequency1 = 1000000u * tag + 500000u;
  current_props._frequency0 = current_props._cal_frequency0;
  current_props._frequency1 = current_props._cal_frequency1;
  current_props._sweep_points = current_props._cal_sweep_points = SWEEP_POINTS_MAX;
  current_props._cal_status = 0x100 | 0x61;
  for (int t = 0; t < CAL_TYPE_COUNT; t++)
    for (int i = 0; i < SWEEP_POINTS_MAX; i++) { current_props._cal_data[t][i][0] = tag + t * 0.1f + i * 1e-3f; current_props._cal_data[t][i][1] = -tag; }
}
static bool has_cal(int tag) {
  return current_props._cal_frequency0 == 1000000u * tag && (current_props._cal_status & 0x100) &&
         current_props._cal_data[4][100][0] == tag + 4 * 0.1f + 100 * 1e-3f && current_props._cal_data[0][0][1] == -tag;
}
static int valid_mask(void) { int m = 0; for (int i = 0; i < SAVEAREA_MAX; i++) if (get_properties(i)) m |= 1 << i; return m; }

int main(void) {
  printf("properties_t %zu B, header %zu B, index %zu of %d B\n", sizeof(properties_t), CAL_HDR_SIZE, sizeof(cal_index_t), DT_CAL_INDEX_SIZE);
  memset(flash_copy, 0xFF, sizeof flash_copy);
  memset(flash_index, 0xFF, sizeof flash_index);

  // Erased flash: nothing saved
  CHECK(valid_mask() == 0);
  CHECK(caldata_recall(0) == 1);

  // Before the card is enabled (load_settings at boot) the card is not touched
  make_cal(10); caldata_save(0);
  CHECK(card_mounts == 0 && valid_mask() == 1);
  CHECK(caldata_recall(0) == 0 && has_cal(10));
  caldata_sd_enable();
  memset(flash_index, 0xFF, sizeof flash_index);      // start over with the card on

  // With a card: three slots, all on the card
  make_cal(1); caldata_save(0);
  make_cal(2); caldata_save(1);
  make_cal(3); caldata_save(2);
  CHECK(valid_mask() == 0x07);
  CHECK(get_properties(1)->_cal_frequency0 == 2000000u);   // header readable without the card
  int r0 = card_reads;
  CHECK(caldata_recall(2) == 0 && has_cal(3) && lastsaveid == 2);
  CHECK(card_reads == r0);                                  // the flash copy: no card read
  CHECK(caldata_recall(0) == 0 && has_cal(1) && lastsaveid == 0);
  CHECK(card_reads > r0);                                   // from the card

  // Card out: the copy still loads, others fail cleanly
  card_in = false;
  CHECK(caldata_recall(2) == 0 && has_cal(3));
  CHECK(caldata_recall(1) == 1 && lastsaveid == NO_SAVE_SLOT);
  CHECK(current_props._cal_frequency0 == 2000000u && current_props._cal_status == 0);   // its settings, no cal applied

  // Saving with no card: the previous copy (on the card) stays valid...
  make_cal(4); caldata_save(3);
  CHECK(valid_mask() == 0x0F);
  // ...but a slot that only the copy had is gone once another is saved
  make_cal(5); caldata_save(4);
  CHECK(valid_mask() == 0x17);
  CHECK(caldata_recall(4) == 0 && has_cal(5));

  // Card back: sync copies slot 4 to it
  card_in = true;
  CHECK(caldata_sd_sync() == 4);                            // slots 0, 1, 2, 4
  CHECK(caldata_sd_sync() == 4);                            // nothing left to copy
  make_cal(6); caldata_save(5);
  CHECK(valid_mask() == 0x37);                              // 4 survives losing the copy
  CHECK(caldata_recall(4) == 0 && has_cal(5));

  // Sync with no card
  card_in = false;
  CHECK(caldata_sd_sync() == -1);
  card_in = true;

  // A failed card write still saves to flash, and is marked as not on the card
  card_write_fails = true;
  make_cal(7); caldata_save(6);
  card_write_fails = false;
  CHECK(caldata_recall(6) == 0 && has_cal(7));
  CHECK(caldata_sd_sync() == 6);                            // 0 1 2 4 5 + 6 now

  // Overwriting a slot replaces it on the card and in the index
  make_cal(8); caldata_save(1);
  CHECK(get_properties(1)->_cal_frequency0 == 8000000u);
  CHECK(caldata_recall(6) == 0 && caldata_recall(1) == 0 && has_cal(8));

  // A different (but valid) file on the card for slot 0 is refused
  { properties_t keep = current_props; uint8_t save0[sizeof(properties_t)]; memcpy(save0, card[0], sizeof save0);
    make_cal(9); current_props.magic = PROPERTIES_MAGIC;
    current_props.checksum = checksum(&current_props, sizeof current_props - 4);
    memcpy(card[0], &current_props, sizeof current_props);
    current_props = keep;
    CHECK(caldata_recall(0) == 1 && current_props._cal_status == 0);
    memcpy(card[0], save0, sizeof save0);
    CHECK(caldata_recall(0) == 0 && has_cal(1)); }

  // A truncated file is refused
  { uint32_t s = card_size[2]; card_size[2] = 100;
    CHECK(caldata_recall(2) == 1);
    card_size[2] = s; }

  // Power lost between writing the copy and the index: the old copy slot falls back to the card
  { const cal_index_t *x = cal_index(); int c = x->copy;     // slot 1 (last saved)
    make_cal(11); current_props.magic = PROPERTIES_MAGIC;
    current_props.checksum = checksum(&current_props, sizeof current_props - 4);
    flash_program_half_word_buffer((uint16_t *)flash_copy, (uint16_t *)&current_props, sizeof current_props);
    CHECK(caldata_recall(c) == 0 && has_cal(8)); }

  // A damaged index reads as empty
  flash_index[20] ^= 1;
  CHECK(valid_mask() == 0 && caldata_recall(0) == 1);

  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
