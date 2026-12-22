#include "bookui.h"
#include <stdio.h>
#include <string.h>
#include "book_art_data.h"
#include "hal.h"
#include "music.h"
#include "reader.h"
#include "readerui.h"

static const BookSkin SKINS[3] = {
    {RGB565(40, 16, 64), RGB565(112, 60, 170), RGB565(255, 246, 226), RGB565(255, 208, 70), RGB565(40, 16, 64), RGB565(40, 16, 64),
     RGB565(122, 82, 142), RGB565(240, 80, 150), RGB565(255, 160, 205), RGB565(255, 90, 170), RGB565(82, 48, 110),
     RGB565(176, 60, 170), RGB565(250, 130, 230), 16},
    // Night: the same, dark
    {RGB565(14, 6, 24), RGB565(48, 26, 76), RGB565(34, 20, 52), RGB565(120, 78, 20), RGB565(214, 200, 220), RGB565(255, 240, 210),
     RGB565(150, 126, 168), RGB565(140, 40, 88), RGB565(190, 90, 136), RGB565(190, 60, 124), RGB565(14, 6, 24),
     RGB565(96, 34, 94), RGB565(150, 70, 140), 9},
    // Low light: warm and dim
    {RGB565(8, 5, 2), RGB565(34, 20, 8), RGB565(18, 11, 4), RGB565(72, 46, 12), RGB565(176, 122, 42), RGB565(214, 156, 70),
     RGB565(124, 84, 30), RGB565(84, 38, 16), RGB565(124, 66, 28), RGB565(150, 90, 24), RGB565(8, 5, 2),
     RGB565(60, 32, 14), RGB565(96, 56, 24), 5}};
const BookSkin &bookSkin() {
  const ReaderTheme &t = readerTheme();
  if (readerPrefs.theme == THEME_LOW) return SKINS[2];
  int light = (t.bg >> 11) + (t.bg >> 5 & 63) / 2 + (t.bg & 31);   // 0..93: a custom theme with a dark page counts as Night
  return SKINS[light < 36 ? 1 : 0];
}

// ---- icons: 11 x 11, one colour
static_assert(sizeof BOOK_ICONS / sizeof BOOK_ICONS[0] == BI_COUNT, "an icon each (tools/art/books/icons.txt)");
static const uint16_t ICON_COLOURS[BI_COUNT] = {
    RGB565(70, 170, 240), RGB565(250, 170, 40), RGB565(240, 80, 120), RGB565(90, 190, 110), RGB565(236, 100, 170),
    RGB565(110, 190, 80), RGB565(60, 180, 180), RGB565(160, 110, 240), RGB565(120, 130, 250), RGB565(70, 160, 210),
    RGB565(250, 130, 60), RGB565(60, 180, 150), RGB565(230, 80, 90), RGB565(90, 140, 240), RGB565(150, 100, 160),
    RGB565(240, 80, 150), RGB565(60, 170, 200), RGB565(120, 130, 250), RGB565(240, 80, 150), RGB565(90, 190, 110)};
uint16_t bkIconColour(int i) {
  uint16_t c = i >= 0 && i < BI_COUNT ? ICON_COLOURS[i] : ICON_COLOURS[0];
  int l = bookSkin().light;
  return l == 16 ? c : rgb565Mix(0, c, l == 9 ? 10 : 6);
}
void bkIconAt(Canvas &g, int x, int y, int icon, uint16_t c) {
  if (icon < 0 || icon >= BI_COUNT) return;
  for (int r = 0; r < 11; r++)
    for (int i = 0; i < 11; i++)
      if (BOOK_ICONS[icon][r] >> (10 - i) & 1) g.drawPixel(x + i, y + r, c);
}

// ---- text
static const char *folded(const char *s) {
  static char out[240];
  musicAscii(out, sizeof out, s);
  return out;
}
int bkTextW(const char *s) { return textW(folded(s), 1); }
void bkText(Canvas &g, int x, int y, int w, uint16_t c, const char *s, bool live, TextAlign a) {
  textBox(g, x, y, w, 1, c, folded(s), live, a);
}
static int lines(Canvas *g, int x, int y, int w, uint16_t c, const char *in, int maxLines, bool live,
                 TextAlign a = TA_LEFT) {
  char s[240], part[120];
  snprintf(s, sizeof s, "%s", folded(in));
  int n = 0;
  for (char *p = s; *p && n < maxLines; n++, y += 14) {
    while (*p == ' ') p++;
    if (!*p) break;
    int brk = 0;
    if (n < maxLines - 1 && textW(p, 1) > w)
      for (int i = 1; p[i] && i < (int)sizeof part - 1; i++)
        if (p[i] == ' ') {
          snprintf(part, sizeof part, "%.*s", i, p);
          if (textW(part, 1) > w) break;
          brk = i;
        }
    if (!brk) { if (g) textBox(*g, x, y, w, 1, c, p, live, a); return n + 1; }
    snprintf(part, sizeof part, "%.*s", brk, p);
    if (g) textBox(*g, x, y, w, 1, c, part, false, a);
    p += brk;
  }
  return n;
}
int bkLines(Canvas &g, int x, int y, int w, uint16_t c, const char *s, int maxLines, bool live, TextAlign a) {
  return lines(&g, x, y, w, c, s, maxLines, live, a);
}
int bkCountLines(int w, const char *s, int maxLines) { return lines(nullptr, 0, 0, w, 0, s, maxLines, false); }

// ---- the scene
void bkBack(Canvas &g, int light) {
  uint16_t pal[256];
  light = light * bookSkin().light / 16;
  for (int i = 0; i < 256; i++) pal[i] = light >= 16 ? BOOKBG_PAL[i] : rgb565Mix(0, BOOKBG_PAL[i], light);
  uint16_t *fb = g.getFramebuffer();
  int W = g.width();
  for (int y = 0; y < BOOKBG_H; y++) {
    const uint8_t *src = BOOKBG_PX + y * BOOKBG_W;
    for (int x = 0; x < BOOKBG_W; x++) fb[y * W + x] = pal[src[x]];
  }
  g.fillRect(0, BOOKBG_H, SCREEN_W, SCREEN_H - BOOKBG_H, bookSkin().ink);
}
void bkSign(Canvas &g, int y, const char *s, int size, int cx) {
  const BookSkin &k = bookSkin();
  char t[160];
  snprintf(t, sizeof t, "%s", folded(s));
  int h = size == 2 ? 26 : 20, w = textW(t, size) + 26;
  if (w > 216) w = 216;
  int x = cx - w / 2;
  g.fillRoundRect(x + 1, y + 2, w, h, 9, k.ink);
  g.fillRoundRect(x, y, w, h, 9, k.ink);
  g.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 7, k.sign);
  g.drawRoundRect(x + 3, y + 3, w - 6, h - 6, 6, k.signHi);
  textBox(g, x + 10, y + h / 2 - (size == 2 ? 7 : 4), w - 20, size, k.light == 16 ? col::WHITE : k.selText, t, true, TA_CENTRE, k.ink);
}
void bkCard(Canvas &g, int x, int y, int w, int h, uint16_t fill) {
  const BookSkin &k = bookSkin();
  g.fillRoundRect(x + 1, y + 3, w, h, 8, k.ink);
  g.fillRoundRect(x, y, w, h, 8, k.ink);
  g.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 6, fill);
}
void bkPill(Canvas &g, int x, int y, int w, const char *s, uint16_t fill, uint16_t c) {
  g.fillRoundRect(x, y, w, 18, 8, bookSkin().ink);
  g.fillRoundRect(x + 1, y + 1, w - 2, 16, 7, fill);
  bkText(g, x + 4, y + 5, w - 8, c, s, false, TA_CENTRE);
}
void bkShelf(Canvas &g, int y) {
  const BookSkin &k = bookSkin();
  g.fillRect(0, y, SCREEN_W, 10, k.shelf);
  g.fillRect(0, y, SCREEN_W, 2, k.shelfHi);
  g.fillRect(0, y + 9, SCREEN_W, 3, k.ink);
}
static void frame(Canvas &g, int x, int y, int w, int h, bool on) {
  const BookSkin &k = bookSkin();
  if (!on) { g.fillRect(x + 2, y + 2, w + 1, h - 1, k.ink); g.fillRect(x - 1, y - 1, w + 2, h + 1, k.ink); return; }
  uint16_t gold = k.light == 16 ? k.sel : rgb565Mix(0, RGB565(255, 208, 70), k.light);
  g.fillRect(x - 5, y - 5, w + 10, h + 10, k.ink);
  g.fillRect(x - 4, y - 4, w + 8, h + 8, gold);
  g.fillRect(x - 4, y - 4, w + 8, 1, rgb565Mix(gold, 0xFFFF, 9));
  g.fillRect(x - 1, y - 1, w + 2, h + 2, k.ink);
}
void bkCover(Canvas &g, const uint16_t *px, int pw, int ph, int x, int y, int scale2, bool on, const char *id, const char *title) {
  if (!px) { pw = 60; ph = 90; }
  int w = pw * scale2 / 2, h = ph * scale2 / 2;
  frame(g, x, y, w, h, on);
  if (!px) {
    uint32_t n = 0;   // a cloth cover, its colour from the id, with the title on it
    for (const char *p = id; *p; p++) n = n * 31 + (uint8_t)*p;
    static const uint16_t CLOTH[] = {RGB565(214, 84, 70), RGB565(58, 128, 200), RGB565(60, 160, 100), RGB565(214, 140, 40),
                                     RGB565(140, 86, 196), RGB565(76, 84, 150), RGB565(214, 70, 130), RGB565(40, 152, 156)};
    uint16_t c = CLOTH[n % 8], pale = rgb565Mix(c, 0xFFFF, 8);
    g.fillRect(x, y, w, h, c);
    g.fillRect(x + 3, y, 2, h, rgb565Mix(c, 0, 4));   // the spine's fold
    g.drawRect(x + 7, y + 3, w - 10, h - 6, pale);
    bkLines(g, x + 9, y + 10, w - 11, col::WHITE, title, (h - 26) / 14);
    g.fillCircle(x + w / 2 + 2, y + h - 12, 3, pale);
  } else uiPixels(g, x, y, px, pw, ph, scale2);
  int l = bookSkin().light;
  if (!on) l = l * 13 / 16;   // the ones not picked stand back a little
  if (l < 16) {
    uint16_t *fb = g.getFramebuffer();
    int W = g.width();
    for (int yy = y < 0 ? 0 : y; yy < y + h && yy < SCREEN_H; yy++)
      for (int xx = x < 0 ? 0 : x; xx < x + w && xx < SCREEN_W; xx++) fb[yy * W + xx] = rgb565Mix(0, fb[yy * W + xx], l);
  }
}
void bkTile(Canvas &g, int x, int y, int w, int h, bool on, int icon) {
  const BookSkin &k = bookSkin();
  frame(g, x, y, w, h, on);
  g.fillRect(x, y, w, h, on ? k.sign : k.panel);
  g.drawRect(x + 3, y + 3, w - 6, h - 6, k.signHi);
  int cx = x + w / 2, cy = y + h / 2, r = w >= 80 ? 22 : 15;
  g.fillCircle(cx, cy, r, k.ink);
  g.fillCircle(cx, cy, r - 2, k.card);
  bkIconAt(g, cx - 5, cy - 5, icon, k.sign);
}
void bkBar(Canvas &g, int x, int y, int w, int pct) {
  const BookSkin &k = bookSkin();
  g.fillRoundRect(x, y, w, 9, 4, k.ink);
  g.fillRoundRect(x + 1, y + 1, w - 2, 7, 3, k.track);
  int f = (w - 4) * (pct < 0 ? 0 : pct > 100 ? 100 : pct) / 100;
  if (f > 0) { g.fillRect(x + 2, y + 2, f, 5, k.accent); g.fillRect(x + 2, y + 2, f, 1, k.signHi); }
}
void bkButton(Canvas &g, int x, int y, int w, int h, const char *s) {
  const BookSkin &k = bookSkin();
  g.fillRoundRect(x + 1, y + 3, w, h, 9, k.ink);
  g.fillRoundRect(x, y, w, h, 9, k.ink);
  g.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 7, k.sign);
  g.drawRoundRect(x + 3, y + 3, w - 6, h - 6, 6, k.signHi);
  textBox(g, x + 6, y + h / 2 - 7, w - 12, 2, k.light == 16 ? col::WHITE : k.selText, s, false, TA_CENTRE, k.ink);
}
void bkChip(Canvas &g, int x, int y, uint16_t fill, int icon, const char *s, uint16_t c) {
  g.fillRoundRect(x, y, 19, 19, 5, bookSkin().ink);
  g.fillRoundRect(x + 1, y + 1, 17, 17, 4, fill);
  if (s) textMid(g, x + 9, y + 9, 1, c, s);
  else bkIconAt(g, x + 4, y + 4, icon, c);
}

// ---- panels and rows
int bkPanel(Canvas &g, const char *title, int bodyH) {
  int y0 = HINT_Y - 6 - bodyH - 16;
  bkCard(g, 5, y0, SCREEN_W - 11, HINT_Y - 6 - y0, bookSkin().panel);
  bkSign(g, y0 - 10, title, 1);
  return y0 + 13;
}
void bkRow(Canvas &g, int y, bool on, const char *label, const char *value, const BkRow &r) {
  const BookSkin &k = bookSkin();
  const int x = 11, w = SCREEN_W - 26, h = BK_ROW - 2;
  g.fillRoundRect(x, y, w, h, 7, k.ink);
  int b = on ? 2 : 1;
  g.fillRoundRect(x + b, y + b, w - 2 * b, h - 2 * b, 6, on ? k.sel : k.card);
  int tx = x + 8, right = x + w - 8;
  if (r.hasChip || r.icon != BI_NONE) {
    bkChip(g, x + 4, y + 2, r.hasChip ? r.chipFill : bkIconColour(r.icon), r.icon, r.chip, r.chipText);
    tx = x + 29;
  }
  if (r.check) { bkIconAt(g, right - 11, y + 7, BI_CHECK, on ? k.selText : k.accent); right -= 15; }
  if (value && *value) {
    int vw = bkTextW(value), most = (right - tx) / 2;
    if (vw > most && bkTextW(label) + vw + 6 > right - tx) vw = most;
    bkText(g, right - vw, y + 8, vw, on ? k.selText : k.dim, value, on, TA_RIGHT);
    right -= vw + 6;
  }
  bkText(g, tx, y + 8, right - tx, on ? k.selText : k.text, label, on);
}
void bkScroll(Canvas &g, int x, int y, int h, int top, int rows, int count) {
  if (count <= rows) return;
  const BookSkin &k = bookSkin();
  int bar = h * rows / count;
  if (bar < 10) bar = 10;
  g.fillRect(x, y, 4, h, k.ink);
  g.fillRect(x + 1, y + (h - bar) * top / (count - rows), 2, bar, k.light == 16 ? k.sel : k.signHi);
}
void bkAsk(Canvas &g, const char *question, const char *yes, const char *no) {
  const BookSkin &k = bookSkin();
  int n = bkCountLines(184, question, 6), h = n * 14 + 26, y = 150 - h / 2;
  bkCard(g, 14, y, SCREEN_W - 28, h, k.card);
  bkCard(g, SCREEN_W / 2 - 13, y - 13, 26, 24, k.sign);
  textMid(g, SCREEN_W / 2, y - 1, 1, k.light == 16 ? col::WHITE : k.selText, "?");
  bkLines(g, 28, y + 18, 184, k.text, question, 6, true);
  drawKeys(g, "click", yes, "A", no);
}
void bkToast(Canvas &g, int y, const char *msg) {
  const BookSkin &k = bookSkin();
  char a[120], b[120] = "";
  const char *nl = strchr(msg, '\n');
  snprintf(a, sizeof a, "%.*s", nl ? (int)(nl - msg) : (int)strlen(msg), msg);
  if (nl) snprintf(b, sizeof b, "%s", nl + 1);
  int w = bkTextW(a), wb = bkTextW(b);
  if (wb > w) w = wb;
  w += 24;
  if (w > SCREEN_W - 12) w = SCREEN_W - 12;
  int x = (SCREEN_W - w) / 2;
  bkCard(g, x, y, w, nl ? 38 : 25, k.sel);
  bkText(g, x + 8, y + 9, w - 16, k.selText, a, true, TA_CENTRE);
  if (nl) bkText(g, x + 8, y + 23, w - 16, k.selText, b, true, TA_CENTRE);
}
