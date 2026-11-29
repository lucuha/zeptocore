// Copyright 2023-2025 Zack Scholl, GPLv3.0

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fixedpoint.h"

/* all pass filter */
typedef struct FV_AllPass {
  int32_t feedback;
  int32_t *buffer;
  int bufsize;
  int bufidx;
} FV_AllPass;

void FV_AllPass_set_feedback(FV_AllPass *self, int32_t feedback) {
  self->feedback = feedback;
}

FV_AllPass *FV_AllPass_malloc(int bufsize, int32_t feedback) {
  FV_AllPass *self = (FV_AllPass *)malloc(sizeof(FV_AllPass));
  if (self == NULL) {
    return NULL;
  }
  self->buffer = (int32_t *)malloc(bufsize * sizeof(int32_t));
  if (self->buffer == NULL) {
    free(self);
    return NULL;
  }
  memset(self->buffer, 0, bufsize * sizeof(int32_t));
  self->bufsize = bufsize;
  self->bufidx = 0;
  self->feedback = feedback;
  return self;
}

void FV_AllPass_free(FV_AllPass *self) {
  if (self == NULL) {
    return;
  }
  if (self->buffer) {
    free(self->buffer);
  }
  free(self);
}

static inline int32_t FV_AllPass_process(FV_AllPass *self, int32_t input) {
  int32_t bufout;
  bufout = self->buffer[self->bufidx];
  self->buffer[self->bufidx] = input + q16_16_multiply(bufout, self->feedback);
  if (++(self->bufidx) >= self->bufsize)
    self->bufidx = 0;
  return -input + bufout;
}

/* all pass filter */
typedef struct FV_Comb {
  int32_t feedback;
  int32_t filterstore;
  int32_t damp1;
  int32_t damp2;
  int32_t *buffer;
  int bufsize;
  int bufidx;
} FV_Comb;

void FV_Comb_set_feedback(FV_Comb *self, int32_t feedback) {
  self->feedback = feedback;
}

void FV_Comb_set_damp(FV_Comb *self, int32_t damp) {
  self->damp1 = damp;
  self->damp2 = Q16_16_1 - damp;
}

FV_Comb *FV_Comb_malloc(int bufsize, int32_t feedback, int32_t damp) {
  FV_Comb *self = (FV_Comb *)malloc(sizeof(FV_Comb));
  if (self == NULL) {
    return NULL;
  }
  self->feedback = feedback;
  self->filterstore = 0;
  self->damp1 = damp;
  self->damp2 = Q16_16_1 - damp;
  self->bufidx = 0;
  self->buffer = (int32_t *)malloc(bufsize * sizeof(int32_t));
  if (self->buffer == NULL) {
    free(self);
    return NULL;
  }
  memset(self->buffer, 0, bufsize * sizeof(int32_t));
  self->bufsize = bufsize;
  return self;
}

void FV_Comb_free(FV_Comb *self) {
  //   printf("[FV_Comb_free] freeing comb\n");
  if (self) {
    if (self->buffer) {
      //   printf("[FV_Comb_free] freeing buffer\n");
      free(self->buffer);
    }
    // printf("[FV_Comb_free] freeing self\n");
    free(self);
  }
}

static inline int32_t FV_Comb_process(FV_Comb *self, int32_t input) {
  int32_t output = self->buffer[self->bufidx];
  self->filterstore = q16_16_multiply(output, self->damp2) +
                      q16_16_multiply(self->filterstore, self->damp1);
  self->buffer[self->bufidx] =
      input + q16_16_multiply(self->filterstore, self->feedback);
  if (++self->bufidx >= self->bufsize)
    self->bufidx = 0;
  return output;
}

// Block forms of the per-sample comb/allpass steps above. Each filter's state
// depends only on its own input sequence, so running one filter across a
// chunk and then the next is exactly equivalent to the per-sample order, while
// keeping the filter state in registers instead of reloading it per sample.
static inline void FV_Comb_process_block(FV_Comb *self, const int32_t *input,
                                         int32_t *output, unsigned int n) {
  int32_t *const buffer = self->buffer;
  const int bufsize = self->bufsize;
  const int32_t feedback = self->feedback;
  const int32_t damp1 = self->damp1, damp2 = self->damp2;
  int32_t filterstore = self->filterstore;
  int bufidx = self->bufidx;
  for (unsigned int i = 0; i < n; i++) {
    const int32_t out = buffer[bufidx];
    filterstore =
        q16_16_multiply(out, damp2) + q16_16_multiply(filterstore, damp1);
    buffer[bufidx] = input[i] + q16_16_multiply(filterstore, feedback);
    if (++bufidx >= bufsize) bufidx = 0;
    output[i] += out;
  }
  self->filterstore = filterstore;
  self->bufidx = bufidx;
}

static inline void FV_AllPass_process_block(FV_AllPass *self, int32_t *samples,
                                            unsigned int n) {
  int32_t *const buffer = self->buffer;
  const int bufsize = self->bufsize;
  const int32_t feedback = self->feedback;
  int bufidx = self->bufidx;
  for (unsigned int i = 0; i < n; i++) {
    const int32_t input = samples[i];
    const int32_t bufout = buffer[bufidx];
    buffer[bufidx] = input + q16_16_multiply(bufout, feedback);
    if (++bufidx >= bufsize) bufidx = 0;
    samples[i] = -input + bufout;
  }
  self->bufidx = bufidx;
}

// Chunk length for FV_Reverb_process scratch arrays (kept small: core 1 stack).
#define FV_CHUNK 32

// tuning
#define FV_NUMCOMBS_MAX 8
#define FV_NUMALLPASSES_MAX 4
#define FV_NUMCOMBS_DEFAULT 1
#define FV_NUMALLPASSES_DEFAULT 1
#define FV_REVERB_HEAP_RESERVE 4096
#define FV_MUTED 0
#define FV_FIXEDGAIN (q16_16_float_to_fp(0.015f))
#define FV_SCALEWET (3 * Q16_16_1)
#define FV_SCALEDRY (2 * Q16_16_1)
#define FV_SCALEDAMP (q16_16_float_to_fp(0.4f))
#define FV_SCALEROOM (q16_16_float_to_fp(0.28f))
#define FV_OFFSETROOM (q16_16_float_to_fp(0.7f))
#define FV_INITIALROOM (q16_16_float_to_fp(0.75f))
#define FV_INITIALDAMP (q16_16_float_to_fp(1.0f))
#define FV_INITIALWET (q16_16_float_to_fp(0.75f))
#define FV_INITIALDRY (q16_16_float_to_fp(0.25f))
#define FV_INITIALWIDTH Q16_16_1
#define FV_INITIALMODE 0
#define FV_FREEZEMODE 0.5f
#define FV_STEREOSPREAD 23
const int combtunings[8] = {1116, 1557, 1188, 1491, 1356, 1277, 1422, 1617};
const int allpasstunings[4] = {556, 441, 341, 225};

typedef struct FV_Reverb {
  int32_t gain;
  int32_t roomsize;
  int32_t damp;
  int32_t wet, wet1, wet2;
  int32_t dry;
  int32_t width;
  int8_t num_combs;
  int8_t num_allpasses;

  // Comb filters
  FV_Comb *combL[FV_NUMCOMBS_MAX];
  FV_Comb *combR[FV_NUMCOMBS_MAX];

  // Allpass filters
  FV_AllPass *allpassL[FV_NUMALLPASSES_MAX];
  FV_AllPass *allpassR[FV_NUMALLPASSES_MAX];

} FV_Reverb;

void FV_Reverb_free(FV_Reverb *self);

int FV_Reverb_heap_size(int num_combs, int num_allpasses) {
  int total_size = sizeof(FV_Reverb);
  for (int i = 0; i < num_combs; i++) {
    total_size += 2 * sizeof(FV_Comb) + sizeof(int32_t) * combtunings[i] +
                  sizeof(int32_t) * (combtunings[i] + FV_STEREOSPREAD);
  }
  for (int i = 0; i < num_allpasses; i++) {
    total_size += 2 * sizeof(FV_AllPass) + sizeof(int32_t) * allpasstunings[i] +
                  sizeof(int32_t) * (allpasstunings[i] + FV_STEREOSPREAD);
  }

  return total_size;
}

void FV_Reverb_set_roomsize(FV_Reverb *self, int32_t roomsize) {
  self->roomsize = q16_16_multiply(roomsize, FV_SCALEROOM) + FV_OFFSETROOM;
  for (int i = 0; i < self->num_combs; i++) {
    FV_Comb_set_feedback(self->combL[i], self->roomsize);
    FV_Comb_set_feedback(self->combR[i], self->roomsize);
  }
}

void FV_Reverb_set_damp(FV_Reverb *self, int32_t damp) {
  self->damp = q16_16_multiply(damp, FV_SCALEDAMP);
  for (int i = 0; i < self->num_combs; i++) {
    FV_Comb_set_damp(self->combL[i], self->damp);
    FV_Comb_set_damp(self->combR[i], self->damp);
  }
  for (int i = 0; i < self->num_allpasses; i++) {
    FV_AllPass_set_feedback(self->allpassL[i], self->damp);
    FV_AllPass_set_feedback(self->allpassR[i], self->damp);
  }
}

void FV_Reverb_set_wet(FV_Reverb *self, int32_t wet) {
  self->wet = q16_16_multiply(wet, FV_SCALEWET);
  self->dry = q16_16_multiply(Q16_16_1 - wet, FV_SCALEDRY);
  self->wet1 = q16_16_multiply(self->wet, self->width / 2 + Q16_16_0_5);
  self->wet2 = q16_16_multiply(self->wet, (Q16_16_1 - self->width) / 2);
}

FV_Reverb *FV_Reverb_malloc(int32_t roomsize, int32_t damp, int32_t wet,
                            int32_t dry) {
  const int8_t num_combs = FV_NUMCOMBS_DEFAULT;
  const int8_t num_allpasses = FV_NUMALLPASSES_DEFAULT;
  const int heap_size = FV_Reverb_heap_size(num_combs, num_allpasses);
  if (getFreeHeap() < (uint32_t)(heap_size + FV_REVERB_HEAP_RESERVE)) {
    printf("[FV_Reverb_malloc] skipped: need %d bytes plus %d-byte reserve\n",
           heap_size, FV_REVERB_HEAP_RESERVE);
    return NULL;
  }
  printf("[FV_Reverb_malloc] num_combs: %d, num_allpasses: %d\n", num_combs,
         num_allpasses);

  FV_Reverb *self = (FV_Reverb *)malloc(sizeof(FV_Reverb));
  if (self == NULL) {
    return NULL;
  }
  memset(self, 0, sizeof(*self));
  self->width = Q16_16_1;
  self->roomsize = q16_16_multiply(roomsize, FV_SCALEROOM) + FV_OFFSETROOM;
  self->damp = q16_16_multiply(damp, FV_SCALEDAMP);
  self->wet = q16_16_multiply(wet, FV_SCALEWET);
  self->dry = q16_16_multiply(dry, FV_SCALEDRY);
  self->wet1 = q16_16_multiply(self->wet, self->width / 2 + Q16_16_0_5);
  self->wet2 = q16_16_multiply(self->wet, (Q16_16_1 - self->width) / 2);

  self->gain =
      q16_16_float_to_fp(1.0 / (float)(num_combs + num_allpasses) / 6.0f);

  for (int i = 0; i < num_combs; i++) {
    self->combL[i] = FV_Comb_malloc(combtunings[i], self->roomsize, self->damp);
    if (self->combL[i] == NULL) {
      goto allocation_failed;
    }
    self->combR[i] = FV_Comb_malloc(combtunings[i] + FV_STEREOSPREAD,
                                    self->roomsize, self->damp);
    if (self->combR[i] == NULL) {
      FV_Comb_free(self->combL[i]);
      self->combL[i] = NULL;
      goto allocation_failed;
    }
    self->num_combs++;
  }
  for (int i = 0; i < num_allpasses; i++) {
    self->allpassL[i] = FV_AllPass_malloc(allpasstunings[i], self->damp);
    self->allpassR[i] =
        FV_AllPass_malloc(allpasstunings[i] + FV_STEREOSPREAD, self->damp);
    if (self->allpassL[i] == NULL || self->allpassR[i] == NULL) {
      FV_AllPass_free(self->allpassL[i]);
      FV_AllPass_free(self->allpassR[i]);
      self->allpassL[i] = NULL;
      self->allpassR[i] = NULL;
      goto allocation_failed;
    }
    self->num_allpasses++;
  }
  // printf("[freeverb_fp] allocated\n");
  return self;

allocation_failed:
  FV_Reverb_free(self);
  return NULL;
}

void FV_Reverb_free(FV_Reverb *self) {
  if (self == NULL) {
    return;
  }
  // printf("[freeverb_fp] freeing %d combs\n", self->num_combs);
  for (int i = 0; i < self->num_combs; i++) {
    // printf("[freeverb_fp] freeing combl %d\n", i);
    FV_Comb_free(self->combL[i]);
    // printf("[freeverb_fp] freeing combr %d\n", i);
    FV_Comb_free(self->combR[i]);
  }
  // printf("[freeverb_fp] freeing allpasses\n");
  for (int i = 0; i < self->num_allpasses; i++) {
    FV_AllPass_free(self->allpassL[i]);
    FV_AllPass_free(self->allpassR[i]);
  }
  // printf("[freeverb_fp] freeing self\n");
  free(self);
}

void __not_in_flash_func(FV_Reverb_process)(FV_Reverb *self, int32_t *buf,
                                            unsigned int nr_samples) {
  int32_t input[FV_CHUNK], out[FV_CHUNK];
  const int32_t gain = self->gain, dry = self->dry, wet = self->wet;
  for (unsigned int base = 0; base < nr_samples; base += FV_CHUNK) {
    const unsigned int n =
        nr_samples - base < FV_CHUNK ? nr_samples - base : FV_CHUNK;
    int32_t *const frame = buf + 2 * base;
    // Left and right run through independent filters; process each channel's
    // chain over the chunk, mixing it back before the other channel starts.
    for (unsigned int channel = 0; channel < 2; channel++) {
      FV_Comb *const *combs = channel ? self->combR : self->combL;
      FV_AllPass *const *allpasses = channel ? self->allpassR : self->allpassL;
      for (unsigned int i = 0; i < n; i++) {
        input[i] = q16_16_multiply(frame[2 * i + channel], gain);
        out[i] = 0;
      }

      // accumulate comb filters in parallel
      for (int j = 0; j < self->num_combs; j++) {
        FV_Comb_process_block(combs[j], input, out, n);
      }

      // feed through allpasses in series
      for (int j = 0; j < self->num_allpasses; j++) {
        FV_AllPass_process_block(allpasses[j], out, n);
      }

      // calculate output mixing with anything already there
      for (unsigned int i = 0; i < n; i++) {
        frame[2 * i + channel] = q16_16_multiply(frame[2 * i + channel], dry) +
                                 q16_16_multiply(out[i], wet);
      }
    }
  }
}
