#ifndef LIB_WAVETABLEBASS_H
#define LIB_WAVETABLEBASS_H 1
#include "wavetablesyn.h"
#define WAVETABLEBASS_MAX 3

const uint8_t wavetablebass_harmonics[3] = {0, 12, 19};
typedef struct WaveBass {
  WaveSyn *osc[WAVETABLEBASS_MAX];
  uint8_t note;
  uint16_t change_count;
  uint16_t volume;
} WaveBass;

WaveBass *WaveBass_malloc() {
  WaveBass *self = malloc(sizeof(WaveBass));
  for (uint8_t i = 0; i < WAVETABLEBASS_MAX; i++) {
    self->osc[i] = WaveSyn_malloc();
  }
  self->note = 0;
  self->change_count = 5000;
  self->volume = 4096 / 4;
  return self;
}

void WaveBass_free(WaveBass *self) {
  for (uint8_t i = 0; i < WAVETABLEBASS_MAX; i++) {
    WaveSyn_free(self->osc[i]);
  }
  free(self);
}

void WaveBass_set_volume(WaveBass *self, uint16_t volume) {
  if (volume > 4096) {
    volume = 4096;
  }
  self->volume = volume;
}

void WaveBass_note_on(WaveBass *self, uint8_t note) {
  self->change_count = 0;
  self->note = note;
}

void WaveBass_release(WaveBass *self) {
  for (uint8_t i = 0; i < WAVETABLEBASS_MAX; i++) {
    WaveSyn_release(self->osc[i]);
  }
}

// Exactly (int32_t)((val << 4) * volume / WAVETABLEBASS_MAX), avoiding the
// Cortex-M0+ 64-bit multiply/divide helpers in the common case. With
// |val| < 2^19 and volume <= 4096, v = val * volume fits in int32. Writing
// v = 3q + r (C truncating division, so r has the sign of v and |r| <= 2)
// gives trunc(16v / 3) = 16q + trunc(16r / 3) = 16q + 5r.
static inline int32_t WaveBass_scale(int64_t val, uint16_t volume) {
#if WAVETABLEBASS_MAX == 3
  if (val == 0) {
    return 0;
  }
  if (val > -(1 << 19) && val < (1 << 19) && volume <= 4096) {
    const int32_t v = (int32_t)val * (int32_t)volume;
    const int32_t q = v / 3;
    const int32_t r = v - q * 3;
    return (int32_t)((uint32_t)q * 16u + (uint32_t)(r * 5));
  }
#endif
  // val is a sum of three int32 values, so val * 16 cannot overflow int64 and
  // equals the former (val << 4) without shifting a negative value.
  return (int32_t)(val * 16 * volume / WAVETABLEBASS_MAX);
}

int32_t __not_in_flash_func(WaveBass_next)(WaveBass *self) {
  int64_t val = 0;
  for (uint8_t i = 0; i < WAVETABLEBASS_MAX; i++) {
    val += WaveSyn_next(self->osc[i]);
  }
  if (self->change_count < 2000) {
    if (self->change_count == 1) {
      WaveSyn_new(self->osc[0], self->note + wavetablebass_harmonics[0], 0, 1,
                  100);
    } else if (self->change_count == 500 && WAVETABLEBASS_MAX > 1) {
      WaveSyn_new(self->osc[1], self->note + wavetablebass_harmonics[1], 1, 3,
                  50);
    } else if (self->change_count == 1000 && WAVETABLEBASS_MAX > 2) {
      WaveSyn_new(self->osc[2], self->note + wavetablebass_harmonics[2], 2, 4,
                  25);
    }
    self->change_count++;
  }
  return WaveBass_scale(val, self->volume);
}

// Adds the bass voice to both channels of an interleaved stereo block. When no
// oscillator is active and no note onset is pending, WaveBass_next() returns 0
// without changing any state, so the whole block can be skipped exactly.
static inline bool WaveBass_idle(const WaveBass *self) {
  if (self->change_count < 2000) {
    return false;
  }
  for (uint8_t i = 0; i < WAVETABLEBASS_MAX; i++) {
    for (uint8_t j = 0; j < WAVETABLESYN_MAX; j++) {
      if (self->osc[i]->active[j]) {
        return false;
      }
    }
  }
  return true;
}

void __not_in_flash_func(WaveBass_add_block)(WaveBass *self, int32_t *samples,
                                             unsigned int num_samples) {
  if (WaveBass_idle(self)) {
    return;
  }
  for (unsigned int i = 0; i < num_samples; i++) {
    const int32_t v = WaveBass_next(self);
    samples[i * 2 + 0] += v;
    samples[i * 2 + 1] += v;
  }
}

#endif