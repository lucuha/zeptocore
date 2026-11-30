#include <assert.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include "dj_filter_settings.h"

static bool read_failure, close_failure, short_read;
FRESULT f_open(FIL *file, const char *name, int mode) {
  assert(mode == FA_READ);
  file->stream = fopen(name, "rb");
  if (!file->stream) return errno == ENOENT ? FR_NO_FILE : FR_DISK_ERR;
  fseek(file->stream, 0, SEEK_END); file->size = ftell(file->stream);
  rewind(file->stream); return FR_OK;
}
FRESULT f_read(FIL *file, void *data, UINT count, UINT *read) {
  *read = fread(data, 1, short_read ? 1 : count, file->stream);
  return read_failure ? FR_DISK_ERR : FR_OK;
}
FRESULT f_close(FIL *file) {
  assert(fclose(file->stream) == 0);
  return close_failure ? FR_DISK_ERR : FR_OK;
}
static void write_setting(const char *filename, const char *contents) {
  FILE *file = fopen(filename, "wb"); assert(file);
  assert(fwrite(contents, 1, strlen(contents), file) == strlen(contents));
  assert(fclose(file) == 0);
}
#define FALLBACK DJ_FILTER_MODE_LOWPASS
static uint8_t load(void) {
  return dj_filter_load("settings", dj_filter_load("", FALLBACK, FALLBACK),
                        FALLBACK);
}

enum { FC_MAX = 80 };
static void map(uint8_t mode, uint32_t value, uint32_t max, uint16_t *fc,
                uint8_t *lphp) {
  dj_filter_map(mode, value, max, FC_MAX, fc, lphp);
  assert(*lphp <= 1 && *fc <= FC_MAX);
  // "no filter" is only ever an open low-pass; fc_max is passthrough
  if (*lphp == 1) assert(*fc > 0 && *fc < FC_MAX);
}
static bool open(uint16_t fc, uint8_t lphp) { return lphp == 0 && fc == FC_MAX; }

static void check_mapping(uint32_t max) {
  uint16_t fc, previous; uint8_t lphp;
  // Low-pass: closed at the bottom, open at the top, monotonic.
  map(DJ_FILTER_MODE_LOWPASS, 0, max, &fc, &lphp); assert(lphp == 0 && fc == 0);
  map(DJ_FILTER_MODE_LOWPASS, max, max, &fc, &lphp); assert(open(fc, lphp));
  previous = 0;
  for (uint32_t v = 0; v <= max; ++v) {
    map(DJ_FILTER_MODE_LOWPASS, v, max, &fc, &lphp);
    assert(lphp == 0 && fc >= previous); previous = fc;
  }
  // High-pass: open at the bottom, strongest at the top, monotonic.
  map(DJ_FILTER_MODE_HIGHPASS, 0, max, &fc, &lphp); assert(open(fc, lphp));
  map(DJ_FILTER_MODE_HIGHPASS, max, max, &fc, &lphp);
  assert(lphp == 1 && fc == FC_MAX - 1);
  previous = 0;
  for (uint32_t v = 0; v <= max; ++v) {
    map(DJ_FILTER_MODE_HIGHPASS, v, max, &fc, &lphp);
    if (lphp) { assert(fc >= previous); previous = fc; }
    else assert(open(fc, lphp) && previous == 0);
  }
  // Both: left closes low-pass, center open, right high-pass.
  map(DJ_FILTER_MODE_BOTH, 0, max, &fc, &lphp); assert(lphp == 0 && fc == 0);
  map(DJ_FILTER_MODE_BOTH, max / 2, max, &fc, &lphp); assert(open(fc, lphp));
  map(DJ_FILTER_MODE_BOTH, max, max, &fc, &lphp);
  assert(lphp == 1 && fc == FC_MAX - 1);
  unsigned open_count = 0; int stage = 0; previous = 0;
  for (uint32_t v = 0; v <= max; ++v) {
    map(DJ_FILTER_MODE_BOTH, v, max, &fc, &lphp);
    int now = open(fc, lphp) ? 1 : (lphp ? 2 : 0);
    assert(now >= stage);  // low-pass, then open, then high-pass
    if (now != stage) previous = 0;
    stage = now;
    if (now == 1) ++open_count;
    else { assert(fc >= previous); previous = fc; }
  }
  // The open band is about a quarter of the travel, centered.
  assert(open_count >= max / 4 && open_count <= max / 4 + max / 64 + 3);
  // Out-of-range and degenerate inputs stay in bounds.
  map(DJ_FILTER_MODE_BOTH, max * 3, max, &fc, &lphp);
  assert(lphp == 1 && fc == FC_MAX - 1);
}

int main(void) {
  uint8_t mode = 99;
  assert(dj_filter_parse("lowpass", 7, &mode) && mode == DJ_FILTER_MODE_LOWPASS);
  assert(dj_filter_parse("highpass\r\n", 10, &mode) && mode == DJ_FILTER_MODE_HIGHPASS);
  assert(dj_filter_parse("both \t\n", 7, &mode) && mode == DJ_FILTER_MODE_BOTH);
  mode = 99;
  assert(!dj_filter_parse("both\0garbage", 12, &mode) && mode == 99);

  check_mapping(4095);
  check_mapping(255);
  check_mapping(127);
  uint16_t fc; uint8_t lphp;
  for (uint8_t m = 0; m < 3; ++m) { map(m, 0, 0, &fc, &lphp); map(m, 5, 0, &fc, &lphp); }
  map(7, 0, 255, &fc, &lphp); assert(lphp == 0 && fc == 0);  // unknown: low-pass

  // Settings files: default, root fallback, settings/ precedence.
  assert(load() == FALLBACK);
  write_setting("dj_filter", "highpass\n"); assert(load() == DJ_FILTER_MODE_HIGHPASS);
  assert(mkdir("settings", 0700) == 0);
  write_setting("settings/dj_filter", "both\r\n"); assert(load() == DJ_FILTER_MODE_BOTH);
  write_setting("settings/dj_filter", "lowpass\n"); assert(load() == DJ_FILTER_MODE_LOWPASS);
  const char *invalid[] = {"", "Both", " both", "bothx", "lp", "both\nhighpass",
                           "highpass         x"};
  for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
    write_setting("settings/dj_filter", invalid[i]); assert(load() == FALLBACK);
  }
  assert(dj_filter_load("settings", DJ_FILTER_MODE_BOTH, DJ_FILTER_MODE_HIGHPASS) ==
         DJ_FILTER_MODE_HIGHPASS);  // malformed uses the built-in fallback
  write_setting("settings/dj_filter", "both\n");
  read_failure = true; assert(load() == FALLBACK); read_failure = false;
  short_read = true; assert(load() == FALLBACK); short_read = false;
  close_failure = true; assert(load() == FALLBACK); close_failure = false;
  assert(load() == DJ_FILTER_MODE_BOTH);
  assert(remove("settings/dj_filter") == 0); assert(load() == DJ_FILTER_MODE_HIGHPASS);
  puts("DJ filter: parsing, sweep mapping, settings precedence and IO failures passed");
}
