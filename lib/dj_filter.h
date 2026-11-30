#ifndef CORE_DJ_FILTER_H
#define CORE_DJ_FILTER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// How the Zeptocore filter control (A+2, MIDI CC 19, arcade knob) sweeps.
enum {
  DJ_FILTER_MODE_LOWPASS = 0,   // fully up: no filter; turning down closes it
  DJ_FILTER_MODE_HIGHPASS = 1,  // fully down: no filter; turning up thins it
  DJ_FILTER_MODE_BOTH = 2,      // center: no filter; left low-pass, right high-pass
};

// Canonical words with optional trailing whitespace; false for anything else.
static inline bool dj_filter_parse(const char *value, size_t length,
                                   uint8_t *mode) {
  while (length && (value[length - 1] == ' ' || value[length - 1] == '\t' ||
         value[length - 1] == '\r' || value[length - 1] == '\n' ||
         value[length - 1] == '\v' || value[length - 1] == '\f')) --length;
  if (length == 7 && memcmp(value, "lowpass", 7) == 0) {
    *mode = DJ_FILTER_MODE_LOWPASS;
  } else if (length == 8 && memcmp(value, "highpass", 8) == 0) {
    *mode = DJ_FILTER_MODE_HIGHPASS;
  } else if (length == 4 && memcmp(value, "both", 4) == 0) {
    *mode = DJ_FILTER_MODE_BOTH;
  } else {
    return false;
  }
  return true;
}

// Maps a control position 0..value_max to a filter type (0 low-pass,
// 1 high-pass) and cutoff index. "No filter" is low-pass at fc_max (the filter
// passes audio through at fc_max, whatever its type), so a high-pass uses
// indexes 1..fc_max-1; a high-pass at index 0 would still cut lows, so it is
// reported as no filter.
// In BOTH mode, a band of value_max/8 on each side of center is unfiltered.
static inline void dj_filter_map(uint8_t mode, uint32_t value,
                                 uint32_t value_max, uint16_t fc_max,
                                 uint16_t *fc, uint8_t *lphp) {
  if (value_max == 0) value_max = 1;
  if (value > value_max) value = value_max;
  *lphp = 0;
  *fc = fc_max;
  if (mode == DJ_FILTER_MODE_HIGHPASS) {
    uint16_t index = (uint16_t)(value * (fc_max - 1u) / value_max);
    if (index > 0) {
      *lphp = 1;
      *fc = index;
    }
  } else if (mode == DJ_FILTER_MODE_BOTH) {
    uint32_t center = value_max / 2;
    uint32_t spacing = value_max / 8;
    uint32_t low_end = center - spacing;   // last low-pass position + 1
    uint32_t high_start = center + spacing;  // first position past center band
    if (value < low_end) {
      *fc = (uint16_t)(value * fc_max / low_end);
    } else if (value > high_start) {
      uint16_t index = (uint16_t)((value - high_start) * (fc_max - 1u) /
                                  (value_max - high_start));
      if (index > 0) {
        *lphp = 1;
        *fc = index;
      }
    }
  } else {
    *fc = (uint16_t)(value * fc_max / value_max);
  }
}
#endif
