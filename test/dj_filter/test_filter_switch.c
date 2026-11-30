// Filter type changes step through each type's open end, never through the
// opposite end of the new type.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define __not_in_flash_func(name) name
#include "crossfade4_441.h"
#include "resonantfilter.h"

enum { LP = 0, HP = 1 };
static const unsigned MAX = resonantfilter_fc_max;

static void settle(ResonantFilter *rf, uint8_t type, uint8_t fc) {
  memset(rf, 0, sizeof *rf);
  rf->filter_type = type;
  rf->fc = fc;
  rf->passthrough = fc >= MAX;
  ResonantFilter_reset(rf);
}

// Steps until idle; checks every block against the allowed path.
static unsigned run(ResonantFilter *rf, uint8_t from_type, uint8_t from_fc,
                    uint8_t to_type, uint8_t to_fc) {
  settle(rf, from_type, from_fc);
  ResonantFilter_setFilterType(rf, to_type);
  ResonantFilter_setFc(rf, to_fc);
  bool switched = from_type == to_type;
  unsigned previous = rf->fc, blocks = 0;
  while (rf->do_setFilterType || rf->do_setFc) {
    ResonantFilter_apply_pending(rf);
    assert(++blocks < 4 * MAX);
    assert(rf->fc <= MAX);
    assert(rf->passthrough == (rf->fc >= MAX));
    if (!switched && rf->filter_type == to_type) {
      switched = true;
      // the new type starts at its own open end
      assert(to_type == LP ? rf->fc == MAX : rf->fc == 0);
    } else if (!switched) {
      // the old type only opens: LP toward MAX, HP toward 0
      assert(from_type == LP ? rf->fc == previous + 1 : rf->fc + 1u == previous);
    } else {
      // then one step at a time toward the target
      assert(abs((int)rf->fc - (int)previous) <= 1);
    }
    previous = rf->fc;
  }
  assert(rf->filter_type == to_type && rf->fc == (to_fc > MAX ? MAX : to_fc));
  return blocks;
}

int main(void) {
  ResonantFilter rf;
  // low-pass to high-pass: open, switch at passthrough, then rise from 0
  assert(run(&rf, LP, 40, HP, 60) == (MAX - 40) + 1 + 60 + 1);  // + 1 idle block to clear the request
  // high-pass to low-pass: thin to 0, switch to open, then close
  assert(run(&rf, HP, 60, LP, 30) == 60 + 1 + (MAX - 30) + 1);
  // from fully open in either direction
  assert(run(&rf, LP, MAX, HP, 10) == 1 + 10 + 1);
  run(&rf, HP, 0, LP, MAX);
  run(&rf, HP, 5, LP, MAX);
  // same type: plain stepping
  run(&rf, LP, 10, LP, MAX);
  run(&rf, HP, 80, HP, 3);

  // A switch requested and withdrawn before it happens is cancelled.
  settle(&rf, LP, 40);
  ResonantFilter_setFilterType(&rf, HP);
  ResonantFilter_apply_pending(&rf);
  ResonantFilter_setFilterType(&rf, LP);
  ResonantFilter_setFc(&rf, 20);
  for (unsigned i = 0; i < 4 * MAX; ++i) ResonantFilter_apply_pending(&rf);
  assert(rf.filter_type == LP && rf.fc == 20);
  puts("Filter type switching: open-end handover and cancellation passed");
}
