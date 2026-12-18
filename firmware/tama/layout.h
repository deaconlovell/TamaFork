// The e-reader's layout (docs/ereader.md §6): lays a book's text out into pages on the device,
// forward from a byte offset, in the current face, size and layout.
//
// Pages chain from the start of each chapter (a chapter always starts a new page), so "previous
// page" lays the chapter out from its start and keeps the page starts it finds (the chain). A
// position from anywhere (a bookmark, a different font size) is shown on the page that holds it.
#pragma once
#include <stdint.h>
#include <vector>
#include "book.h"
#include "gfx.h"
#include "hal.h"
#include "reader.h"
#include "tfn.h"

enum LineKind : uint8_t { LN_TEXT, LN_HEADING, LN_BREAK, LN_QUOTE };

struct PageLine {
  uint32_t start, end;        // its bytes (end: not including a trailing space or the newline)
  int16_t x, y;               // where it starts (px) and its baseline
  uint8_t style, kind;        // the style its first character is in (TFN_*), LineKind
};

struct Page {
  static const int MAX_LINES = 48;
  uint32_t start = 0, end = 0;   // end = the next page's start
  int picture = -1;              // a picture page: the picture's number
  int n = 0;
  PageLine line[MAX_LINES];
};

class Layout {
 public:
  static const int TOP = 8, FOOTER = 18;   // px kept free above the text and for the footer below

  void setup(Book *b, const TfnSet *f, const ReaderLayout &l);
  void reset();                              // the font or layout changed: forget the chains
  bool page(uint32_t start, Page &p);        // lays out the page starting at start
  uint32_t pageStart(uint32_t pos);          // the start of the page that holds pos
  uint32_t prevStart(uint32_t start);        // the page before the one starting at start
  void draw(Canvas &g, const Page &p, const ReaderTheme &t, int dy = 0);   // dy: moved up or down (scrolling)
  // Where a byte of a line is drawn: px from the left (pos from L.start to L.end)
  int xAt(const PageLine &L, uint32_t pos);
  // The band a line takes up, for the ruler and highlights: its top and height
  void band(const PageLine &L, int &top, int &h) const;
  // Tints [from, to) on the page's lines (the ruler in sentences, highlights)
  void tint(Canvas &g, const Page &p, uint32_t from, uint32_t to, uint16_t color);
  // The page's sentences (docs/ereader.md §6.2a): starts[0] = the page's start (a sentence begun on
  // the page before counts as the first), the last entry = the page's end. Returns how many sentences.
  int sentences(const Page &p, uint32_t *starts, int max);
  // The page's words (docs/ereader.md §6.4): runs of letters, digits, apostrophes and inner hyphens,
  // as [starts[i], ends[i]). Returns how many.
  int words(const Page &p, uint32_t *starts, uint32_t *ends, int max);
  int bottom() const { return SCREEN_H - FOOTER; }

 private:
  Book *book = nullptr;
  const TfnSet *fonts = nullptr;
  ReaderLayout cfg;
  int chainChapter = -1;
  std::vector<uint32_t> chain;   // page starts in chainChapter, in order
  uint32_t chainEnd = 0;         // the end of the last page laid out in it
  int em() const { return fonts->px; }
  int lineH(const Tfn &f) const { return (f.line * cfg.spacing10 + 5) / 10; }
  // One line from pos; returns its end and where the next line starts.
  struct LineOut { uint32_t end, next; int w16; uint8_t styleAfter; bool endsPara; };
  LineOut lineAt(uint32_t pos, uint32_t limit, int kind, uint8_t style, int width16);
  uint8_t styleAt(uint32_t paraStart, uint32_t pos);   // italic/bold in force at pos
};
