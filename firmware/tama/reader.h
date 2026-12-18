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

struct ReaderLayout {
  uint8_t margin = 10;        // side margins, px
  uint8_t spacing10 = 13;     // line spacing x 10 (10..18)
  bool indent = true;         // first lines of paragraphs set in by about an em
  bool paraSpace = false;     // a gap between paragraphs
};

// The reader's settings (docs/ereader.md §5, §11). Settings > Books and the reader menu change
// them; for now they're the defaults.
struct ReaderPrefs {
  char face[24] = "literata";
  uint8_t size = 18;
  uint8_t theme = THEME_DAY;
  bool sideways = true;       // wide pictures turned sideways when that's bigger
  ReaderLayout layout;
};
extern ReaderPrefs readerPrefs;

bool readerOpen(const char *id);          // opens /books/lib/<id>.tbk at its saved page
uint32_t readerSavedPos(const char *id);  // where it was left (0 if never opened)
struct Page;
const Page &readerPage();                 // the page on screen (tests)
