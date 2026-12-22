// The look of the book screens (decision 135): the night library behind, a neon sign, cream cards, chunky
// rows with an icon each, covers in frames. Everything but the reading page itself uses these.
// With a dark reading theme (Night, Low light) the cards and the backdrop go dark too.
#pragma once
#include <stdint.h>
#include "gfx.h"
#include "hal.h"
#include "ui.h"

struct BookSkin {
  uint16_t ink, panel, card, sel, text, selText, dim, sign, signHi, accent, track, shelf, shelfHi;
  uint8_t light;   // the backdrop's and covers' brightness, of 16
};
const BookSkin &bookSkin();

enum BookIcon : int8_t {
  BI_DICT, BI_PEN, BI_RIBBON, BI_RULER, BI_MARKS, BI_CHAPTERS, BI_PERCENT, BI_FONT, BI_SIZE, BI_LAYOUT, BI_COLOURS,
  BI_PICTURE, BI_FOCUS, BI_INFO, BI_CLOSE, BI_SEARCH, BI_REFRESH, BI_CLOCK, BI_PLUS, BI_CHECK, BI_COUNT, BI_NONE = -1
};
uint16_t bkIconColour(int icon);

// Text in the device's pixel font. Accents are folded (the font has none). w: it slides (live) or shortens to fit.
void bkText(Canvas &g, int x, int y, int w, uint16_t c, const char *s, bool live = false, TextAlign a = TA_LEFT);
int bkTextW(const char *s);
int bkLines(Canvas &g, int x, int y, int w, uint16_t c, const char *s, int maxLines, bool live = false,
            TextAlign a = TA_LEFT);   // 14 px a line; the lines used
int bkCountLines(int w, const char *s, int maxLines);

void bkBack(Canvas &g, int light = 16);                       // the backdrop, `light` sixteenths as bright
void bkSign(Canvas &g, int y, const char *s, int size = 2, int cx = SCREEN_W / 2);   // the neon sign (26 px tall; 20 at size 1)
void bkCard(Canvas &g, int x, int y, int w, int h, uint16_t fill);
void bkPill(Canvas &g, int x, int y, int w, const char *s, uint16_t fill, uint16_t c);   // 18 px tall
void bkShelf(Canvas &g, int y);
// A cover (px: pw x ph, or null for a plain one with the title) at scale2 halves, framed in gold when on
void bkCover(Canvas &g, const uint16_t *px, int pw, int ph, int x, int y, int scale2, bool on, const char *id,
             const char *title);
void bkTile(Canvas &g, int x, int y, int w, int h, bool on, int icon);   // a cover-shaped button (Borrow, Refresh)
void bkBar(Canvas &g, int x, int y, int w, int pct);
void bkButton(Canvas &g, int x, int y, int w, int h, const char *s);
void bkIconAt(Canvas &g, int x, int y, int icon, uint16_t c);   // 11 x 11
void bkChip(Canvas &g, int x, int y, uint16_t fill, int icon, const char *s = nullptr, uint16_t c = 0xFFFF);   // 19 x 19

// A panel at the bottom with a sign on its top edge and rows of BK_ROW px; returns the first row's y
const int BK_ROW = 25, BK_ROWS = 6;
int bkPanel(Canvas &g, const char *title, int bodyH);
struct BkRow {
  int icon = BI_NONE;              // or
  const char *chip = nullptr;      // a few letters in the chip
  uint16_t chipFill = 0, chipText = 0xFFFF;
  bool hasChip = false, check = false;
};
void bkRow(Canvas &g, int y, bool on, const char *label, const char *value, const BkRow &r);
void bkScroll(Canvas &g, int x, int y, int h, int top, int rows, int count);
void bkAsk(Canvas &g, const char *question, const char *yes, const char *no);   // "are you sure" and its keys
void bkToast(Canvas &g, int y, const char *msg);              // up to two lines ('\n')
