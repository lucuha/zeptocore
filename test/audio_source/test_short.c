// Include the actual short-read block executed before source effects.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define FR_OK 0
#define ZD_CALL(...) ((void)0)
typedef int FRESULT;
static int fil_current, result, errors;
static unsigned returned;
static void audio_media_io_failed(int r) { assert(r == result); ++errors; }
static FRESULT zd_f_read(int *f, void *out, unsigned size, unsigned *count, int kind) {
  (void)kind;
  assert(f == &fil_current && returned <= size);
  memset(out, 0x43, returned);
  *count = returned;
  return result;
}
#define ZD_READ 0
#define time_us_32() 0u
int main(void) {
  int16_t values[(SAMPLES_PER_BUFFER+1)*2];
  const uint32_t samples_to_read = SAMPLES_PER_BUFFER;
  const int head = 0, phases[] = {128};
  unsigned t0 = 0, t1, sd_card_total_time = 0, fil_bytes_read;
  uint32_t last_seeked;
  for (unsigned bytes = 2; bytes <= 4; bytes += 2) {
    unsigned values_to_read_minus_peek = samples_to_read * bytes;
    unsigned values_to_read = values_to_read_minus_peek + bytes;
    for (result = 0; result <= 1; ++result) {
      for (returned = 0; returned <= values_to_read; ++returned) {
        memset(values, 0x6d, sizeof values);
        errors = 0;
#include "read_source.h"
        unsigned complete = result ? 0 : returned - returned % bytes;
        assert(fil_bytes_read == complete && errors == result);
        for (unsigned i = 0; i < sizeof values; ++i)
          assert(((uint8_t *)values)[i] ==
                 (i < complete ? 0x43 : i < values_to_read ? 0 : 0x6d));
        assert(last_seeked == (complete == values_to_read ? 128u + complete : UINT32_MAX));
      }
    }
  }
  puts("normal source: EOF, incomplete frames, lookahead, read errors and bounds passed");
}
