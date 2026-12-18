// The e-reader (docs/ereader.md): themes, settings, and opening a book.
#pragma once
#include <stdint.h>

// A colour theme's six colours (RGB565), docs/ereader.md §5.
struct ReaderTheme {
  const char *name;
  uint16_t text, bg, highlight, ruler, cursor, pictureBg;
};
enum : uint8_t { THEME_DAY, THEME_SEPIA, THEME_NIGHT, THEME_LOW, THEME_PRESETS, THEME_CUSTOM = THEME_PRESETS };
extern const ReaderTheme READER_THEMES[THEME_PRESETS];

#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

struct ReaderLayout {
  uint8_t margin = 10;        // side margins, px (0..24)
  uint8_t spacing10 = 13;     // line spacing x 10 (10..18)
  bool indent = true;         // first lines of paragraphs set in by about an em
  bool paraSpace = false;     // a gap between paragraphs
};

enum : uint8_t { RULER_LINES, RULER_SENTENCES };

// The reader's settings (docs/ereader.md §5, §11): for every book. Saved in NVS ("rdprefs").
struct ReaderPrefs {
  uint8_t version = 1;
  char face[24] = "literata";
  uint8_t size = 18;
  uint8_t theme = THEME_DAY;  // THEME_CUSTOM: the colours below
  uint8_t ruler = RULER_LINES;
  bool sideways = true;       // wide pictures turned sideways when that's bigger
  bool customSet = false;
  ReaderLayout layout;
  uint16_t custom[6] = {0};   // text, bg, highlight, ruler, cursor, picture bg
};
extern ReaderPrefs readerPrefs;
void readerPrefsLoad();
void readerPrefsSave();
const ReaderTheme &readerTheme();   // the theme in use (a preset, or the custom colours)

bool readerOpen(const char *id);          // opens /books/lib/<id>.tbk at its saved page
uint32_t readerSavedPos(const char *id);  // where it was left (0 if never opened)
struct Page;
const Page &readerPage();                 // the page on screen (tests)
int readerRuler();                        // the ruler's line or sentence on it, -1 for none (tests)
const char *readerMode();                 // "read", "menu", "list", ... (tests)
