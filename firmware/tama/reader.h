// The e-reader (docs/ereader.md): themes now; the book, layout and screens arrive step by step.
#pragma once
#include <stdint.h>

// A colour theme's six colours (RGB565), docs/ereader.md §5.
struct ReaderTheme {
  const char *name;
  uint16_t text, bg, highlight, ruler, cursor, pictureBg;
};
enum : uint8_t { THEME_DAY, THEME_SEPIA, THEME_NIGHT, THEME_LOW, THEME_PRESETS };
extern const ReaderTheme READER_THEMES[THEME_PRESETS];

#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
