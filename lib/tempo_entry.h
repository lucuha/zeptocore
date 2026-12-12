// Copyright 2026 Zack Scholl, GPLv3.0
// Numeric tempo entry: hold A, then B, and type the BPM on the pads.
//
// Pads 1-9 enter digits 1-9 and pad 10 enters 0. A tempo is always three
// digits (tempos below 100 start with 0, e.g. "095") and is set the moment
// the third digit is pressed. Releasing A or B before then discards the
// entry, as does pad 16. Pad 15 deletes just the most recent digit.
// Values outside 30-300 BPM are discarded.
#ifndef LIB_TEMPO_ENTRY_H
#define LIB_TEMPO_ENTRY_H 1
#include <stdbool.h>
#include <stdint.h>

#define TEMPO_ENTRY_MIN 30
#define TEMPO_ENTRY_MAX 300
#define TEMPO_ENTRY_DIGITS 3
#define TEMPO_ENTRY_PAD_ZERO 9    // pad 10 (0-based index 9)
#define TEMPO_ENTRY_PAD_BACK 14   // pad 15
#define TEMPO_ENTRY_PAD_CLEAR 15  // pad 16

typedef struct TempoEntry {
  uint16_t value;
  uint8_t digits;
  char text[TEMPO_ENTRY_DIGITS + 1];  // digits typed so far, for display
} TempoEntry;

typedef enum TempoEntryResult {
  TEMPO_ENTRY_IGNORED,   // pad has no meaning in tempo entry
  TEMPO_ENTRY_TYPED,     // a digit was added; show entry->text
  TEMPO_ENTRY_CLEARED,   // entry was cleared
  TEMPO_ENTRY_COMMIT,    // *bpm holds a valid tempo to apply
  TEMPO_ENTRY_INVALID,   // complete entry was out of range and discarded
} TempoEntryResult;

static inline void tempo_entry_reset(TempoEntry *entry) {
  entry->value = 0;
  entry->digits = 0;
  entry->text[0] = '\0';
}

static inline TempoEntryResult tempo_entry_finish(TempoEntry *entry,
                                                  uint16_t *bpm) {
  const uint16_t value = entry->value;
  tempo_entry_reset(entry);
  if (value < TEMPO_ENTRY_MIN || value > TEMPO_ENTRY_MAX) {
    return TEMPO_ENTRY_INVALID;
  }
  *bpm = value;
  return TEMPO_ENTRY_COMMIT;
}

// pad is the 0-based pad index (0-15).
static inline TempoEntryResult tempo_entry_press(TempoEntry *entry,
                                                 uint8_t pad, uint16_t *bpm) {
  if (pad == TEMPO_ENTRY_PAD_CLEAR) {
    tempo_entry_reset(entry);
    return TEMPO_ENTRY_CLEARED;
  }
  if (pad == TEMPO_ENTRY_PAD_BACK) {
    if (entry->digits == 0) {
      return TEMPO_ENTRY_IGNORED;
    }
    entry->value /= 10;
    entry->text[--entry->digits] = '\0';
    return entry->digits ? TEMPO_ENTRY_TYPED : TEMPO_ENTRY_CLEARED;
  }
  if (pad > TEMPO_ENTRY_PAD_ZERO) {
    return TEMPO_ENTRY_IGNORED;
  }
  const uint8_t digit = pad == TEMPO_ENTRY_PAD_ZERO ? 0 : pad + 1;
  entry->value = entry->value * 10 + digit;
  entry->text[entry->digits++] = (char)('0' + digit);
  entry->text[entry->digits] = '\0';
  if (entry->digits == TEMPO_ENTRY_DIGITS) {
    return tempo_entry_finish(entry, bpm);
  }
  return TEMPO_ENTRY_TYPED;
}

// Call when A or B is released. An unfinished entry is discarded, so a
// tempo only ever changes on the third digit; an empty entry does nothing.
static inline TempoEntryResult tempo_entry_release(TempoEntry *entry) {
  if (entry->digits == 0) {
    return TEMPO_ENTRY_IGNORED;
  }
  tempo_entry_reset(entry);
  return TEMPO_ENTRY_CLEARED;
}
#endif
