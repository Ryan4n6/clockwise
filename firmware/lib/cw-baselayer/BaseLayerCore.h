#pragma once
#include <stdint.h>
#include <string.h>

// The base layer's arithmetic, kept free of any Arduino header so it can be
// unit-tested on the host with `pio test -e native` (the same split as
// cw-textscroll). The clockface owns the pixels; this file owns the order they
// are shown in and what a see-through sprite pixel becomes.
//
// WHAT THE BASE LAYER IS: a 64 x 64 RGB565 copy (8 KB) of everything on the
// panel EXCEPT sprites. The HUB75 driver cannot be read back, so without it the
// clockface cannot know what was under a sprite, and the only way to change the
// picture was to clear the panel and start again: a blink at every document.

#define BASE_W 64
#define BASE_H 64
#define BASE_PIXELS (BASE_W * BASE_H)

// How a new FACE arrives. A change of content on the face already showing is
// always a cut: with nothing cleared first, a cut is not a blink any more, the
// pixels that differ simply change.
enum Transition {
  TRANSITION_CUT      = 0,   // every pixel at once
  TRANSITION_WIPE     = 1,   // a column at a time, left to right
  TRANSITION_DISSOLVE = 2,   // pixels in a scattered order
};

// Anything unrecognised is a cut. A typo in a document should produce a boring
// panel, never a moving one (the rule `scroll` already follows).
inline uint8_t transitionFromName(const char *name)
{
  if (name == nullptr) return TRANSITION_CUT;
  if (strcmp(name, "wipe") == 0) return TRANSITION_WIPE;
  if (strcmp(name, "dissolve") == 0) return TRANSITION_DISSOLVE;
  return TRANSITION_CUT;
}

// The wipe: 64 columns, this long each. 5 ms is a third of a second across the
// panel: long enough to read as a page turning, short enough that the clock
// (which does not tick during it) is never seen to skip.
#define WIPE_COLUMN_MS 5

// The dissolve: all 4096 pixels in DISSOLVE_STEPS equal handfuls, this long
// apart. 16 x 18 ms is about 0.3 s, the same as the wipe.
#define DISSOLVE_STEPS 16
#define DISSOLVE_STEP_MS 18
#define DISSOLVE_PER_STEP (BASE_PIXELS / DISSOLVE_STEPS)

// The scattered order: a 12 bit Galois LFSR, taps 12, 11, 10, 4 (mask 0xE08),
// which walks every value from 1 to 4095 exactly once before repeating. Pixel
// 0 is never produced, so the caller shows it by hand first. Why an LFSR and
// not a table: the order costs two bytes of state where a shuffled table costs
// 8 KB, the size of the layer itself.
#define DISSOLVE_SEED 1
inline uint16_t dissolveNext(uint16_t s)
{
  const uint16_t lsb = s & 1u;
  s >>= 1;
  if (lsb) s ^= 0xE08u;
  return s;
}

// One line of a sprite, composed for the panel. `src` is the decoded PNG line,
// `mask` its alpha, one bit a pixel, most significant bit first (nullptr means
// every pixel is opaque), `baseRow` the base layer's 64 pixels on that row.
// `out[i]` is what goes on the panel at column x + i: the sprite's pixel where
// it is opaque, and the base layer's where it is see-through, which is also
// what rubs out the last frame of a sprite whose shape changed.
//
// Returns how many pixels of `out` are valid. Columns off the panel are not
// written: the caller draws out[i] only for 0 <= x + i < BASE_W.
inline uint8_t compositeSpriteLine(const uint16_t *src, const uint8_t *mask,
                                   const uint16_t *baseRow, int16_t x, uint8_t w,
                                   uint16_t *out)
{
  if (src == nullptr || out == nullptr) return 0;
  for (uint8_t i = 0; i < w; i++)
  {
    const bool opaque = (mask == nullptr) || ((mask[i >> 3] >> (7 - (i & 7))) & 1u);
    const int16_t col = x + i;
    if (opaque || baseRow == nullptr || col < 0 || col >= BASE_W) out[i] = src[i];
    else out[i] = baseRow[col];
  }
  return w;
}

// The part of a rectangle that is on the panel. False when none of it is.
inline bool clipToBase(int16_t &x, int16_t &y, int16_t &w, int16_t &h)
{
  if (w <= 0 || h <= 0) return false;
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x >= BASE_W || y >= BASE_H) return false;
  if (x + w > BASE_W) w = BASE_W - x;
  if (y + h > BASE_H) h = BASE_H - y;
  return w > 0 && h > 0;
}
