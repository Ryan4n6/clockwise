#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <BaseLayerCore.h>

// The base layer (clockwise#21): an 8 KB copy of what the clockface has drawn,
// standing between the clockface and the panel.
//
// WHY IT EXISTS. The HUB75 driver is write only: once a pixel is on the panel
// nothing can read it back. So the clockface could not know what was under a
// sprite (a sprite was an opaque box that erased in bgColor), and the only way
// to show a new document was to clear the panel and draw again, a blink at
// every one. With a copy:
//
//   - a new document is drawn into the copy OFF SCREEN (setLive(false)), then
//     shown without a clear: pixels that did not change are written with the
//     value they already have, which the eye cannot see;
//   - the order they are shown in is the transition (show());
//   - a sprite puts the copy back wherever it is see-through or has moved on
//     (restore(), and compositeSpriteLine() in PNGRender.h).
//
// It is an Adafruit_GFX, so it is handed to Locator in the panel's place and
// every existing draw call (text, rects, bitmaps, the status screens) goes
// through it unchanged. Sprites are the one thing that is NOT drawn into it:
// they go straight to the panel, which is what makes it the layer UNDER them.
//
// If the 8 KB is not there (ok() false), nobody installs it and the clockface
// behaves exactly as it did before.
class BaseLayer : public Adafruit_GFX
{
public:
  explicit BaseLayer(Adafruit_GFX *panel) : Adafruit_GFX(BASE_W, BASE_H), _panel(panel)
  {
    _buf = (uint16_t *)malloc(BASE_PIXELS * sizeof(uint16_t));
    if (_buf) memset(_buf, 0, BASE_PIXELS * sizeof(uint16_t));
  }
  ~BaseLayer() { free(_buf); }

  bool ok() const { return _buf != nullptr && _panel != nullptr; }
  Adafruit_GFX *panel() const { return _panel; }

  // Live: a draw goes to the copy and the panel. Not live: to the copy only,
  // and the panel keeps showing the last document until show().
  void setLive(bool live) { _live = live; }
  bool live() const { return _live; }

  // The copy's 64 pixels on row y, or nullptr off the panel.
  const uint16_t *row(int16_t y) const
  {
    return (_buf && y >= 0 && y < BASE_H) ? &_buf[y * BASE_W] : nullptr;
  }

  void drawPixel(int16_t x, int16_t y, uint16_t color) override
  {
    if (x < 0 || y < 0 || x >= BASE_W || y >= BASE_H) return;
    _buf[y * BASE_W + x] = color;
    if (_live) _panel->drawPixel(x, y, color);
  }

  // The one bulk shape worth its own path: a clear is 4096 pixels, and the
  // panel driver fills a rectangle far faster than 4096 virtual calls.
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override
  {
    if (!clipToBase(x, y, w, h)) return;
    for (int16_t yy = y; yy < y + h; yy++)
    {
      uint16_t *p = &_buf[yy * BASE_W + x];
      for (int16_t i = 0; i < w; i++) p[i] = color;
    }
    if (_live) _panel->fillRect(x, y, w, h, color);
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override { fillRect(x, y, 1, h, color); }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override { fillRect(x, y, w, 1, color); }

  // Put the copy back on the panel over a rectangle: how a sprite that moved
  // is rubbed out without knowing what it was standing on.
  void restore(int16_t x, int16_t y, int16_t w, int16_t h)
  {
    if (!clipToBase(x, y, w, h)) return;
    for (int16_t yy = y; yy < y + h; yy++)
      for (int16_t xx = x; xx < x + w; xx++)
        _panel->drawPixel(xx, yy, _buf[yy * BASE_W + xx]);
  }

  // Show the copy on the panel, in the order the transition names. Blocks for
  // about a third of a second on a wipe or a dissolve; delay() yields, so WiFi
  // keeps running, and the clock does not tick during it (it is redrawn from
  // the time on the next pass of the loop).
  void show(uint8_t transition)
  {
    switch (transition)
    {
    case TRANSITION_WIPE:
      for (int16_t x = 0; x < BASE_W; x++)
      {
        for (int16_t y = 0; y < BASE_H; y++) _panel->drawPixel(x, y, _buf[y * BASE_W + x]);
        delay(WIPE_COLUMN_MS);
      }
      break;

    case TRANSITION_DISSOLVE:
    {
      _panel->drawPixel(0, 0, _buf[0]);   // the one pixel the LFSR never names
      uint16_t s = DISSOLVE_SEED;
      for (uint16_t i = 1; i < BASE_PIXELS; i++)
      {
        _panel->drawPixel(s % BASE_W, s / BASE_W, _buf[s]);
        s = dissolveNext(s);
        if (i % DISSOLVE_PER_STEP == 0) delay(DISSOLVE_STEP_MS);
      }
      break;
    }

    default:
      restore(0, 0, BASE_W, BASE_H);
      break;
    }
  }

private:
  Adafruit_GFX *_panel;
  uint16_t *_buf = nullptr;
  bool _live = true;
};
