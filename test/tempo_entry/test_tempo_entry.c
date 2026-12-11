// Numeric tempo entry: commit only on the third digit, discard on release
// or clear, ignored pads and range checks.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tempo_entry.h"
#include "button_history.h"

static void check_button_history(void) {
  uint8_t history[100], count = 0;
  uint8_t steps[64];
  button_history_append(history, sizeof history, &count, 1);
  button_history_append(history, sizeof history, &count, 0);
  for (unsigned i = 0; i < 500; ++i)
    button_history_append(history, sizeof history, &count, 4 + i % 16);
  assert(count == sizeof history);
  assert(history[0] == 1 && history[1] == 0 && history[99] == 5);
  assert(button_sequence_copy(steps, sizeof steps, history + 2, count - 2) == 64);
  for (unsigned i = 0; i < 64; ++i) assert(steps[i] == i % 16);
  const uint8_t mixed[] = {0, 1, 4, 2, 3, 19, 20, 255};
  assert(!button_sequence_copy(steps, sizeof steps, mixed, 2));
  assert(button_sequence_copy(steps, sizeof steps, mixed, sizeof mixed) == 2);
  assert(steps[0] == 0 && steps[1] == 15);
}

static uint64_t now_us;
static uint64_t time_us_64(void) { return now_us; }
#include "taptempo.h"

static uint16_t tap_after(TapTempo *tap, uint64_t us) {
  now_us += us;
  return TapTempo_tap(tap);
}

static void check_tap_tempo(void) {
  TapTempo *tap = TapTempo_malloc();
  assert(tap);
  for (unsigned i = 0; i < TAPTEMPO_SIZE; ++i) assert(tap->taps[i] == 0);
  assert(tap_after(tap, 250000) == 0);
  assert(tap_after(tap, 500000) == 0);
  assert(tap_after(tap, 500000) == 120);
  for (unsigned i = 0; i < TAPTEMPO_SIZE + 1; ++i)
    assert(tap_after(tap, 500000) == 120);

  // Both a 16-bit millisecond wrap and a 32-bit microsecond wrap used to
  // turn long idle times into apparently valid consecutive taps.
  const uint64_t gaps[] = {66036000, (1ULL << 32) + 500000, 1001000};
  for (unsigned i = 0; i < sizeof gaps / sizeof gaps[0]; ++i) {
    assert(tap_after(tap, gaps[i]) == 0);
    assert(tap_after(tap, 400000) == 0);
    assert(tap_after(tap, 400000) == 150);
  }
  TapTempo_reset(tap);
  assert(tap_after(tap, 100000) == 0);
  assert(tap_after(tap, 1000000) == 0);
  assert(tap_after(tap, 0) == 0);
  assert(tap_after(tap, 1000000) == 60);
  TapTempo_free(tap);
}

// Pad index for a digit: pads 1-9 -> 1-9, pad 10 -> 0.
static uint8_t pad(unsigned digit) { return digit == 0 ? 9 : digit - 1; }

static TempoEntryResult type(TempoEntry *e, const char *digits, uint16_t *bpm) {
  TempoEntryResult r = TEMPO_ENTRY_IGNORED;
  for (const char *c = digits; *c; ++c) r = tempo_entry_press(e, pad(*c - '0'), bpm);
  return r;
}

int main(void) {
  TempoEntry e;
  uint16_t bpm = 0;
  tempo_entry_reset(&e);

  // Every three-digit value commits on its third digit iff in range.
  for (unsigned v = 0; v < 1000; ++v) {
    char text[4];
    snprintf(text, sizeof text, "%03u", v);
    bpm = 0;
    assert(tempo_entry_press(&e, pad(text[0] - '0'), &bpm) == TEMPO_ENTRY_TYPED);
    assert(strcmp(e.text, (char[]){text[0], 0}) == 0);
    assert(tempo_entry_press(&e, pad(text[1] - '0'), &bpm) == TEMPO_ENTRY_TYPED);
    assert(strncmp(e.text, text, 2) == 0 && e.text[2] == 0);
    TempoEntryResult r = tempo_entry_press(&e, pad(text[2] - '0'), &bpm);
    if (v >= 30 && v <= 300) {
      assert(r == TEMPO_ENTRY_COMMIT && bpm == v);
    } else {
      assert(r == TEMPO_ENTRY_INVALID && bpm == 0);
    }
    assert(e.digits == 0 && e.value == 0 && e.text[0] == 0);
    // A completed entry leaves nothing to discard on release.
    assert(tempo_entry_release(&e) == TEMPO_ENTRY_IGNORED);
  }

  // Releasing before the third digit never sets a tempo, even when the
  // partial value would be in range (e.g. "30" while typing 300).
  for (unsigned v = 0; v < 100; ++v) {
    char text[3];
    snprintf(text, sizeof text, "%u", v);
    bpm = 0;
    assert(type(&e, text, &bpm) == TEMPO_ENTRY_TYPED);
    assert(tempo_entry_release(&e) == TEMPO_ENTRY_CLEARED && bpm == 0);
    assert(e.digits == 0 && e.value == 0 && e.text[0] == 0);
  }
  // Two-digit tempos are typed with a leading zero: "095" is 95.
  assert(type(&e, "095", &bpm) == TEMPO_ENTRY_COMMIT && bpm == 95);
  // After a discarded entry, the next three digits start fresh.
  assert(type(&e, "30", &bpm) == TEMPO_ENTRY_TYPED);
  assert(tempo_entry_release(&e) == TEMPO_ENTRY_CLEARED);
  assert(type(&e, "128", &bpm) == TEMPO_ENTRY_COMMIT && bpm == 128);

  // Backspace preserves leading zeros and never undoes a committed tempo.
  assert(tempo_entry_press(&e, 14, &bpm) == TEMPO_ENTRY_IGNORED && bpm == 128);
  assert(type(&e, "04", &bpm) == TEMPO_ENTRY_TYPED);
  assert(tempo_entry_press(&e, 14, &bpm) == TEMPO_ENTRY_TYPED);
  assert(e.digits == 1 && e.value == 0 && strcmp(e.text, "0") == 0);
  assert(type(&e, "95", &bpm) == TEMPO_ENTRY_COMMIT && bpm == 95);
  assert(type(&e, "4", &bpm) == TEMPO_ENTRY_TYPED);
  assert(tempo_entry_press(&e, 14, &bpm) == TEMPO_ENTRY_CLEARED);
  assert(!e.digits && !e.value && !e.text[0] && bpm == 95);
  assert(type(&e, "13", &bpm) == TEMPO_ENTRY_TYPED);
  assert(tempo_entry_press(&e, 14, &bpm) == TEMPO_ENTRY_TYPED);
  assert(type(&e, "28", &bpm) == TEMPO_ENTRY_COMMIT && bpm == 128);

  // Pad 16 clears; pads 11-14 are ignored and do not change the entry.
  bpm = 0;
  assert(type(&e, "12", &bpm) == TEMPO_ENTRY_TYPED);
  for (uint8_t p = 10; p < 14; ++p)
    assert(tempo_entry_press(&e, p, &bpm) == TEMPO_ENTRY_IGNORED);
  assert(e.digits == 2 && e.value == 12 && strcmp(e.text, "12") == 0);
  assert(tempo_entry_press(&e, 15, &bpm) == TEMPO_ENTRY_CLEARED);
  assert(e.digits == 0 && tempo_entry_release(&e) == TEMPO_ENTRY_IGNORED);
  assert(type(&e, "128", &bpm) == TEMPO_ENTRY_COMMIT && bpm == 128);
  assert(bpm == 128);

  check_button_history();
  check_tap_tempo();
  puts("tempo: numeric entry, backspace, clear, range, tap timing and timeout passed");
}
