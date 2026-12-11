// Helpers for the fixed-size chord history and the B+A slice sequence.
#ifndef LIB_BUTTON_HISTORY_H
#define LIB_BUTTON_HISTORY_H

#include <stdint.h>

static inline void button_history_append(uint8_t *history, uint8_t capacity,
                                         uint8_t *count, uint8_t key) {
  if (*count < capacity) {
    history[(*count)++] = key;
  }
}

// Only pad presses are steps. Repressing a modifier must not wrap to 252-255.
// Return the number actually copied, since playback uses it as the modulus.
static inline uint8_t button_sequence_copy(uint8_t *sequence, uint8_t capacity,
                                           const uint8_t *keys, uint8_t count) {
  uint8_t length = 0;
  for (uint8_t i = 0; i < count && length < capacity; ++i) {
    if (keys[i] >= 4 && keys[i] < 20) {
      sequence[length++] = keys[i] - 4;
    }
  }
  return length;
}

#endif
