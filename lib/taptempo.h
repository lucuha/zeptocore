// Copyright 2023-2025 Zack Scholl, GPLv3.0

#ifndef TAPTEMPO_LIB
#define TAPTEMPO_LIB 1
#define TAPTEMPO_SIZE 10
#define TAPTEMPO_MS_LIMIT 1000

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef LINUX_SYSTEM
#include <sys/time.h>
#endif

typedef struct TapTempo {
  uint64_t last_us;
  uint16_t taps[TAPTEMPO_SIZE];
  uint8_t index;
  bool has_last;
} TapTempo;

void TapTempo_reset(TapTempo *self) {
  if (!self) {
    return;
  }
  self->last_us = 0;
  self->has_last = false;
  self->index = 0;
  for (int i = 0; i < TAPTEMPO_SIZE; i++) {
    self->taps[i] = 0;
  }
}

TapTempo *TapTempo_malloc(void) {
  TapTempo *self = (TapTempo *)malloc(sizeof(TapTempo));
  TapTempo_reset(self);
  return self;
}

void TapTempo_free(TapTempo *self) { free(self); }

// Three taps give the first two intervals. Never count the time since
// allocation/reset as a beat or narrow an idle interval before testing it.
uint16_t TapTempo_tap(TapTempo *self) {
  if (!self) {
    return 0;
  }
#ifdef LINUX_SYSTEM
  struct timeval now;
  gettimeofday(&now, NULL);
  const uint64_t now_us = (uint64_t)now.tv_sec * 1000000u + now.tv_usec;
#else
  const uint64_t now_us = time_us_64();
#endif
  const uint64_t elapsed_us = now_us - self->last_us;
  if (!self->has_last || elapsed_us >= (TAPTEMPO_MS_LIMIT + 1u) * 1000u) {
    TapTempo_reset(self);
    self->last_us = now_us;
    self->has_last = true;
    return 0;
  }
  if (elapsed_us < 1000u) {
    return 0;
  }
  self->last_us = now_us;
  uint16_t milliseconds = (uint32_t)elapsed_us / 1000u;
  self->taps[self->index] = milliseconds;
  self->index = (self->index + 1) % TAPTEMPO_SIZE;
  uint32_t sum = 0;
  uint8_t count = 0;
  for (int i = 0; i < TAPTEMPO_SIZE; i++) {
    if (self->taps[i] > 0) {
      count++;
      sum += self->taps[i];
    }
  }
  // Need at least two measured intervals.
  if (count < 2) {
    return 0;
  }
  // round to the nearest 2 or 5
  milliseconds = round(60000.0 / ((float)sum / count));
  if (milliseconds % 10 == 3 || milliseconds % 10 == 7 ||
      milliseconds % 10 == 1 || milliseconds % 10 == 9) {
    milliseconds = round(30000.0 / ((float)sum / count)) * 2;
  }
  if (milliseconds > 300) {
    milliseconds = 300;
  } else if (milliseconds < 30) {
    milliseconds = 30;
  }
  return milliseconds;
}

#endif
