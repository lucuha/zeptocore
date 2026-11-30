// Numeric tempo entry: digits, commit on the third digit or on release,
// clear, ignored pads and range checks.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tempo_entry.h"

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
    // A completed entry leaves nothing to commit on release.
    assert(tempo_entry_release(&e, &bpm) == TEMPO_ENTRY_IGNORED);
  }

  // Release commits one- and two-digit entries only when in range.
  for (unsigned v = 0; v < 100; ++v) {
    char text[3];
    snprintf(text, sizeof text, "%u", v);
    bpm = 0;
    assert(type(&e, text, &bpm) == TEMPO_ENTRY_TYPED);
    TempoEntryResult r = tempo_entry_release(&e, &bpm);
    if (v >= 30) assert(r == TEMPO_ENTRY_COMMIT && bpm == v);
    else assert(r == TEMPO_ENTRY_INVALID && bpm == 0);
    assert(e.digits == 0);
  }
  // Leading zeros: "095" is 95.
  assert(type(&e, "095", &bpm) == TEMPO_ENTRY_COMMIT && bpm == 95);

  // Pad 16 clears; pads 11-15 are ignored and do not change the entry.
  bpm = 0;
  assert(type(&e, "12", &bpm) == TEMPO_ENTRY_TYPED);
  for (uint8_t p = 10; p < 15; ++p)
    assert(tempo_entry_press(&e, p, &bpm) == TEMPO_ENTRY_IGNORED);
  assert(e.digits == 2 && e.value == 12 && strcmp(e.text, "12") == 0);
  assert(tempo_entry_press(&e, 15, &bpm) == TEMPO_ENTRY_CLEARED);
  assert(e.digits == 0 && tempo_entry_release(&e, &bpm) == TEMPO_ENTRY_IGNORED);
  assert(type(&e, "128", &bpm) == TEMPO_ENTRY_COMMIT && bpm == 128);
  assert(bpm == 128);

  puts("tempo entry: 3-digit commit, release commit, clear, ignored pads and range passed");
}
