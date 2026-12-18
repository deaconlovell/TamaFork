// The e-reader's screens (docs/ereader.md): the reader itself, and the font test (both faces,
// every size on the card, all four styles, the whole character set, every theme:
//   Rotate = page   Click = size   Long click = face   B = theme   A = back).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <JPEGDEC.h>
#include "app.h"
#include "book.h"
#include "hal.h"
#include "layout.h"
#include "reader.h"
#include "screens.h"
#include "tfn.h"

ReaderPrefs readerPrefs;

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

// ---------------------------------------------------------------------------------------------
// Pictures: a baseline JPEG, already sized for the screen by the server; centred.

static JPEGDEC jpeg;
static int picX0, picY0, picX1, picY1;   // where the picture may draw

static int jpegDraw(JPEGDRAW *d) {
  Canvas *g = (Canvas *)d->pUser;
  uint16_t *fb = g->getFramebuffer();
  for (int y = 0; y < d->iHeight; y++) {
    int py = d->y + y;
    if (py < picY0 || py >= picY1) continue;
    for (int x = 0; x < d->iWidthUsed; x++) {
      int px = d->x + x;
      if (px < picX0 || px >= picX1) continue;
      fb[py * SCREEN_W + px] = d->pPixels[y * d->iWidth + x];
    }
  }
  return 1;
}

static bool drawJpeg(Canvas &g, uint8_t *data, uint32_t len, int w, int h) {
  if (!jpeg.openRAM(data, len, jpegDraw)) return false;
  jpeg.setUserPointer(&g);
  jpeg.setPixelType(RGB565_LITTLE_ENDIAN);
  int jw = jpeg.getWidth(), jh = jpeg.getHeight();
  if (jw <= 0 || jh <= 0) { jpeg.close(); return false; }
  (void)w; (void)h;
  picX0 = (SCREEN_W - jw) / 2; picY0 = (SCREEN_H - jh) / 2;
  if (picX0 < 0) picX0 = 0;
  if (picY0 < 0) picY0 = 0;
  picX1 = picX0 + jw < SCREEN_W ? picX0 + jw : SCREEN_W;
  picY1 = picY0 + jh < SCREEN_H ? picY0 + jh : SCREEN_H;
  bool ok = jpeg.decode(picX0, picY0, 0) == 1;
  jpeg.close();
  return ok;
}

// ---------------------------------------------------------------------------------------------
// The reader (docs/ereader.md §6). B = next page, A = previous page, hold + turn back = close.
// The page's start is saved the moment it shows ("bp" + the book's id, in NVS).

struct SavedSpot { uint32_t pos; uint32_t textLen; char anchor[33]; };

static char openId[13];

bool readerOpen(const char *id) {
  char path[48];
  snprintf(path, sizeof path, "/books/lib/%s.tbk", id);
  if (strlen(id) != 12 || !hal_file_exists(path)) return false;
  snprintf(openId, sizeof openId, "%s", id);
  app_push(scrReader);
  return true;
}

uint32_t readerSavedPos(const char *id) {
  char key[16];
  snprintf(key, sizeof key, "bp%s", id);
  SavedSpot s;
  return hal_load(key, &s, sizeof s) == sizeof s ? s.pos : 0;
}

class ReaderScreen : public Screen {
 public:
  ReaderScreen() : Screen("Reader") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  bool ownsZoomSteps() const override { return true; }
  bool coversScreen() const override { return true; }
  const char *music() const override { return ""; }

  void enter() override {
    char path[48];
    snprintf(path, sizeof path, "/books/lib/%s.tbk", openId);
    ok = book.open(path) && fonts.load(readerPrefs.face, readerPrefs.size);
    if (!ok && book.ok() && !fonts.ok()) fonts.load("literata", 18);
    ok = book.ok() && fonts.ok();
    footer.load("/books/fonts/atkinson-r-14.tfn");
    ending = false;
    msgUntil = 0;
    if (!ok) { hal_log("[reader] couldn't open %s\n", openId); return; }
    layout.setup(&book, &fonts, readerPrefs.layout);
    uint32_t pos = readerSavedPos(openId);
    if (pos >= book.textLen) pos = 0;
    show(layout.pageStart(pos));
    hal_log("[reader] %s by %s: %u bytes, %d chapters, at %u\n", book.title, book.author,
            (unsigned)book.textLen, book.chapters(), (unsigned)page.start);
  }
  void leave() override {
    book.close();
    fonts.unload();
    footer.unload();
    free(pic); pic = nullptr;
  }

  bool event(Ev e) override {
    if (!ok) { if (e == EV_A || e == EV_CLICK || e == EV_ZOOM_OUT || e == EV_ZOOM_STEP_OUT) app_pop(); return true; }
    if (ending) {   // the end card
      if (e == EV_A || e == EV_CCW) ending = false;
      else if (e == EV_B || e == EV_CLICK || e == EV_ZOOM_OUT || e == EV_ZOOM_STEP_OUT) app_pop();
      return true;
    }
    switch (e) {
      case EV_B: case EV_CW: next(); return true;
      case EV_A: case EV_CCW: prev(); return true;
      case EV_CLICK: say("The reader menu comes next"); return true;
      case EV_LONG_CLICK: return true;
      case EV_ZOOM_OUT: case EV_ZOOM_STEP_OUT: app_pop(); return true;   // hold + turn back: close
      case EV_ZOOM_STEP_IN: case EV_ZOOM_END: case EV_ZOOM_IN: return true;
      default: return false;
    }
  }

  bool animate(uint32_t now) override {
    if (msgUntil && now >= msgUntil) { msgUntil = 0; return true; }
    return false;
  }

  void draw(Canvas &g) override {
    const ReaderTheme &t = READER_THEMES[readerPrefs.theme % THEME_PRESETS];
    if (!ok) {
      g.fillScreen(t.bg);
      g.setTextColor(t.text);
      g.setTextSize(1);
      g.setCursor(10, 150);
      g.print(fonts.ok() ? "This book couldn't be opened." : "No reader fonts on the card.");
      return;
    }
    if (ending) { drawEnd(g, t); return; }
    if (page.picture >= 0) {
      g.fillScreen(t.pictureBg);
      if (!drawPicture(g)) {
        g.setTextColor(t.text);
        g.setTextSize(1);
        g.setCursor(70, 155);
        g.print("(a picture)");
      }
    } else {
      g.fillScreen(t.bg);
      layout.draw(g, page, t);
      drawFooter(g, t);
    }
    if (msgUntil) drawMsg(g, t);
  }

  // for tests
  const Page &current() const { return page; }
  Book &theBook() { return book; }

 private:
  Book book;
  TfnSet fonts;
  Tfn footer;
  Layout layout;
  Page page;
  bool ok = false, ending = false;
  uint32_t msgUntil = 0;
  char msg[48];
  uint8_t *pic = nullptr;

  void show(uint32_t start) {
    layout.page(start, page);
    save();
  }
  void save() {
    char key[16];
    snprintf(key, sizeof key, "bp%s", openId);
    SavedSpot s;
    memset(&s, 0, sizeof s);
    s.pos = page.start;
    s.textLen = book.textLen;
    book.anchor(page.start, s.anchor);
    hal_save(key, &s, sizeof s);
  }
  void next() {
    if (page.end >= book.textLen) { ending = true; return; }
    show(page.end);
  }
  void prev() {
    if (page.start == 0) return;
    show(layout.prevStart(page.start));
  }
  void say(const char *m) {
    snprintf(msg, sizeof msg, "%s", m);
    msgUntil = hal_millis() + 1800;
  }

  bool drawPicture(Canvas &g) {
    TbkPicture p;
    if (!book.picture(page.picture, p)) return false;
    bool side = readerPrefs.sideways && p.sideLen > 0;
    uint32_t off = side ? p.sideOff : p.off, len = side ? p.sideLen : p.len;
    if (!len || len > 512 * 1024) return false;
    free(pic);
    pic = (uint8_t *)malloc(len);
    if (!pic || !book.readPicture(off, len, pic)) return false;
    bool good = drawJpeg(g, pic, len, side ? p.sideW : p.w, side ? p.sideH : p.h);
    free(pic); pic = nullptr;
    return good;
  }

  void drawFooter(Canvas &g, const ReaderTheme &t) {
    const Tfn &f = footer.ok() ? footer : fonts.style(TFN_R);
    uint16_t c = rgb565Mix(t.bg, t.text, 9);
    char left[32], right[8] = "";
    int ch = book.chapterAt(page.start);
    unsigned pct = book.textLen ? (unsigned)((uint64_t)page.start * 100 / book.textLen) : 0;
    snprintf(left, sizeof left, "Ch %d \xC2\xB7 %u%%", ch + 1, pct);
    int y = SCREEN_H - 5;
    tfnDraw(g, f, readerPrefs.layout.margin * 16, y, left, strlen(left), c);
    if (app_time_ok()) {
      const DateTime &n = app_now();
      int h = n.h % 12 ? n.h % 12 : 12;
      snprintf(right, sizeof right, "%d:%02d", h, n.mi);
      int w = f.width16(right, strlen(right));
      tfnDraw(g, f, (SCREEN_W - readerPrefs.layout.margin) * 16 - w, y, right, strlen(right), c);
    }
  }

  void drawMsg(Canvas &g, const ReaderTheme &t) {
    const Tfn &f = footer.ok() ? footer : fonts.style(TFN_R);
    int w = f.width16(msg, strlen(msg)) / 16 + 20;
    int x = (SCREEN_W - w) / 2, y = SCREEN_H - 48;
    g.fillRoundRect(x, y, w, f.line + 10, 6, t.text);
    tfnDraw(g, f, (x + 10) * 16, y + 5 + f.ascent, msg, strlen(msg), t.bg);
  }

  void drawEnd(Canvas &g, const ReaderTheme &t) {
    g.fillScreen(t.bg);
    const Tfn &b = fonts.style(TFN_B), &i = fonts.style(TFN_I);
    const char *end = "The End";
    tfnDraw(g, b, (SCREEN_W * 16 - b.width16(end, strlen(end))) / 2, 120, end, strlen(end), t.text);
    char line[140];
    snprintf(line, sizeof line, "You finished %s!", book.title);
    int w = i.width16(line, strlen(line));
    if (w > (SCREEN_W - 20) * 16) { snprintf(line, sizeof line, "You finished it!"); w = i.width16(line, strlen(line)); }
    tfnDraw(g, i, (SCREEN_W * 16 - w) / 2, 160, line, strlen(line), t.text);
  }
};

static ReaderScreen readerScreen;
Screen *scrReader = &readerScreen;
const Page &readerPage() { return readerScreen.current(); }
