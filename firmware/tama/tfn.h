// The e-reader's fonts (docs/ereader.md §5): .tfn bitmap fonts made by tools/fontgen, 4-bit
// antialiased, loaded whole into PSRAM from /books/fonts/ on the card. Text is UTF-8 in the
// device's character set; a character the font lacks is drawn as '?'.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "gfx.h"

struct TfnGlyph {
  uint16_t cp, adv16;   // advance in 1/16 px
  uint8_t w, h;
  int8_t x, y;          // the bitmap's top-left from the pen and the baseline (up is negative)
  const uint8_t *bits;  // 4 bits a pixel, high nibble first, each row whole bytes (nullptr: blank)
};

struct Tfn {
  uint8_t *data = nullptr;
  size_t size = 0;
  uint8_t px = 0, style = 0;          // style 0 regular, 1 italic, 2 bold, 3 bold italic
  int16_t ascent = 0, descent = 0;    // px, both positive
  uint16_t line = 0;                  // ascent + descent
  bool load(const char *path);        // false if missing or not a .tfn
  void unload();
  bool ok() const { return data != nullptr; }
  bool glyph(uint32_t cp, TfnGlyph &g) const;   // '?' if the font lacks cp; false only with no font
  int kern16(uint32_t left, uint32_t right) const;
  int width16(const char *s, int n) const;      // a run of UTF-8 (no style codes), 1/16 px
  ~Tfn() { unload(); }

 private:
  uint16_t nGlyphs = 0, nKerns = 0;
  const uint8_t *glyphs = nullptr, *kerns = nullptr, *bitmaps = nullptr;
  bool find(uint32_t cp, TfnGlyph &g) const;
};

enum : uint8_t { TFN_R, TFN_I, TFN_B, TFN_BI };

// A face at one size, all four styles. face: "literata", "atkinson", or a custom set's name
// (/books/fonts/custom/<name>/). A missing style falls back to regular.
struct TfnSet {
  Tfn f[4];
  char face[24] = "";
  uint8_t px = 0;
  bool load(const char *face, int px);
  void unload();
  bool ok() const { return f[TFN_R].ok(); }
  const Tfn &style(int s) const { return f[s & 3].ok() ? f[s & 3] : f[TFN_R]; }
};

// The next character of UTF-8 text (bad bytes come back as '?'); p moves past it.
uint32_t utf8Next(const char *&p, const char *end);

// Draws one glyph with its baseline at y, blending its edges into what's already on the canvas.
void tfnDrawGlyph(Canvas &g, const TfnGlyph &gl, int x, int y, uint16_t color);
// Draws a run of UTF-8 starting at pen position x16 (1/16 px); returns the pen after it.
int tfnDraw(Canvas &g, const Tfn &f, int x16, int y, const char *s, int n, uint16_t color);
uint16_t rgb565Mix(uint16_t a, uint16_t b, int t);   // t 0..15: 0 = a, 15 = b
