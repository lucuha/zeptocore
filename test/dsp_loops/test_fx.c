// Output/state equivalence of the Cortex-M0+ optimized effects against frozen
// per-sample references (test/dsp_loops/reference_fx.h).
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define __not_in_flash_func(name) name
#ifndef SAMPLES_PER_BUFFER
#define SAMPLES_PER_BUFFER 441
#endif
static uint32_t rng = 0x5eed1234;
static uint32_t random_word(void) {
  rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
  return rng;
}
uint32_t getFreeHeap(void) { return 1u << 30; }
int random_integer_in_range(int lo, int hi) {
  return lo + (int)(random_word() % (uint32_t)(hi - lo + 1));
}
#include "crossfade4_441.h"
#ifdef REVERB_STEREO
#define REVERB_ONLY 1
#include "freeverb_fp.h"
#elif defined(REVERB_MONO)
#define REVERB_ONLY 1
#include "freeverb_fp_mono.h"
#else
#include "comb.h"
#include "wavetablebass.h"
#include "utils.h"
#include "bitcrush.h"
#endif
#if !defined(REVERB_STEREO) && !defined(REVERB_MONO)
#include "fixedpoint.h"
#endif
#include "reference_fx.h"

static int32_t a[2 * 600], b[2 * 600];
static int32_t sample_word(void) {
  switch (random_word() % 8) {
    case 0: return INT32_MAX - (int32_t)(random_word() % 3);
    case 1: return INT32_MIN + (int32_t)(random_word() % 3);
    case 2: return (int32_t)(random_word() % 65536) - 32768;
    default: return (int32_t)(random_word() % 200000001) - 100000000;
  }
}
static void inputs(unsigned n) {
  for (unsigned i = 0; i < 2 * n; ++i) a[i] = b[i] = sample_word();
}

static void check_multiply(void) {
  const int32_t edges[] = {INT32_MIN, INT32_MIN + 1, -65537, -65536, -65535,
                           -1, 0, 1, 65535, 65536, 65537, INT32_MAX - 1,
                           INT32_MAX};
  for (unsigned i = 0; i < sizeof edges / sizeof *edges; ++i)
    for (unsigned j = 0; j < sizeof edges / sizeof *edges; ++j)
      assert(q16_16_multiply(edges[i], edges[j]) ==
             reference_q16(edges[i], edges[j]));
  for (unsigned i = 0; i < 4000000; ++i) {
    int32_t x = (int32_t)random_word(), y = (int32_t)random_word();
    assert(q16_16_multiply(x, y) == reference_q16(x, y));
  }
}

#if defined(REVERB_STEREO) || defined(REVERB_MONO)
#ifdef REVERB_STEREO
#define REVERB_CHANNELS 2
#else
#define REVERB_CHANNELS 1
#endif
// Deep copy of the delay lines so the reference and optimized code run on
// identical, independent state.
static FV_Reverb *clone(const FV_Reverb *src) {
  FV_Reverb *dst = malloc(sizeof *dst);
  *dst = *src;
  for (int c = 0; c < REVERB_CHANNELS; ++c) {
    for (int j = 0; j < src->num_combs; ++j) {
#ifdef REVERB_STEREO
      FV_Comb *const *from = c ? src->combR : src->combL;
      FV_Comb **to = c ? dst->combR : dst->combL;
#else
      FV_Comb *const *from = src->combL;
      FV_Comb **to = dst->combL;
#endif
      to[j] = malloc(sizeof(FV_Comb));
      *to[j] = *from[j];
      to[j]->buffer = malloc(from[j]->bufsize * sizeof(int32_t));
      memcpy(to[j]->buffer, from[j]->buffer, from[j]->bufsize * sizeof(int32_t));
    }
    for (int j = 0; j < src->num_allpasses; ++j) {
#ifdef REVERB_STEREO
      FV_AllPass *const *from = c ? src->allpassR : src->allpassL;
      FV_AllPass **to = c ? dst->allpassR : dst->allpassL;
#else
      FV_AllPass *const *from = src->allpassL;
      FV_AllPass **to = dst->allpassL;
#endif
      to[j] = malloc(sizeof(FV_AllPass));
      *to[j] = *from[j];
      to[j]->buffer = malloc(from[j]->bufsize * sizeof(int32_t));
      memcpy(to[j]->buffer, from[j]->buffer,
             from[j]->bufsize * sizeof(int32_t));
    }
  }
  return dst;
}
static void same_state(const FV_Reverb *x, const FV_Reverb *y) {
  for (int c = 0; c < REVERB_CHANNELS; ++c) {
    for (int j = 0; j < x->num_combs; ++j) {
#ifdef REVERB_STEREO
      const FV_Comb *p = c ? x->combR[j] : x->combL[j];
      const FV_Comb *q = c ? y->combR[j] : y->combL[j];
#else
      const FV_Comb *p = x->combL[j], *q = y->combL[j];
#endif
      assert(p->filterstore == q->filterstore && p->bufidx == q->bufidx);
      assert(!memcmp(p->buffer, q->buffer, p->bufsize * sizeof(int32_t)));
    }
    for (int j = 0; j < x->num_allpasses; ++j) {
#ifdef REVERB_STEREO
      const FV_AllPass *p = c ? x->allpassR[j] : x->allpassL[j];
      const FV_AllPass *q = c ? y->allpassR[j] : y->allpassL[j];
#else
      const FV_AllPass *p = x->allpassL[j], *q = y->allpassL[j];
#endif
      assert(p->bufidx == q->bufidx);
      assert(!memcmp(p->buffer, q->buffer, p->bufsize * sizeof(int32_t)));
    }
  }
}
static void check_reverb(bool full) {
  FV_Reverb *old = FV_Reverb_malloc(FV_INITIALROOM, FV_INITIALDAMP,
                                    FV_INITIALWET, FV_INITIALDRY);
  assert(old && old->num_combs > 0);
#ifdef REVERB_STEREO
  // The stereo default is a single comb/allpass; also cover a full chain.
  if (full) {
    for (int j = old->num_combs; j < 4; ++j) {
      old->combL[j] = FV_Comb_malloc(combtunings[j], old->roomsize, old->damp);
      old->combR[j] = FV_Comb_malloc(combtunings[j] + FV_STEREOSPREAD,
                                     old->roomsize, old->damp);
    }
    for (int j = old->num_allpasses; j < 3; ++j) {
      old->allpassL[j] = FV_AllPass_malloc(allpasstunings[j], old->damp);
      old->allpassR[j] =
          FV_AllPass_malloc(allpasstunings[j] + FV_STEREOSPREAD, old->damp);
    }
    old->num_combs = 4;
    old->num_allpasses = 3;
  }
#else
  (void)full;
#endif
  FV_Reverb *now = clone(old);
  const unsigned sizes[] = {0, 1, 31, 32, 33, 64, 128, 256, 441, 600};
  for (unsigned block = 0; block < 3000; ++block) {
    unsigned n = sizes[block % (sizeof sizes / sizeof *sizes)];
    if (block % 37 == 0) {
      int32_t room = (int32_t)(random_word() % 65537);
      int32_t damp = (int32_t)(random_word() % 65537);
      int32_t wet = (int32_t)(random_word() % 65537);
      FV_Reverb_set_roomsize(old, room); FV_Reverb_set_roomsize(now, room);
      FV_Reverb_set_damp(old, damp); FV_Reverb_set_damp(now, damp);
      FV_Reverb_set_wet(old, wet); FV_Reverb_set_wet(now, wet);
    }
    inputs(n);
    reference_reverb(old, a, n);
    FV_Reverb_process(now, b, n);
    assert(memcmp(a, b, 2 * n * sizeof(*a)) == 0);
    same_state(old, now);
  }
  FV_Reverb_free(old); FV_Reverb_free(now);
}
int main(void) {
  check_multiply();
  check_reverb(false);
  check_reverb(true);
  printf("%s reverb equivalence: 2 x 3000 blocks passed\n",
         REVERB_CHANNELS == 2 ? "stereo" : "mono");
}
#else
static void check_comb(void) {
  Comb *old = Comb_malloc(), *now = Comb_malloc();
  for (unsigned block = 0; block < 6000; ++block) {
    unsigned n = (unsigned[]){0, 1, 64, 128, 256, 441}[block % 6];
    if (block % 23 == 0) {
      Comb_setActive(old, block % 69 != 0, random_word() % 256,
                     random_word() % 256);
      now->on = old->on;
      memcpy(now->duration, old->duration, sizeof old->duration);
      memcpy(now->feedback, old->feedback, sizeof old->feedback);
    }
    if (block % 97 == 0) {
      // Extreme feedback, including overflow of the int32 sum.
      for (int ch = 0; ch < 2; ++ch)
        old->feedback[ch] = now->feedback[ch] = (int32_t)random_word();
    }
    inputs(n);
    reference_comb_filter(old, a, n);
    Comb_process(now, b, n);
    assert(memcmp(a, b, 2 * n * sizeof(*a)) == 0);
    assert(memcmp(old, now, sizeof *old) == 0);
  }
  Comb_free(old); Comb_free(now);
}
static void check_bass_scale(void) {
  const int64_t vals[] = {0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5,
                          (1 << 19) - 1, -(1 << 19) + 1, 1 << 19, -(1 << 19),
                          INT32_MAX, INT32_MIN, 3LL * INT32_MAX,
                          3LL * INT32_MIN};
  const uint16_t vols[] = {0, 1, 2, 3, 1023, 1024, 4095, 4096, 4097, 65535};
  for (unsigned i = 0; i < sizeof vals / sizeof *vals; ++i)
    for (unsigned j = 0; j < sizeof vols / sizeof *vols; ++j)
      assert(WaveBass_scale(vals[i], vols[j]) ==
             reference_bass_scale(vals[i], vols[j]));
  for (int64_t v = -70000; v <= 70000; ++v)
    for (uint16_t vol = 4090; vol <= 4096; ++vol)
      assert(WaveBass_scale(v, vol) == reference_bass_scale(v, vol));
  for (unsigned i = 0; i < 4000000; ++i) {
    int64_t v = (int64_t)(int32_t)random_word() >> (random_word() % 32);
    if (i % 5 == 0)
      v = (int64_t)(int32_t)random_word() + (int32_t)random_word() +
          (int32_t)random_word();
    uint16_t vol = (uint16_t)(i % 7 ? random_word() % 4097 : random_word());
    assert(WaveBass_scale(v, vol) == reference_bass_scale(v, vol));
  }
}
// The block helper must equal per-sample WaveBass_next, including the idle
// skip, note onsets and releases.
static void check_bass_block(void) {
  WaveBass *old = WaveBass_malloc(), *now = WaveBass_malloc();
  for (unsigned block = 0; block < 1500; ++block) {
    unsigned n = (unsigned[]){1, 64, 128, 441}[block % 4];
    if (block % 40 == 3) {
      uint8_t note = random_word() % 24;
      WaveBass_note_on(old, note); WaveBass_note_on(now, note);
    }
    if (block % 40 == 25) { WaveBass_release(old); WaveBass_release(now); }
    if (block % 300 == 7) {
      uint16_t vol = random_word() % 5000;
      WaveBass_set_volume(old, vol); WaveBass_set_volume(now, vol);
    }
    inputs(n);
    for (unsigned i = 0; i < n; ++i) {
      int32_t v = WaveBass_next(old);
      a[2 * i] += v; a[2 * i + 1] += v;
    }
    WaveBass_add_block(now, b, n);
    assert(memcmp(a, b, 2 * n * sizeof(*a)) == 0);
    assert(old->change_count == now->change_count);
    for (unsigned i = 0; i < WAVETABLEBASS_MAX; ++i)
      assert(!memcmp(old->osc[i]->active, now->osc[i]->active,
                     sizeof old->osc[i]->active));
  }
  WaveBass_free(old); WaveBass_free(now);
}
static void check_bitcrush(void) {
  static int16_t x[1200], y[1200];
  for (unsigned block = 0; block < 20000; ++block) {
    uint16_t n = (uint16_t)(random_word() % 1200);
    uint8_t rate = (uint8_t)random_word(), bits = (uint8_t)random_word();
    for (unsigned i = 0; i < n; ++i) x[i] = y[i] = (int16_t)random_word();
    reference_bitcrush(x, n, rate, bits);
    Bitcrush_process(y, n, rate, bits);
    assert(memcmp(x, y, n * sizeof *x) == 0);
  }
}
int main(void) {
  check_multiply();
  check_bitcrush();
  check_comb();
  check_bass_scale();
  check_bass_block();
  puts("FX equivalence: multiply, bitcrush, 6000 comb blocks, bass scale/blocks passed");
}
#endif
