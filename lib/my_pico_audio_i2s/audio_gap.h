// SPDX-License-Identifier: BSD-3-Clause
#ifndef ZEPTOCORE_AUDIO_GAP_H
#define ZEPTOCORE_AUDIO_GAP_H

#include <stdbool.h>
#include <stdint.h>

// Called only on the DMA side, before handing a stereo S16 buffer to DMA.
// A short consumer block can split the recovery ramp over multiple transfers.
enum { AUDIO_GAP_RAMP = 32 };
typedef struct {
  int16_t last[2];
  unsigned fade_in;
} audio_gap_t;

static inline void audio_gap_s16(audio_gap_t *state, int16_t *pcm,
                                 unsigned frames, bool missing, bool preserve_left) {
  if (!frames) return;
  if (missing) {
    // The fallback buffer was zeroed once during setup. Always rewrite its
    // prefix, even on consecutive misses, so a ramp is never replayed.
    const int32_t l = preserve_left ? 0 : state->last[0];
    const int32_t r = state->last[1];
    for (unsigned i = 0; i < AUDIO_GAP_RAMP && i < frames; ++i) {
      int32_t gain = AUDIO_GAP_RAMP - i;
      pcm[2*i] = (int16_t)(l * gain / AUDIO_GAP_RAMP);
      pcm[2*i+1] = (int16_t)(r * gain / AUDIO_GAP_RAMP);
    }
    state->last[0] = state->last[1] = 0;
    state->fade_in = AUDIO_GAP_RAMP;
    return;
  }

  for (unsigned i = 0; state->fade_in && i < frames; ++i) {
    --state->fade_in;
    int32_t gain = AUDIO_GAP_RAMP - state->fade_in;
    if (!preserve_left)
      pcm[2*i] = (int16_t)((int32_t)pcm[2*i] * gain / AUDIO_GAP_RAMP);
    pcm[2*i+1] = (int16_t)((int32_t)pcm[2*i+1] * gain / AUDIO_GAP_RAMP);
  }
  state->last[0] = preserve_left ? 0 : pcm[2*frames-2];
  state->last[1] = pcm[2*frames-1];
}
#endif
