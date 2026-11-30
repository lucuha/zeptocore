// Frozen per-sample forms of the effects optimized for the Cortex-M0+, used to
// check that the optimized code produces identical output and state.
// Copyright 2023-2025 Zack Scholl, GPLv3.0

// The original q16_16_multiply: a full signed 64-bit product.
static int32_t reference_q16(int32_t a, int32_t b) {
  return (int32_t)((((int64_t)a) * b) >> 16);
}

#ifdef REVERB_ONLY
static int32_t reference_allpass(FV_AllPass *self, int32_t input) {
  int32_t bufout = self->buffer[self->bufidx];
  self->buffer[self->bufidx] = input + reference_q16(bufout, self->feedback);
  if (++(self->bufidx) >= self->bufsize) self->bufidx = 0;
  return -input + bufout;
}

static int32_t reference_comb(FV_Comb *self, int32_t input) {
  int32_t output = self->buffer[self->bufidx];
  self->filterstore = reference_q16(output, self->damp2) +
                      reference_q16(self->filterstore, self->damp1);
  self->buffer[self->bufidx] =
      input + reference_q16(self->filterstore, self->feedback);
  if (++self->bufidx >= self->bufsize) self->bufidx = 0;
  return output;
}

#ifdef REVERB_STEREO
static void reference_reverb(FV_Reverb *self, int32_t *buf,
                             unsigned int nr_samples) {
  int32_t outL, outR, inputL, inputR;
  for (unsigned int i = 0; i < nr_samples; i++) {
    outL = outR = 0;
    inputL = reference_q16(buf[2 * i + 0], self->gain);
    inputR = reference_q16(buf[2 * i + 1], self->gain);
    for (int j = 0; j < self->num_combs; j++) {
      outL += reference_comb(self->combL[j], inputL);
      outR += reference_comb(self->combR[j], inputR);
    }
    for (int j = 0; j < self->num_allpasses; j++) {
      outL = reference_allpass(self->allpassL[j], outL);
      outR = reference_allpass(self->allpassR[j], outR);
    }
    buf[2 * i + 0] = reference_q16(buf[2 * i + 0], self->dry) +
                     reference_q16(outL, self->wet);
    buf[2 * i + 1] = reference_q16(buf[2 * i + 1], self->dry) +
                     reference_q16(outR, self->wet);
  }
}
#else
static void reference_reverb(FV_Reverb *self, int32_t *buf,
                             unsigned int nr_samples) {
  int32_t outL, inputL;
  for (int i = 0; i < (int)nr_samples; i++) {
    outL = 0;
    inputL = reference_q16(buf[2 * i + 0], self->gain);
    for (int j = 0; j < self->num_combs; j++) {
      outL += reference_comb(self->combL[j], inputL);
    }
    for (int j = 0; j < self->num_allpasses; j++) {
      outL = reference_allpass(self->allpassL[j], outL);
    }
    buf[2 * i + 0] = reference_q16(buf[2 * i + 0], self->dry) +
                     reference_q16(outL, self->wet);
    buf[2 * i + 1] = reference_q16(buf[2 * i + 1], self->dry) +
                     reference_q16(outL, self->wet);
  }
}
#endif
#else
static void reference_comb_filter(Comb *self, int32_t *samples,
                                  uint16_t num_samples) {
  for (int ii = 0; ii < num_samples; ii++) {
    if (!self->on) {
      self->ringbuffer[0][self->index] = samples[ii * 2 + 0];
      self->ringbuffer[1][self->index] = samples[ii * 2 + 1];
    } else {
      for (uint8_t ch = 0; ch < 2; ch++) {
        int16_t index_delay = self->index - self->duration[ch];
        if (index_delay < 0) {
          index_delay += COMB_RINGBUFFER_SIZE;
        }
        int64_t val = (int64_t)samples[ii * 2 + ch] +
                      (int64_t)reference_q16(self->feedback[ch],
                                             self->ringbuffer[ch][index_delay]);
        if (val > 32000) {
          val = 65535 - val;
        } else if (val < -32000) {
          val = -65536 - val;
        }
        self->ringbuffer[ch][self->index] = (int32_t)val;
        samples[ii * 2 + ch] = (int64_t)self->ringbuffer[ch][self->index] / 4;
      }
    }
    self->index++;
    if (self->index >= COMB_RINGBUFFER_SIZE) {
      self->index = 0;
    }
  }
}

static void reference_bitcrush(int16_t *values, uint16_t num_values,
                               uint8_t sample_rate, uint8_t bitrate) {
  sample_rate = linlin(sample_rate, 0, 255, 1, 8);
  bitrate = linlin(bitrate, 0, 255, 0, 12);
  for (int i = 0; i < num_values; i++) {
    if (i % sample_rate == 0) {
      values[i] = (values[i] >> bitrate) << bitrate;
    } else {
      values[i] = values[i - 1];
    }
  }
}

// The original WaveBass_next output scaling, (val << 4) * volume / 3, with
// the shift written as a multiply so the sanitizer accepts negative values.
static int32_t reference_bass_scale(int64_t val, uint16_t volume) {
  return (int32_t)(val * 16 * volume / WAVETABLEBASS_MAX);
}
#endif
