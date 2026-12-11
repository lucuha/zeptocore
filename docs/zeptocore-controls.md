# Zeptocore knob controls

These are the mappings in the current firmware source. Knobs **1, 2, 3** are
labelled **X, Y, Z**, respectively. Hold the modifier button while turning a knob.

| Combination | Function | Behavior |
| --- | --- | --- |
| **A + 1 (X)** | Output volume | Turn up to increase volume. |
| **A + 2 (Y)** | Low-pass filter cutoff | Turn up to open the filter. |
| **A + 3 (Z)** | Realtime time stretching | About 1×–16×, with finer adjustment at the low end; bypassed below roughly 1.1×. |
| **B + 1 (X)** | Random slice sequence | Low end disables it; middle range selects sequence length; upper end regenerates an 8-step sequence and enables phrase-end retriggering. |
| **B + 2 (Y)** | Pitch / playback rate | Lower to higher, with a neutral zone around the center. |
| **B + 3 (Z)** | Tempo | Approximately half to 1½ times the source BPM, limited to 30–300 BPM. |

Time Stretch now uses live grains from the selected normal-speed audio. The
triggered effect applies 8× stretch; when the continuous control is also active,
the larger amount wins, up to 16×. Clearing the effect restores the continuous
setting without changing files or restarting playback. Old companion WAVs are
unused and can remain on the card.

The A/B remap moves volume from A+3 to A+1, filter from B+2 to A+2,
realtime stretch from B+3 to A+3, playback rate from A+2 to B+2, and tempo
from A+1 to B+3. B+1 is unchanged. The remap applies with or without the
optional visualizer firmware flag.

C/D combinations, unmodified knob behavior, and Mash-mode held-effect parameter
editing are unchanged.

## Filter mode

The filter on A+2 (also MIDI CC 19 and the arcade-box filter knob) can sweep
in three ways. Choose one by putting a text file named `dj_filter` in the
card's `settings` folder containing one word followed by a newline:

| `settings/dj_filter` | Knob fully left | Knob center | Knob fully right |
| --- | --- | --- | --- |
| `lowpass` | Low-pass closed | Low-pass half open | No filter |
| `highpass` | No filter | High-pass half way | High-pass strongest |
| `both` | Low-pass closed | No filter | High-pass strongest |

With `both`, about a quarter of the knob travel around the center is
unfiltered, so the knob can rest at noon without colouring the sound. When the
knob crosses between low-pass and high-pass, the filter first opens fully and
then starts the other type gently, so there is no muffled or thin burst.

The Mash-mode filter effect is always a low-pass sweep. When it ends, the
filter returns to the knob's setting; turning the filter knob while the effect
is held hands the filter straight back to the knob. Random retrigger filter
dips only happen while the filter is on its low-pass side.

The file is read at power-on. A root-level `dj_filter` file is also accepted;
`settings/dj_filter` takes precedence. Words are lowercase, with optional
trailing spaces or line endings. A missing or invalid file uses the firmware's
built-in mode: `lowpass` for the standard build (`DJ_FILTER=0`), `both` for
custom `DJ_FILTER=1` builds.

In custom `DJ_FILTER=1` builds, the arcade-box filter knob now uses the same
`both` curve as A+2 instead of its earlier separate curve.

## Typing a tempo

Hold **A**, then also hold **B**, and type the tempo on the pads:

| Pad | Meaning |
| --- | --- |
| 1–9 | Digits 1–9 |
| 10 | Digit 0 |
| 15 | Delete the last digit before committing |
| 16 | Clear the digits typed so far |

For example, if you start with 1, 3 but want 128, press pad 15, then 2, 8.
Deleting the only digit shows the existing tempo. Pad 15 does not undo an
already committed tempo.

A tempo is always three digits, and it is set the moment the third digit is
pressed (for example 1, 2, 8 → 128 BPM). Start tempos below 100 with 0 (for
example 0, 9, 5 → 95 BPM). Releasing A or B before the third digit discards the
entry. The LEDs show the digits as you type. Values outside 30–300 BPM are
discarded, and the current tempo is shown instead. This replaces the former
A+B+pad tempo presets (60–210 BPM in steps of 10). Pressing B while holding A
still taps tempo and selects jump mode, but typing a digit restores the pad
mode that was active before, so entering a tempo does not leave FX or bass mode.

For tap tempo, hold **A** and tap **B** at least three times. The first tap
starts timing; a pause longer than one second starts a fresh series.

## MIDI and feedback

The outgoing MIDI CC moves with the function. CC numbers, incoming CC behavior,
parameter ranges, and LED feedback patterns are unchanged:

| Combination | MIDI CC | Function |
| --- | --- | --- |
| A+1 | 7 | Volume |
| A+2 | 19 | Filter |
| A+3 | 20 | Realtime stretch |
| B+1 | 18 | Random sequence |
| B+2 | 16 | Pitch / playback rate |
| B+3 | 15 | Tempo |

Implementation: [`lib/zeptocore.h`](../lib/zeptocore.h).
Build with `make zeptocore`, or build without flashing with
`make zeptocore ZEPTOCORE_VISUALIZER=ON` for visualizer telemetry.
Older installed firmware retains its old mappings until updated.
