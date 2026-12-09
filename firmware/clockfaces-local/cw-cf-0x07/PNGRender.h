#pragma once

#include <Locator.h>
#include "mbedtls/base64.h"
#include <PNGdec.h>
#include "BaseLayer.h"

#define IMAGE_BUFFER_SIZE 1024
// One decoded line. The panel is 64 wide and so is this; a wider PNG is
// refused in PNGDraw rather than written past the end of it.
#define PNG_LINE_PIXELS 64

static PNG png;
static unsigned char decodedArray[IMAGE_BUFFER_SIZE];
static size_t decodedArrayLength;

typedef struct png_position
{
  uint8_t xoff, yoff;
  // clockwise#21. `sprite` true: this is a frame of a moving sprite, drawn on
  // the PANEL and never into the base layer, with the base layer showing
  // through wherever the PNG is see-through. False: an image of the document's
  // setup list, drawn like everything else (through the base layer when there
  // is one), where a see-through pixel is simply not drawn.
  BaseLayer *base;
  bool sprite;
} PNG_POSITION;


static void PNGDraw(PNGDRAW *pDraw)
{
  uint16_t usPixels[PNG_LINE_PIXELS];
  if (pDraw->iWidth > PNG_LINE_PIXELS) return;

  PNG_POSITION *pPos = (PNG_POSITION *)pDraw->pUser;
  const int16_t y = pPos->yoff + pDraw->y;

  png.getLineAsRGB565(pDraw, usPixels, PNG_RGB565_LITTLE_ENDIAN, 0xffffffff);

  // Alpha only where the file says it has some (a tRNS chunk, for the palette
  // PNGs the worker writes). Every PNG made before clockwise#21 has none and
  // takes the paths it always took.
  const bool alpha = png.hasAlpha() != 0;
  uint8_t mask[(PNG_LINE_PIXELS + 7) / 8];
  if (alpha) png.getAlphaMask(pDraw, mask, 128);

  if (pPos->sprite)
  {
    BaseLayer *base = (pPos->base && pPos->base->ok()) ? pPos->base : nullptr;
    // With no base layer a see-through pixel is the PNG's own colour there
    // (black), which is the opaque box a sprite always was.
    Adafruit_GFX *panel = base ? base->panel() : Locator::getDisplay();
    uint16_t out[PNG_LINE_PIXELS];
    compositeSpriteLine(usPixels, alpha ? mask : nullptr, base ? base->row(y) : nullptr,
                        pPos->xoff, pDraw->iWidth, out);
    for (int16_t i = 0; i < pDraw->iWidth; i++) panel->drawPixel(pPos->xoff + i, y, out[i]);
    return;
  }

  if (!alpha)
  {
    Locator::getDisplay()->drawRGBBitmap(pPos->xoff, y, usPixels, pDraw->iWidth, 1);
    return;
  }
  for (int16_t i = 0; i < pDraw->iWidth; i++)
  {
    if ((mask[i >> 3] >> (7 - (i & 7))) & 1) Locator::getDisplay()->drawPixel(pPos->xoff + i, y, usPixels[i]);
  }
}


static bool openImage(const char *base64Image)
{
  // A missing image (a document naming a frame it does not carry) used to
  // reach strlen(nullptr) here.
  if (base64Image == nullptr) return false;

  mbedtls_base64_decode(decodedArray, IMAGE_BUFFER_SIZE, &decodedArrayLength, (const unsigned char *)base64Image, strlen(base64Image));

  int rc = png.openRAM(decodedArray, decodedArrayLength, PNGDraw); 
  
  return (rc == PNG_SUCCESS);
}


static void renderImage(const char *base64Image, const uint8_t x, const uint8_t y,
                        BaseLayer *base = nullptr, bool sprite = false)
{
  PNG_POSITION pos;
    
  if (openImage(base64Image)) 
  {
    pos.xoff = x;
    pos.yoff = y;
    pos.base = base;
    pos.sprite = sprite;
    int rc = png.decode((void *)&pos, 0);
    (void)rc;

    png.close();
  }
}


static void getImageDimensions(const char *base64Image, uint8_t &width, uint8_t &height)
{
  if (openImage(base64Image)) {
    width = png.getWidth();
    height = png.getHeight();

    png.close();
  }
}
