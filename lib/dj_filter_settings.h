#ifndef CORE_DJ_FILTER_SETTINGS_H
#define CORE_DJ_FILTER_SETTINGS_H
#include <stdio.h>
#include "dj_filter.h"
#include "ff.h"

// Reads <directory>/dj_filter. A missing file keeps `current`; an unreadable
// or malformed file falls back to `fallback` (the firmware's built-in mode).
static inline uint8_t dj_filter_load(const char *directory, uint8_t current,
                                     uint8_t fallback) {
  char filename[64];
  snprintf(filename, sizeof filename, "%s%sdj_filter", directory,
           directory[0] ? "/" : "");
  FIL file;
  FRESULT result = f_open(&file, filename, FA_READ);
  if (result == FR_NO_FILE || result == FR_NO_PATH) return current;
  if (result != FR_OK) return fallback;
  char value[16];
  UINT length = 0;
  bool valid = f_size(&file) <= sizeof value;
  if (valid) {
    result = f_read(&file, value, sizeof value, &length);
    valid = result == FR_OK && length == f_size(&file);
  }
  if (f_close(&file) != FR_OK) valid = false;
  uint8_t mode = fallback;
  if (!valid || !dj_filter_parse(value, length, &mode)) return fallback;
  return mode;
}
#endif
