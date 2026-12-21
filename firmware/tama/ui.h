// Colours and small drawing helpers shared by every screen.
#pragma once
#include "gfx.h"

namespace col {
const uint16_t BLACK = 0x0000, WHITE = 0xFFFF, GREY = 0x8410, DARK = 0x2124, MID = 0x4208,
               HUD = 0x10A2, ACCENT = 0x05FF, ACCENT_DK = 0x0213, GOOD = 0x07E0, WARN = 0xFD20,
               BAD = 0xF800, CREAM = 0xFF9A, GOLD = 0xFEA0, GOLD_DK = 0xC460;
}

// A pixel font: ASCII 32..126, each glyph `rows` tall and widths[i] wide (its advance), 1 bit a
// pixel, row by row from bits + offsets[i]. `base`: rows above the baseline; `cap`: how tall
// the capitals are.
struct UiFont { uint8_t rows, base, cap; const uint8_t *widths; const uint16_t *offsets; const uint8_t *bits; };
// Text of size 1 uses `small` at smallScale; size 2 uses `big` at bigScale (3 and 4 grow from
// it). Null: the classic 5x7 font. By default: m6x11 small, Pixel Operator 8 Bold doubled big.
// Text drawn at (x, y) centres its capitals on where the classic font's (7 * size tall) were.
void uiSetFonts(const UiFont *small, int smallScale, const UiFont *big, int bigScale);
int textCapH(int size);                                    // how tall capitals of this size are
// Text centred on (cx, cy), both ways: for a letter in a button, a number in a badge.
void textMid(Canvas &g, int cx, int cy, int size, uint16_t c, const char *s);
int textW(const char *s, int size);                       // width in pixels
void textAt(Canvas &g, int x, int y, int size, uint16_t c, const char *s);
void textCentre(Canvas &g, int y, int size, uint16_t c, const char *s);
// Text with a 1-pixel outline all round, to read on a patterned wall
void textOutlined(Canvas &g, int x, int y, int size, uint16_t c, uint16_t outline, const char *s);
void textCentreOutlined(Canvas &g, int y, int size, uint16_t c, uint16_t outline, const char *s);
void textRight(Canvas &g, int xRight, int y, int size, uint16_t c, const char *s);
// Text that must stay inside w pixels from x (decision 132: no text is ever cut off for good).
// If it fits it is drawn as is (aligned). If not: `live` (the selected thing) slides it sideways
// to show the rest, pausing at each end; otherwise it is cut with "..". outline: -1 for none.
enum TextAlign : uint8_t { TA_LEFT, TA_CENTRE, TA_RIGHT };
void textBox(Canvas &g, int x, int y, int w, int size, uint16_t c, const char *s, bool live,
             TextAlign align = TA_LEFT, int outline = -1);
// s cut with ".." to fit maxW at size, into out (for text drawn some other way).
void textShorten(char *out, int cap, const char *s, int maxW, int size);
// How far (px) to shift a sliding text overflow px too long, drawn at x, y (for text drawn some other way).
int textSlide(const char *s, int x, int y, int overflow);
bool textSliding(uint32_t now);
// The emulator's check (decision 132): text drawn in a frame that runs off the screen or over other text
// is reported once, with the screen's name.
void textCheckBegin();
void textCheckEnd(const char *screen);   // sliding text was drawn lately: redraw for the next step
void drawTitle(Canvas &g, const char *title);             // bar under the HUD
void drawHint(Canvas &g, const char *line1, const char *line2 = nullptr);  // bottom of screen
// The bottom bar as button pictures and what they do. Keys: "turn", "click", "hold" (the knob held), "A", "B".
void drawKeys(Canvas &g, const char *k1, const char *l1, const char *k2 = nullptr, const char *l2 = nullptr,
              const char *k3 = nullptr, const char *l3 = nullptr, const char *k4 = nullptr, const char *l4 = nullptr);
void drawHud(Canvas &g);
bool hudAnimating(uint32_t t);   // a coin change is floating under the counter
#define HUD_GAIN_MS 1500
void drawCoin(Canvas &g, int cx, int cy, int r);
void drawHabitIcon(Canvas &g, uint8_t habit, int cx, int cy, int r);  // placeholder art

// A list of rows with one selected; used by Settings and later menus.
// Returns the y of the first row.
const int ROW_H = 28;
void drawRow(Canvas &g, int y, bool selected, bool editing, const char *label, const char *value);

const int TITLE_H = 26;
const int BODY_Y = 20 + TITLE_H;   // first free line below HUD and title
const int HINT_Y = 296;            // the hint area runs from here to the bottom
const int CORNER = 10;             // the glass has rounded corners: keep text this far in at the top and bottom
