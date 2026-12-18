// The e-reader's screens. For now: the font test (docs/ereader.md §13 step 1): both faces, every
// size on the card, all four styles, the whole character set, every theme.
//   Rotate = page   Click = size   Long click = face   B = theme   A = back
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "hal.h"
#include "reader.h"
#include "screens.h"
#include "tfn.h"

const ReaderTheme READER_THEMES[THEME_PRESETS] = {
    {"Day", RGB565(30, 26, 22), RGB565(250, 246, 236), RGB565(255, 233, 138), RGB565(222, 232, 246), RGB565(58, 123, 213), RGB565(250, 246, 236)},
    {"Sepia", RGB565(91, 70, 54), RGB565(244, 236, 216), RGB565(242, 210, 122), RGB565(232, 217, 184), RGB565(139, 90, 43), RGB565(244, 236, 216)},
    {"Night", RGB565(200, 200, 200), RGB565(0, 0, 0), RGB565(90, 74, 16), RGB565(34, 48, 58), RGB565(74, 144, 226), RGB565(0, 0, 0)},
    {"Low light", RGB565(176, 122, 42), RGB565(0, 0, 0), RGB565(58, 42, 8), RGB565(30, 22, 8), RGB565(122, 74, 16), RGB565(0, 0, 0)},
};

static const char *FACES[] = {"literata", "atkinson"};

// The device's characters (the server folds every book to these), for the character pages
static int charsetAt(int i) {
  static const struct { uint16_t a, b; } R[] = {{0x20, 0x7E}, {0xA0, 0x17F}, {0x2010, 0x2027}, {0x2030, 0x203A}, {0x20AC, 0x20AC}, {0x2122, 0x2122}};
  for (auto &r : R) {
    int n = r.b - r.a + 1;
    if (i < n) return r.a + i;
    i -= n;
  }
  return -1;
}

static const char *SAMPLE =
    "\x03" "Chapter One\n"
    "It was a bright cold day in April, and the clocks were striking thirteen. \x01" "Somewhere" "\x01"
    " a kettle sang; the cat, \x02" "unimpressed" "\x02" ", went back to sleep. \xE2\x80\x9C" "Fancy that,\xE2\x80\x9D"
    " said Mrs. Dalloway \xE2\x80\x94 caf\xC3\xA9, na\xC3\xAFve, 1,984 songs\xE2\x80\xA6 "
    "\x01\x02" "Bold italic" "\x02\x01" " sits beside plain text, and AVAWAT kerns.\n";

class FontTestScreen : public Screen {
 public:
  FontTestScreen() : Screen("Fonts") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  bool coversScreen() const override { return true; }
  const char *music() const override { return ""; }

  void enter() override {
    nSizes = 0;
    for (int s = 10; s <= 40 && nSizes < 31; s++) {
      char p[64];
      snprintf(p, sizeof p, "/books/fonts/%s-r-%d.tfn", FACES[face], s);
      if (hal_file_exists(p)) sizes[nSizes++] = s;
    }
    if (sizeIx >= nSizes) sizeIx = 0;
    for (int i = 0; i < nSizes; i++) if (sizes[i] == 18) { if (!picked) sizeIx = i; }
    picked = true;
    load();
  }
  void leave() override { set.unload(); }

  bool event(Ev e) override {
    switch (e) {
      case EV_CW: page++; return true;
      case EV_CCW: if (page > 0) page--; return true;
      case EV_CLICK: if (nSizes) { sizeIx = (sizeIx + 1) % nSizes; load(); } return true;
      case EV_LONG_CLICK: face = (face + 1) % 2; set.unload(); enter(); return true;
      case EV_B: theme = (theme + 1) % THEME_PRESETS; return true;
      case EV_A: app_pop(); return true;
      default: return false;
    }
  }

  void draw(Canvas &g) override {
    const ReaderTheme &t = READER_THEMES[theme];
    g.fillScreen(t.bg);
    if (!set.ok()) {
      g.setTextColor(t.text);
      g.setTextSize(1);
      g.setCursor(10, 140);
      g.print("No reader fonts on the card.");
      g.setCursor(10, 156);
      g.print("tools/fontgen -> /books/fonts");
      return;
    }
    const Tfn &r = set.style(TFN_R);
    int lines = (SCREEN_H - 30) / r.line;
    if (page == 0) drawSample(g, t);
    else drawChars(g, t, page - 1, lines);
    char foot[64];
    snprintf(foot, sizeof foot, "%s %d \xC2\xB7 %s \xC2\xB7 %d", FACES[face], set.px, t.name, page + 1);
    const Tfn &small = set.style(TFN_I);
    tfnDraw(g, small, 10 * 16, SCREEN_H - 8, foot, strlen(foot), rgb565Mix(t.bg, t.text, 9));
  }

 private:
  TfnSet set;
  int face = 0, sizeIx = 0, nSizes = 0, theme = 0, page = 0;
  int sizes[31];
  bool picked = false;

  void load() {
    if (nSizes) set.load(FACES[face], sizes[sizeIx]);
  }

  // A small greedy word wrap with italic (0x01) and bold (0x02) toggles and heading lines (0x03).
  void drawSample(Canvas &g, const ReaderTheme &t) {
    const int left = 10, right = SCREEN_W - 10;
    int y = 8, style = 0;
    const char *p = SAMPLE;
    while (*p && y < SCREEN_H - 22 - r().line) {
      const char *eol = strchr(p, '\n');
      bool heading = *p == 0x03;
      if (heading) p++;
      const Tfn &first = set.style(heading ? TFN_B : TFN_R);
      y += first.ascent + (heading ? first.line / 2 : 0);
      int x16 = left * 16, lineW16 = (right - left) * 16;
      if (heading) {   // centred, bold
        int w = first.width16(p, eol - p);
        tfnDraw(g, first, left * 16 + (lineW16 - w) / 2, y, p, eol - p, t.text);
        y += first.descent + first.line / 2;
        p = eol + 1;
        continue;
      }
      x16 += set.px * 16;   // indent
      while (p < eol) {
        // one word: up to the next space, styles toggling inside it
        const char *w = p;
        int w16 = 0, st = style;
        while (w < eol && *w != ' ') {
          if (*w == 0x01) { st ^= 1; w++; continue; }
          if (*w == 0x02) { st ^= 2; w++; continue; }
          const char *c = w;
          utf8Next(w, eol);
          w16 += set.style(st).width16(c, w - c);
        }
        if (x16 + w16 > right * 16 && x16 > left * 16) {
          y += r().line;
          x16 = left * 16;
          if (y + r().descent > SCREEN_H - 22) return;   // the page is full (the footer is below)
        }
        while (p < w) {   // draw it a styled run at a time
          if (*p == 0x01) { style ^= 1; p++; continue; }
          if (*p == 0x02) { style ^= 2; p++; continue; }
          const char *run = p;
          while (p < w && *p != 0x01 && *p != 0x02) p++;
          x16 = tfnDraw(g, set.style(style), x16, y, run, p - run, t.text);
        }
        if (p < eol && *p == ' ') {
          TfnGlyph sp;
          set.style(style).glyph(' ', sp);
          x16 += sp.adv16;
          p++;
        }
      }
      y += r().descent;
      p = eol + 1;
    }
    // the four styles, one line each
    static const char *names[4] = {"Regular", "Italic", "Bold", "Bold italic"};
    y += r().line / 2;
    for (int s = 0; s < 4 && y + set.style(s).line < SCREEN_H - 22; s++) {
      y += set.style(s).ascent;
      char line[64];
      snprintf(line, sizeof line, "%s: Quick brown fox 0123", names[s]);
      tfnDraw(g, set.style(s), left * 16, y, line, strlen(line), t.text);
      y += set.style(s).descent;
    }
    // the theme's other colours as small swatches
    const uint16_t sw[4] = {t.highlight, t.ruler, t.cursor, t.pictureBg};
    for (int i = 0; i < 4; i++) {
      g.fillRect(SCREEN_W - 70 + i * 15, SCREEN_H - 20, 12, 10, sw[i]);
      g.drawRect(SCREEN_W - 70 + i * 15, SCREEN_H - 20, 12, 10, rgb565Mix(t.bg, t.text, 5));
    }
  }

  const Tfn &r() const { return set.style(TFN_R); }

  // The character set, as many as fit, starting from page n's share
  void drawChars(Canvas &g, const ReaderTheme &t, int n, int lines) {
    const Tfn &f = r();
    int cell = f.px + f.px / 3, perRow = (SCREEN_W - 20) / cell, perPage = perRow * (lines - 1);
    int first = n * perPage;
    if (charsetAt(first) < 0) { page = 0; return; }
    for (int i = 0; i < perPage; i++) {
      int cp = charsetAt(first + i);
      if (cp < 0) break;
      TfnGlyph gl;
      set.style(TFN_R).glyph(cp, gl);
      int cx = 10 + (i % perRow) * cell, by = 6 + f.ascent + (i / perRow) * f.line;
      tfnDrawGlyph(g, gl, cx + (cell - gl.adv16 / 16) / 2, by, gl.cp == cp ? t.text : RGB565(200, 60, 40));
    }
  }
};

static FontTestScreen fontTestScreen;
Screen *scrFontTest = &fontTestScreen;
