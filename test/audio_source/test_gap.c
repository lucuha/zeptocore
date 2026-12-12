// Replay normal, late and recovered transfers through the actual DMA submit
// code. The host stubs intercept PCM before it reaches hardware.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/audio_i2s.h"
#include "my_pico_audio_i2s/audio_gap.h"

#define DEBUG_PINS_XOR(...)
#define ZD_CALL(...)
#include "gap_config.h"
static audio_gap_t audio_gap;
static audio_buffer_t silence_buffer, ready;
static audio_buffer_pool_t *audio_i2s_consumer;
static struct { audio_buffer_t *playing_buffer; unsigned dma_channel; } shared_state;
static audio_format_t fmt = {44100, AUDIO_PCM_FORMAT_S16, AUDIO_CHANNEL_STEREO};
static const audio_format_t *_i2s_output_audio_format = &fmt;
static audio_buffer_format_t pio_i2s_consumer_buffer_format = {&fmt, 4};
static mem_buffer_t mem, samples;
static int16_t pcm[256 * 2];
static bool missing;

static mem_buffer_t *pico_buffer_alloc(unsigned bytes) {
  mem.bytes = malloc(bytes);
  assert(mem.bytes);
  mem.size = bytes;
  memset(mem.bytes, 0x56, bytes); // do not depend on a zeroing allocator
  return &mem;
}
#define panic(...) abort()
static void setup(unsigned res_bits) {
#include "silence_setup.h"
}
audio_buffer_t *take_audio_buffer(audio_buffer_pool_t *pool, bool block) {
  assert(!pool && !block);
  return missing ? NULL : &ready;
}
static void dma_channel_transfer_from_buffer_now(unsigned channel,
                                                const void *src, unsigned words) {
  assert(channel == 0);
  const mem_buffer_t *b = missing ? &mem : &samples;
  assert(b->bytes == src && words * 4 <= b->size);
  assert(words == (missing ? 256 : ready.sample_count) *
         (fmt.pcm_format == AUDIO_PCM_FORMAT_S32 ? 2u : 1u));
}
#include "start_dma.h"
static void send(bool miss, unsigned frames) {
  missing = miss;
  ready.sample_count = frames;
  audio_start_dma_transfer();
  assert(shared_state.playing_buffer == (missing ? NULL : &ready));
  shared_state.playing_buffer = NULL;
}
int main(void) {
  setup(16);
  assert(silence_buffer.sample_count == 256 && mem.size == 1024);
  for (unsigned i = 0; i < mem.size; ++i) assert(!mem.bytes[i]);
  samples = (mem_buffer_t){(uint8_t *)pcm, sizeof pcm};
  ready.buffer = &samples;
  ready.format = &pio_i2s_consumer_buffer_format;
  int16_t *gap = (int16_t *)mem.bytes;
  for (unsigned i = 0; i < 256; ++i) {
    pcm[2*i] = INT16_MIN;
    pcm[2*i+1] = INT16_MAX;
  }
  send(false, 256);
  assert(pcm[0] == INT16_MIN && pcm[1] == INT16_MAX);
  send(true, 0);
  assert(gap[0] == (AUDIO_GAP_PRESERVE_LEFT ? 0 : INT16_MIN));
  assert(gap[1] == INT16_MAX);
  for (unsigned i = 1; i < 256; ++i) {
    assert(gap[2*i] >= gap[2*i-2] && gap[2*i+1] <= gap[2*i-1]);
    assert(abs(gap[2*i] - gap[2*i-2]) <= 1024);
    assert(abs(gap[2*i+1] - gap[2*i-1]) <= 1024);
    if (i >= 32) assert(!gap[2*i] && !gap[2*i+1]);
  }
  send(true, 0);
  for (unsigned i = 0; i < mem.size; ++i) assert(!mem.bytes[i]);
  send(false, 3);
  assert(pcm[0] == (AUDIO_GAP_PRESERVE_LEFT ? INT16_MIN : -1024));
  assert(pcm[5] == INT16_MAX * 3 / 32);
  memset(pcm, 0, sizeof pcm);
  for (unsigned i = 0; i < 256; ++i) pcm[2*i] = INT16_MIN;
  send(false, 256);
  assert(pcm[0] == (AUDIO_GAP_PRESERVE_LEFT ? INT16_MIN : -4096));
  assert(pcm[56] == INT16_MIN && pcm[58] == INT16_MIN);
#ifdef INCLUDE_ZEPTOCORE
  // A SYNC pulse can still be in queued PCM while the foreground is already
  // back in audio mode. Conversely, the next buffer can already have PCM
  // while the foreground turns SYNC on. Do not change the left lane in either
  // direction and, in particular, never repeat a pulse in the fallback.
  for (unsigned i = 0; i < 256; ++i)
    pcm[2*i] = INT16_MAX - (int)i % 2;
  send(false, 256);
  send(true, 0);
  for (unsigned i = 0; i < 256; ++i) assert(!gap[2*i]);
  send(false, 256);
  for (unsigned i = 0; i < 256; ++i)
    assert(pcm[2*i] == INT16_MAX - (int)i % 2);
  send(true, 0);
  for (unsigned i = 0; i < 256; ++i)
    pcm[2*i] = INT16_MIN + (int)i;
  send(false, 256);
  for (unsigned i = 0; i < 256; ++i)
    assert(pcm[2*i] == INT16_MIN + (int)i);
#endif
  free(mem.bytes);
  fmt.pcm_format = AUDIO_PCM_FORMAT_S32;
  setup(32);
  send(true, 0);
  assert(mem.size == 2048);
  for (unsigned i = 0; i < mem.size; ++i) assert(!mem.bytes[i]);
  free(mem.bytes);
  puts("I2S: fallback size, repeated starvation, split recovery, clock and S32 passed");
}
