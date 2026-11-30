#ifndef LIB_BITCRUSH_H_
#define LIB_BITCRUSH_H_

void __not_in_flash_func(Bitcrush_process)(int16_t *values, uint16_t num_values, uint8_t sample_rate,
                      uint8_t bitrate) {
  sample_rate = linlin(sample_rate, 0, 255, 1, 8);
  bitrate = linlin(bitrate, 0, 255, 0, 12);
  // hold == i % sample_rate, tracked without a divide per sample.
  uint8_t hold = 0;
  for (int i = 0; i < num_values; i++) {
    const bool take = hold == 0;
    if (++hold == sample_rate) hold = 0;
    // reduce sample rate
    // TODO: make this a parameter
    if (take) {
      // reduce bit rate
      // TODO: make this a parameter
      // Same as (values[i] >> bitrate) << bitrate, without shifting a
      // negative value left.
      values[i] = (int16_t)(values[i] & ~((1 << bitrate) - 1));
    } else {
      values[i] = values[i - 1];
    }
  }
}

#endif