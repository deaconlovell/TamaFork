// The e-reader's screens (docs/ereader.md): the reader itself, and the font test (both faces,
// every size on the card, all four styles, the whole character set, every theme:
//   Rotate = page   Click = size   Long click = face   B = theme   A = back).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>
#include <JPEGDEC.h>
#include "reading.h"
#include "sound.h"
#include "app.h"
#include "book.h"
#include "hal.h"
#include "layout.h"
#include "notes.h"
#include "dict.h"
#include "readerui.h"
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

static JPEGDEC *jpegDec = nullptr;   // 17 KB: made when first needed, in PSRAM (malloc puts big blocks there)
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
  if (!jpegDec) jpegDec = new JPEGDEC;
  JPEGDEC &jpeg = *jpegDec;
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
// The reader's settings


// The reader's fonts: the two built in, then any custom sets from tools/fontgen (also for Settings > Books)
const char *readerFaceName(const char *f) {
  return !strcmp(f, "literata") ? "Literata" : !strcmp(f, "atkinson") ? "Atkinson Hyperlegible" : f;
}
static void addFace(const char *name, bool isDir, uint32_t, void *u) {
  if (isDir && name[0] != '.') ((std::vector<std::string> *)u)->push_back(name);
}
void readerFaces(std::vector<std::string> &out) {
  out = {"literata", "atkinson"};
  hal_list("/books/fonts/custom", addFace, &out);
}
bool readerHasSize(const char *face, int s) {
  char p[96];
  bool custom = strcmp(face, "literata") && strcmp(face, "atkinson");
  if (custom) snprintf(p, sizeof p, "/books/fonts/custom/%s/%s-r-%d.tfn", face, face, s);
  else snprintf(p, sizeof p, "/books/fonts/%s-r-%d.tfn", face, s);
  return hal_file_exists(p);
}
int readerNearestSize(const char *face, int want) {
  int best = 0;
  for (int s = 10; s <= 40; s++)
    if (readerHasSize(face, s) && (!best || abs(s - want) < abs(best - want))) best = s;
  return best ? best : want;
}

const ReaderTheme &readerTheme() {
  static ReaderTheme custom;
  if (readerPrefs.theme == THEME_CUSTOM && readerPrefs.customSet) {
    const uint16_t *c = readerPrefs.custom;
    custom = {"Custom", c[0], c[1], c[2], c[3], c[4], c[5]};
    return custom;
  }
  return READER_THEMES[readerPrefs.theme < THEME_PRESETS ? readerPrefs.theme : 0];
}

// ---------------------------------------------------------------------------------------------
// The reader (docs/ereader.md §6).
//   B = next page   A = previous page   turn = the reading ruler (it flips the page at the ends)
//   click = the menu   hold + turn back = close the book
// The page's start is saved the moment it shows ("bp" + the book's id, in NVS).

struct SavedSpot { uint32_t pos; uint32_t textLen; char anchor[33]; };

static char openId[13];
static bool shelfStale = false;   // a book was read: My Books lists them again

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
  if (hal_load(key, &s, sizeof s) == sizeof s) return s.pos;
  const BookState *b = readerBook(id, false);   // a fresh board, the same card
  return b ? b->position : 0;
}

void readerProgress(const char *id, uint32_t &pos, char anchor[33], int &percent, bool &finished) {
  readerPrefsLoad();
  const BookState *b = readerBook(id, false);
  pos = 0;
  anchor[0] = 0;
  percent = 0;
  finished = b && b->finished;
  char key[16];
  snprintf(key, sizeof key, "bp%s", id);
  SavedSpot s;
  if (hal_load(key, &s, sizeof s) == sizeof s) {
    pos = s.pos;
    memcpy(anchor, s.anchor, 33);
    anchor[32] = 0;
    percent = s.textLen ? (int)((uint64_t)s.pos * 100 / s.textLen) : 0;
  } else if (b) {
    pos = b->position;
    memcpy(anchor, b->anchor, 33);
    percent = b->percent;
  }
  if (finished) percent = 100;
}

void readerSetPosition(const char *id, uint32_t pos) {
  char path[48], key[16];
  snprintf(path, sizeof path, "/books/lib/%s.tbk", id);
  snprintf(key, sizeof key, "bp%s", id);
  Book b;
  SavedSpot s;
  memset(&s, 0, sizeof s);
  if (b.open(path)) {
    s.pos = pos < b.textLen ? pos : 0;
    s.textLen = b.textLen;
    b.anchor(s.pos, s.anchor);
  }
  hal_save(key, &s, sizeof s);
  readerPrefsLoad();
  BookState *t = readerBook(id, true);
  t->position = s.pos;
  memcpy(t->anchor, s.anchor, sizeof t->anchor);
  t->percent = s.textLen ? (uint8_t)((uint64_t)s.pos * 100 / s.textLen) : 0;
  t->finished = false;
  t->lastRead[0] = 0;
  readerPrefsSave();
  shelfStale = true;
}

void readerForget(const char *id) {
  char key[16];
  snprintf(key, sizeof key, "bp%s", id);
  hal_save(key, "", 0);
  readerPrefsLoad();
  auto &v = readerBooks();
  for (size_t i = 0; i < v.size(); i++)
    if (!strcmp(v[i].id, id)) { v.erase(v.begin() + i); break; }
  readerPrefsSave();
  shelfStale = true;
}

// How far through a book is (the NVS spot if there is one, else state.json); -1 never opened
static int readerPercent(const char *id, bool *finished) {
  const BookState *b = readerBook(id, false);
  *finished = b && b->finished;
  char key[16];
  snprintf(key, sizeof key, "bp%s", id);
  SavedSpot s;
  if (hal_load(key, &s, sizeof s) == sizeof s && s.textLen) return (int)((uint64_t)s.pos * 100 / s.textLen);
  return b ? b->percent : -1;
}

static void nowStamp(char out[20]) {
  const DateTime &n = app_now();
  snprintf(out, 20, "%04d-%02d-%02d %02d:%02d:%02d", n.y, n.mo, n.d, n.h, n.mi, n.s);
}

// The colours the custom editor offers first (docs/ereader.md §5)
static const uint16_t SWATCHES[16] = {
    RGB565(0, 0, 0),       RGB565(30, 26, 22),    RGB565(91, 70, 54),    RGB565(200, 200, 200),
    RGB565(255, 255, 255), RGB565(250, 246, 236), RGB565(244, 236, 216), RGB565(232, 240, 232),
    RGB565(255, 233, 138), RGB565(242, 210, 122), RGB565(255, 190, 200), RGB565(190, 230, 255),
    RGB565(58, 123, 213),  RGB565(176, 122, 42),  RGB565(60, 140, 90),   RGB565(150, 70, 160)};
static const char *COLOUR_NAMES[6] = {"Text", "Background", "Highlight", "Ruler", "Word cursor", "Picture background"};
static const uint8_t MARGINS[] = {0, 4, 6, 8, 10, 12, 16, 20, 24};

class ReaderScreen : public Screen {
 public:
  enum Mode : uint8_t { READ, MENU, LIST, PERCENT, COLOUR, INFO, CONFIRM, PICK, ENTRY };
  enum Pick : uint8_t { P_DICT, P_HL_START, P_HL_END };
  enum ListKind : uint8_t { L_CHAPTERS, L_MARKS, L_FONT, L_SIZE, L_LAYOUT, L_COLOURS, L_CUSTOM };

  ReaderScreen() : Screen("Reader") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  bool ownsZoomSteps() const override { return true; }
  bool coversScreen() const override { return true; }
  uint32_t sleepAfterMs() const override { return 3 * 60000u; }   // a page takes a while to read (docs/ereader.md §6.1)
  const char *music() const override { return ""; }

  void enter() override {
    readerPrefsLoad();
    char path[48];
    snprintf(path, sizeof path, "/books/lib/%s.tbk", openId);
    book.open(path);
    if (!fonts.load(readerPrefs.face, readerPrefs.size) && !fonts.load(readerPrefs.face, nearestSize(readerPrefs.face, readerPrefs.size)))
      fonts.load("literata", 18);
    ok = book.ok() && fonts.ok();
    footer.load("/books/fonts/atkinson-r-14.tfn");
    ending = false;
    finishedNow = false;
    reward = -2;
    msgUntil = 0;
    mode = READ;
    ruler = -1;
    if (!ok) { hal_log("[reader] couldn't open %s\n", openId); return; }
    notes.load(openId);
    layout.setup(&book, &fonts, readerPrefs.layout);
    uint32_t pos = readerSavedPos(openId);
    if (pos >= book.textLen) pos = 0;
    show(layout.pageStart(pos));
    readingStart(openId, page.start, pagePercent());
    hal_log("[reader] %s by %s: %u bytes, %d chapters, at %u\n", book.title, book.author,
            (unsigned)book.textLen, book.chapters(), (unsigned)page.start);
  }
  void leave() override {
    if (ok) {   // its progress, for My Books and the server
      readingStop(page.start, finishedNow ? 100 : pagePercent());
      BookState *b = readerBook(openId, true);
      b->position = page.start;
      book.anchor(page.start, b->anchor);
      b->percent = finishedNow ? 100 : book.textLen ? (uint8_t)((uint64_t)page.start * 100 / book.textLen) : 0;
      if (finishedNow) b->finished = true;
      nowStamp(b->lastRead);
      readerPrefsSave();
      shelfStale = true;
    }
    book.close();
    fonts.unload();
    footer.unload();
    notes.clear();
    dict.close();
    closeEntry();
    free(pic); pic = nullptr;
  }

  bool event(Ev e) override {
    bool r = handle(e);
    if (ok) readingInput(page.start, ending ? 100 : pagePercent());   // (nothing once the reader has closed)
    return r;
  }
  int pagePercent() const { return book.textLen ? (int)((uint64_t)page.start * 100 / book.textLen) : 0; }
  bool handle(Ev e) {
    if (!ok) { if (e == EV_A || e == EV_CLICK || e == EV_ZOOM_OUT || e == EV_ZOOM_STEP_OUT) app_pop(); return true; }
    if (e == EV_ZOOM_STEP_IN || e == EV_ZOOM_END || e == EV_ZOOM_IN) return true;
    if (ending) {   // the end card
      if (e == EV_A || e == EV_CCW) ending = false;
      else if (e == EV_B || e == EV_CLICK || e == EV_ZOOM_OUT || e == EV_ZOOM_STEP_OUT) app_pop();
      return true;
    }
    switch (mode) {
      case READ: return readEvent(e);
      case MENU: return menuEvent(e);
      case LIST: return listEvent(e);
      case PERCENT: return percentEvent(e);
      case COLOUR: return colourEvent(e);
      case INFO: if (e == EV_A || e == EV_CLICK || e == EV_B) mode = MENU; return true;
      case CONFIRM:
        if (e == EV_CLICK) { confirmYes(); }
        else if (e == EV_A) mode = confirmFrom;
        return true;
      case PICK: return pickEvent(e);
      case ENTRY: return entryEvent(e);
    }
    return true;
  }

  bool animate(uint32_t now) override {
    if (msgUntil && now >= msgUntil) { msgUntil = 0; return true; }
    return false;
  }

  void draw(Canvas &g) override {
    const ReaderTheme &t = readerTheme();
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
      if (mode == ENTRY) { drawEntry(g, t); if (msgUntil) drawMsg(g, t); return; }
      g.fillScreen(t.bg);
      drawHighlights(g, t);
      drawRuler(g, t);
      layout.draw(g, page, t);
      if (mode == PICK || (mode == CONFIRM && confirmFrom == READ)) drawCursor(g, t);
      drawFooter(g, t);
      if (notes.markOn(page.start, page.end) >= 0) drawRibbon(g, t);
    }
    switch (mode) {
      case MENU: case LIST: drawList(g, t); break;
      case PERCENT: drawPercent(g, t); break;
      case COLOUR: drawColour(g, t); break;
      case INFO: drawInfo(g, t); break;
      case CONFIRM: if (confirmFrom == LIST) drawList(g, t); drawConfirm(g, t); break;
      default: break;
    }
    if (msgUntil) drawMsg(g, t);
  }

  // for tests
  const Page &current() const { return page; }
  int rulerAt() const { return ruler; }
  const char *modeName() const {
    static const char *N[] = {"read", "menu", "list", "percent", "colour", "info", "confirm", "pick", "entry"};
    return N[mode];
  }

 private:
  Book book;
  TfnSet fonts;
  Tfn footer;
  Layout layout;
  Page page;
  BookNotes notes;
  bool ok = false, ending = false, finishedNow = false;
  int reward = -2;   // the end card's coins: -2 not asked yet, -1 paid before, 0 too fast
  uint32_t msgUntil = 0;
  char msg[96];
  uint8_t *pic = nullptr;
  Mode mode = READ;
  int ruler = -1;              // the line (an index into page.line) or sentence it's on; -1 none
  uint32_t sent[80];           // the page's sentences (sentences mode)
  int nSent = 0;
  // word picking (the dictionary and the highlighter)
  static const int MAX_WORDS = 400;
  uint32_t wS[MAX_WORDS], wE[MAX_WORDS];
  int nW = 0, wIdx = 0;
  Pick pick = P_DICT;
  uint32_t selStart = 0;
  Dict dict;
  // the dictionary entry on screen: laid out like a book, scrolled
  Book entryBook;
  Layout entryLayout;
  std::string entryText;
  std::vector<Page> entryPages;
  std::vector<int> entryOff;   // each page's place in the scroll
  int entryH = 0, scroll = 0;
  char entryKey[48];

  // --- pages, autosave and the ruler ---

  void show(uint32_t start, bool rulerLast = false) {
    layout.page(start, page);
    nSent = readerPrefs.ruler == RULER_SENTENCES ? layout.sentences(page, sent, 80) : 0;
    ruler = -1;
    if (rulerLast) ruler = units() - 1;
    nW = mode == PICK ? layout.words(page, wS, wE, MAX_WORDS) : 0;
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
  int units() const {   // what the ruler steps through on this page
    if (page.picture >= 0) return 0;
    if (readerPrefs.ruler == RULER_SENTENCES) return nSent;
    return page.n;
  }
  void next(bool withRuler) {
    if (page.end >= book.textLen) {
      ending = finishedNow = true;
      if (reward == -2) {   // the first time this visit: the finish reward (docs/ereader.md §8)
        readingInput(page.start, 100);
        reward = readingFinished(openId, book.words);
        if (reward > 0) soundPlay(SFX_COIN);
      }
      return;
    }
    show(page.end);
    if (withRuler && units() > 0) ruler = 0;
  }
  void prev(bool withRuler) {
    if (page.start == 0) { ruler = -1; return; }
    show(layout.prevStart(page.start), withRuler);
  }
  void rulerForward() {
    int n = units();
    if (n > 0 && ruler < n - 1) { ruler++; if (skipBreak(1)) return; return; }
    next(true);
  }
  void rulerBack() {
    if (ruler > 0) { ruler--; skipBreak(-1); return; }
    prev(true);
  }
  bool skipBreak(int dir) {   // lines mode: the scene-break ornament isn't a line to read
    if (readerPrefs.ruler != RULER_LINES || ruler < 0 || ruler >= page.n) return false;
    if (page.line[ruler].kind != LN_BREAK) return false;
    if (dir > 0) { if (ruler + 1 < page.n) ruler++; else next(true); }
    else { if (ruler > 0) ruler--; else prev(true); }
    return true;
  }

  bool readEvent(Ev e) {
    switch (e) {
      case EV_B: next(false); return true;
      case EV_A: prev(false); if (page.start == 0) ruler = -1; return true;
      case EV_CW: rulerForward(); return true;
      case EV_CCW: rulerBack(); return true;
      case EV_CLICK: openMenu(); return true;
      case EV_LONG_CLICK: return true;
      case EV_ZOOM_OUT: case EV_ZOOM_STEP_OUT: app_pop(); return true;   // hold + turn back: close
      default: return false;
    }
  }

  // --- the menu and its lists (docs/ereader.md §6.3) ---

  enum MenuItem : uint8_t { M_DICT, M_HIGHLIGHT, M_MARK, M_RULER, M_MARKS, M_CHAPTERS, M_PERCENT, M_FONT, M_SIZE, M_LAYOUT, M_COLOURS,
                            M_SIDEWAYS, M_FOCUS, M_INFO, M_CLOSE, M_COUNT };
  ListKind kind = L_CHAPTERS;
  int sel = 0, top = 0, count = 0;
  char title[32];
  std::vector<std::string> items;
  std::vector<int> sizes;         // L_SIZE
  std::vector<std::string> faces; // L_FONT
  int percent = 0;
  int colourIx = 0, field = 0;    // the custom editor: which colour, which field (0 swatches, 1 R, 2 G, 3 B)
  int swatch = 0;
  uint16_t before = 0;            // the colour as it was (A puts it back)
  int confirmIx = -1;
  Mode confirmFrom = LIST;
  std::vector<int> listRef;       // L_MARKS: >= 0 a bookmark, < 0 the highlight -1 - n

  void openMenu() {
    mode = MENU;
    snprintf(title, sizeof title, "%s", "Reader");
    fillMenu();
    sel = 0; top = 0;
  }
  void fillMenu() {
    items.clear();
    char b[64];
    items.push_back("Dictionary");
    items.push_back("Highlighter");
    bool marked = notes.markOn(page.start, page.end) >= 0;
    items.push_back(marked ? "Remove bookmark" : "Bookmark this page");
    items.push_back(readerPrefs.ruler == RULER_LINES ? "Reading ruler: Lines" : "Reading ruler: Sentences");
    items.push_back("Bookmarks & highlights");
    items.push_back("Chapters");
    items.push_back("Go to %");
    snprintf(b, sizeof b, "Font: %s", faceName(readerPrefs.face));
    items.push_back(b);
    snprintf(b, sizeof b, "Size: %d px", fonts.px);
    items.push_back(b);
    items.push_back("Layout");
    snprintf(b, sizeof b, "Colours: %s", readerTheme().name);
    items.push_back(b);
    items.push_back(readerPrefs.sideways ? "Wide pictures: sideways" : "Wide pictures: as they are");
    items.push_back(readerPrefs.focus ? "Counts as Focus: on" : "Counts as Focus: off");
    items.push_back("Book info");
    items.push_back("Close book");
    count = items.size();
  }
  static const char *faceName(const char *f) { return readerFaceName(f); }

  bool menuEvent(Ev e) {
    if (e == EV_A) { mode = READ; return true; }
    if (e == EV_ZOOM_OUT || e == EV_ZOOM_STEP_OUT) { mode = READ; return true; }
    if (moveSel(e)) return true;
    if (e != EV_CLICK) return true;
    switch (sel) {
      case M_DICT:
        if (!dict.ok() && !dict.open()) { say("The dictionary isn't on the card yet.\nIt comes with the next sync."); break; }
        startPick(P_DICT);
        break;
      case M_HIGHLIGHT: startPick(P_HL_START); break;
      case M_MARK: toggleMark(); mode = READ; break;
      case M_RULER:
        readerPrefs.ruler ^= 1;
        readerPrefsSave();
        nSent = readerPrefs.ruler == RULER_SENTENCES ? layout.sentences(page, sent, 80) : 0;
        ruler = -1;
        fillMenu();
        break;
      case M_MARKS: openList(L_MARKS); break;
      case M_CHAPTERS: openList(L_CHAPTERS); break;
      case M_PERCENT: mode = PERCENT; percent = book.textLen ? (int)((uint64_t)page.start * 100 / book.textLen) : 0; break;
      case M_FONT: openList(L_FONT); break;
      case M_SIZE: openList(L_SIZE); break;
      case M_LAYOUT: openList(L_LAYOUT); break;
      case M_COLOURS: openList(L_COLOURS); break;
      case M_SIDEWAYS: readerPrefs.sideways = !readerPrefs.sideways; readerPrefsSave(); fillMenu(); break;
      case M_FOCUS: readerPrefs.focus = !readerPrefs.focus; readerPrefsSave(); fillMenu(); break;
      case M_INFO: mode = INFO; break;
      case M_CLOSE: app_pop(); break;
    }
    return true;
  }
  bool moveSel(Ev e) {
    if (e == EV_CW && sel < count - 1) { sel++; return true; }
    if (e == EV_CCW && sel > 0) { sel--; return true; }
    return e == EV_CW || e == EV_CCW;
  }

  void toggleMark() {
    int at = notes.markOn(page.start, page.end);
    if (at >= 0) {
      notes.marks.erase(notes.marks.begin() + at);
      say("Bookmark removed");
    } else {
      Bookmark b;
      memset(&b, 0, sizeof b);
      b.pos = page.start;
      book.anchor(page.start, b.anchor);
      nowStamp(b.created);
      notes.addMark(b);
      say("Bookmarked");
    }
    notes.save(openId);
  }

  int nearestSize(const char *face, int want) { return readerNearestSize(face, want); }
  bool hasSize(const char *face, int s) { return readerHasSize(face, s); }

  void openList(ListKind k) {
    kind = k;
    mode = LIST;
    items.clear();
    sel = 0; top = 0;
    char b[96];
    switch (k) {
      case L_CHAPTERS:
        snprintf(title, sizeof title, "Chapters");
        for (int i = 0; i < book.chapters(); i++) {
          const TbkChapter &c = book.chapter(i);
          if (c.title[0]) items.push_back(c.title);
          else { snprintf(b, sizeof b, "Chapter %d", i + 1); items.push_back(b); }
        }
        sel = book.chapterAt(page.start);
        break;
      case L_MARKS:
        snprintf(title, sizeof title, "Bookmarks & highlights");
        listRef.clear();
        // both lists are in book order: merge them
        for (size_t m = 0, h = 0; m < notes.marks.size() || h < notes.highlights.size();) {
          bool mark = h >= notes.highlights.size() || (m < notes.marks.size() && notes.marks[m].pos <= notes.highlights[h].start);
          char words[34];
          if (mark) {
            const Bookmark &k = notes.marks[m];
            cleanAnchor(k.anchor, words, sizeof words);
            snprintf(b, sizeof b, "Ch %d \xC2\xB7 %u%% \xC2\xB7 %s", book.chapterAt(k.pos) + 1,
                     (unsigned)((uint64_t)k.pos * 100 / (book.textLen ? book.textLen : 1)), words);
            listRef.push_back(m++);
          } else {
            cleanAnchor(notes.highlights[h].text.substr(0, 40).c_str(), words, sizeof words);
            snprintf(b, sizeof b, "\xE2\x80\x9C%s\xE2\x80\xA6", words);
            listRef.push_back(-1 - (int)h++);
          }
          items.push_back(b);
        }
        if (items.empty()) { say("No bookmarks or highlights yet"); mode = MENU; return; }
        break;
      case L_FONT:
        snprintf(title, sizeof title, "Font");
        readerFaces(faces);
        for (auto &f : faces) {
          items.push_back(faceName(f.c_str()));
          if (f == readerPrefs.face) sel = items.size() - 1;
        }
        break;
      case L_SIZE:
        snprintf(title, sizeof title, "Size");
        sizes.clear();
        for (int s = 10; s <= 40; s++)
          if (hasSize(readerPrefs.face, s)) {
            sizes.push_back(s);
            snprintf(b, sizeof b, "%d px", s);
            items.push_back(b);
            if (s == fonts.px) sel = items.size() - 1;
          }
        break;
      case L_LAYOUT: snprintf(title, sizeof title, "Layout"); fillLayout(); break;
      case L_COLOURS:
        snprintf(title, sizeof title, "Colours");
        for (int i = 0; i < THEME_PRESETS; i++) items.push_back(READER_THEMES[i].name);
        items.push_back("Custom");
        items.push_back("Edit custom colours");
        sel = readerPrefs.theme == THEME_CUSTOM && readerPrefs.customSet ? THEME_PRESETS : readerPrefs.theme;
        break;
      case L_CUSTOM:
        snprintf(title, sizeof title, "Custom colours");
        for (int i = 0; i < 6; i++) items.push_back(COLOUR_NAMES[i]);
        break;
    }
    count = items.size();
    if (sel >= count) sel = 0;
  }
  void fillLayout() {
    items.clear();
    char b[48];
    const ReaderLayout &l = readerPrefs.layout;
    snprintf(b, sizeof b, "Side margins: %d px", l.margin); items.push_back(b);
    snprintf(b, sizeof b, "Line spacing: %d.%d", l.spacing10 / 10, l.spacing10 % 10); items.push_back(b);
    items.push_back(l.indent ? "Indent paragraphs: on" : "Indent paragraphs: off");
    items.push_back(l.paraSpace ? "Space between paragraphs: on" : "Space between paragraphs: off");
    count = items.size();
  }
  static void cleanAnchor(const char *a, char *out, size_t n) {   // the anchor as plain words
    size_t k = 0;
    for (; *a && k + 1 < n; a++) {
      unsigned char c = *a;
      if (c == '\n') { if (k && out[k - 1] != ' ') out[k++] = ' '; continue; }
      if (c < 0x20) continue;
      out[k++] = c;
    }
    while (k && ((unsigned char)out[k - 1] & 0xC0) == 0x80) k--;   // a cut character at the end
    if (k && ((unsigned char)out[k - 1] & 0x80)) k--;
    out[k] = 0;
  }

  bool listEvent(Ev e) {
    if (e == EV_A || e == EV_ZOOM_OUT || e == EV_ZOOM_STEP_OUT) {
      if (kind == L_CUSTOM) { openList(L_COLOURS); return true; }
      mode = MENU; fillMenu(); sel = menuSelFor(kind); return true;
    }
    if (moveSel(e)) return true;
    if (e == EV_LONG_CLICK && kind == L_MARKS) { confirmIx = listRef[sel]; confirmFrom = LIST; mode = CONFIRM; return true; }
    if (e != EV_CLICK && e != EV_LONG_CLICK) return true;
    switch (kind) {
      case L_CHAPTERS: jump(book.chapter(sel).start); break;
      case L_MARKS: jump(listRef[sel] >= 0 ? notes.marks[listRef[sel]].pos : notes.highlights[-1 - listRef[sel]].start); break;
      case L_FONT: {
        const std::string &f = faces[sel];
        int sz = hasSize(f.c_str(), readerPrefs.size) ? readerPrefs.size : nearestSize(f.c_str(), readerPrefs.size);
        if (!hasSize(f.c_str(), sz)) { say("That font has no sizes on the card"); break; }
        snprintf(readerPrefs.face, sizeof readerPrefs.face, "%s", f.c_str());
        readerPrefs.size = sz;
        relayout();
        mode = MENU; fillMenu(); sel = M_FONT;
        break;
      }
      case L_SIZE: readerPrefs.size = sizes[sel]; relayout(); break;   // stays, to try another
      case L_LAYOUT: {
        ReaderLayout &l = readerPrefs.layout;
        if (sel == 0) {
          int i = 0;
          while (i < (int)sizeof MARGINS - 1 && MARGINS[i] <= l.margin) i++;
          l.margin = MARGINS[i] > l.margin ? MARGINS[i] : MARGINS[0];
        } else if (sel == 1) l.spacing10 = l.spacing10 >= 18 ? 10 : l.spacing10 + 1;
        else if (sel == 2) l.indent = !l.indent;
        else l.paraSpace = !l.paraSpace;
        relayout();
        fillLayout();
        break;
      }
      case L_COLOURS:
        if (sel < THEME_PRESETS) readerPrefs.theme = sel;
        else {
          if (!readerPrefs.customSet) startCustom();
          readerPrefs.theme = THEME_CUSTOM;
          if (sel == THEME_PRESETS + 1) { readerPrefsSave(); openList(L_CUSTOM); return true; }
        }
        readerPrefsSave();
        break;
      case L_CUSTOM:
        colourIx = sel; field = 0; swatch = 0;
        before = readerPrefs.custom[colourIx];
        mode = COLOUR;
        break;
    }
    return true;
  }
  int menuSelFor(ListKind k) {
    switch (k) {
      case L_CHAPTERS: return M_CHAPTERS;
      case L_MARKS: return M_MARKS;
      case L_FONT: return M_FONT;
      case L_SIZE: return M_SIZE;
      case L_LAYOUT: return M_LAYOUT;
      default: return M_COLOURS;
    }
  }
  void startCustom() {   // the custom colours start as the theme in use
    const ReaderTheme &t = readerTheme();
    uint16_t c[6] = {t.text, t.bg, t.highlight, t.ruler, t.cursor, t.pictureBg};
    memcpy(readerPrefs.custom, c, sizeof c);
    readerPrefs.customSet = true;
  }
  void jump(uint32_t pos) {
    show(layout.pageStart(pos));
    mode = READ;
  }
  void relayout() {   // the font, size or layout changed: the same place, laid out again
    uint32_t at = page.start;
    fonts.load(readerPrefs.face, readerPrefs.size);
    layout.setup(&book, &fonts, readerPrefs.layout);
    show(layout.pageStart(at));
    readerPrefsSave();
  }

  void confirmYes() {
    if (confirmFrom == READ) {   // "Remove this highlight?" from the highlighter
      if (confirmIx >= 0 && confirmIx < (int)notes.highlights.size()) {
        notes.highlights.erase(notes.highlights.begin() + confirmIx);
        notes.save(openId);
        say("Highlight removed");
      }
      mode = READ;
      return;
    }
    if (confirmIx >= 0 && confirmIx < (int)notes.marks.size()) {
      notes.marks.erase(notes.marks.begin() + confirmIx);
      notes.save(openId);
      say("Bookmark deleted");
    } else if (confirmIx < 0 && -1 - confirmIx < (int)notes.highlights.size()) {
      notes.highlights.erase(notes.highlights.begin() + (-1 - confirmIx));
      notes.save(openId);
      say("Highlight deleted");
    }
    if (notes.marks.empty() && notes.highlights.empty()) { mode = MENU; fillMenu(); sel = M_MARKS; }
    else { int keep = sel; openList(L_MARKS); sel = keep < count ? keep : count - 1; }
  }

  // --- word picking: the dictionary (docs/ereader.md §6.4) and the highlighter (§6.5) ---

  void startPick(Pick p) {
    mode = PICK;
    pick = p;
    ruler = -1;
    nW = layout.words(page, wS, wE, MAX_WORDS);
    wIdx = 0;
    if (!nW) stepWord(1);
  }
  void stepWord(int d) {
    if (d > 0) {
      if (wIdx < nW - 1) { wIdx++; return; }
      uint32_t at = page.start;
      do {   // the next page with words on it
        if (page.end >= book.textLen) { show(at); wIdx = nW - 1; return; }
        show(page.end);
      } while (!nW);
      wIdx = 0;
    } else {
      if (pick == P_HL_END && nW && wS[wIdx] <= selStart) return;   // not before the start
      if (wIdx > 0) { wIdx--; return; }
      uint32_t at = page.start;
      do {
        if (page.start == 0) { show(at); wIdx = 0; return; }
        show(layout.prevStart(page.start));
      } while (!nW);
      wIdx = nW - 1;
    }
  }
  bool pickEvent(Ev e) {
    switch (e) {
      case EV_CW: stepWord(1); return true;
      case EV_CCW: stepWord(-1); return true;
      case EV_A: case EV_ZOOM_OUT: case EV_ZOOM_STEP_OUT: mode = READ; return true;
      case EV_CLICK: break;
      default: return true;
    }
    if (!nW) return true;
    if (pick == P_DICT) { lookUp(); return true; }
    if (pick == P_HL_START) {
      int h = notes.highlightAt(wS[wIdx]);
      if (h >= 0) { confirmIx = h; confirmFrom = READ; mode = CONFIRM; return true; }
      selStart = wS[wIdx];
      pick = P_HL_END;
      return true;
    }
    Highlight h;   // P_HL_END: keep it
    h.start = selStart;
    h.end = wE[wIdx];
    h.text = plainText(h.start, h.end, 2000);
    nowStamp(h.created);
    notes.addHighlight(h);
    notes.save(openId);
    mode = READ;
    say("Highlighted");
    return true;
  }
  std::string plainText(uint32_t a, uint32_t b, size_t max) {   // the text without its codes
    std::string out;
    for (uint32_t pos = a; pos < b && out.size() < max;) {
      int avail = 0;
      const char *t = book.text(pos, 2048, &avail);
      if (!t) break;
      int n = avail < (int)(b - pos) ? avail : (int)(b - pos);
      if (n > 2048) n = 2048;
      for (int i = 0; i < n && out.size() < max; i++) {
        uint8_t c = t[i];
        if (c == '\n') { if (!out.empty() && out.back() != ' ') out += ' '; }
        else if (c >= 0x20) out += (char)c;
      }
      pos += n;
    }
    size_t k = out.size();   // don't end in half a character
    if (k == max) { while (k && ((uint8_t)out[k - 1] & 0xC0) == 0x80) k--; if (k && ((uint8_t)out[k - 1] & 0x80)) k--; out.resize(k); }
    return out;
  }

  void lookUp() {
    int avail = 0;
    const char *w = book.text(wS[wIdx], wE[wIdx] - wS[wIdx], &avail);
    if (!w) return;
    std::string found;
    if (!dict.lookup(w, wE[wIdx] - wS[wIdx], found, entryKey, sizeof entryKey)) {
      char m[64];
      snprintf(m, sizeof m, "No entry for \xE2\x80\x98%s\xE2\x80\x99", entryKey);
      say(m);
      return;
    }
    openEntry(found);
  }
  void openEntry(std::string &text) {
    closeEntry();
    entryText.swap(text);
    entryBook.openText(entryText.data(), entryText.size());
    ReaderLayout l = readerPrefs.layout;
    l.indent = false;
    l.paraSpace = false;
    entryLayout.setup(&entryBook, &fonts, l);
    const Tfn &f = fonts.style(TFN_R);
    int lh = (f.line * l.spacing10 + 5) / 10;
    int off = 0;
    for (uint32_t at = 0; at < entryBook.textLen && entryPages.size() < 200;) {
      entryPages.emplace_back();
      Page &p = entryPages.back();
      entryLayout.page(at, p);
      if (p.end <= at) { entryPages.pop_back(); break; }
      if (entryOff.size() && p.n) off = entryOff.back() + entryPages[entryPages.size() - 2].line[entryPages[entryPages.size() - 2].n - 1].y + lh - p.line[0].y;
      entryOff.push_back(off);
      at = p.end;
    }
    entryH = 0;
    if (entryPages.size()) {
      const Page &p = entryPages.back();
      entryH = entryOff.back() + (p.n ? p.line[p.n - 1].y + f.descent : 0) + Layout::TOP;
    }
    scroll = 0;
    mode = ENTRY;
  }
  void closeEntry() {
    entryBook.close();
    entryPages.clear();
    entryOff.clear();
    std::string().swap(entryText);
  }
  bool entryEvent(Ev e) {
    const Tfn &f = fonts.style(TFN_R);
    int step = 3 * f.line, maxScroll = entryH - (SCREEN_H - Layout::FOOTER);
    if (maxScroll < 0) maxScroll = 0;
    if (e == EV_CW) scroll = scroll + step > maxScroll ? maxScroll : scroll + step;
    else if (e == EV_CCW) scroll = scroll > step ? scroll - step : 0;
    else if (e == EV_CLICK || e == EV_ZOOM_OUT || e == EV_ZOOM_STEP_OUT) { closeEntry(); mode = READ; }
    else if (e == EV_A) { closeEntry(); mode = PICK; }
    return true;
  }

  bool percentEvent(Ev e) {
    if (e == EV_CW && percent < 100) percent++;
    else if (e == EV_CCW && percent > 0) percent--;
    else if (e == EV_A) mode = MENU;
    else if (e == EV_CLICK) jump(percent >= 100 ? book.textLen - 1 : (uint32_t)((uint64_t)book.textLen * percent / 100));
    return true;
  }

  // The custom colour editor: 16 swatches first, then red, green and blue (0-31, 0-63, 0-31).
  // Turn = change, click = the next field, long click = keep it, A = put it back.
  bool colourEvent(Ev e) {
    uint16_t &c = readerPrefs.custom[colourIx];
    int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
    int d = e == EV_CW ? 1 : e == EV_CCW ? -1 : 0;
    if (d) {
      if (field == 0) { swatch = (swatch + d + 16) % 16; c = SWATCHES[swatch]; }
      else if (field == 1) { r = (r + d + 32) % 32; c = r << 11 | g << 5 | b; }
      else if (field == 2) { g = (g + d + 64) % 64; c = r << 11 | g << 5 | b; }
      else { b = (b + d + 32) % 32; c = r << 11 | g << 5 | b; }
    } else if (e == EV_CLICK) field = (field + 1) % 4;
    else if (e == EV_LONG_CLICK) { readerPrefsSave(); mode = LIST; say("Colour kept"); }
    else if (e == EV_A) { c = before; mode = LIST; }
    return true;
  }

  // --- drawing ---

  const Tfn &ui() const { return footer.ok() ? footer : fonts.style(TFN_R); }

  void drawHighlights(Canvas &g, const ReaderTheme &t) {
    for (auto &h : notes.highlights) {
      if (h.start >= page.end) break;
      if (h.end > page.start) layout.tint(g, page, h.start, h.end, t.highlight);
    }
    if (mode == PICK && pick == P_HL_END && nW) layout.tint(g, page, selStart, wE[wIdx], t.highlight);
  }

  // The word cursor: a box in the cursor colour around the word
  void drawCursor(Canvas &g, const ReaderTheme &t) {
    if (!nW || wIdx >= nW) return;
    uint32_t a = wS[wIdx], b = wE[wIdx];
    for (int i = 0; i < page.n; i++) {
      const PageLine &L = page.line[i];
      if (L.kind == LN_BREAK || L.end <= a || L.start >= b) continue;
      int x0 = layout.xAt(L, a > L.start ? a : L.start), x1 = layout.xAt(L, b < L.end ? b : L.end);
      int top, h;
      layout.band(L, top, h);
      g.drawRect(x0 - 3, top, x1 - x0 + 6, h, t.cursor);
      g.drawRect(x0 - 2, top + 1, x1 - x0 + 4, h - 2, t.cursor);
    }
  }

  void drawEntry(Canvas &g, const ReaderTheme &t) {
    g.fillScreen(t.bg);
    int view = SCREEN_H - Layout::FOOTER;
    for (size_t i = 0; i < entryPages.size(); i++) {
      int dy = entryOff[i] - scroll;
      if (dy > view || dy + SCREEN_H < 0) continue;
      entryLayout.draw(g, entryPages[i], t, dy);
    }
    g.fillRect(0, view, SCREEN_W, Layout::FOOTER, t.bg);
    const Tfn &f = ui();
    uint16_t c = rgb565Mix(t.bg, t.text, 9);
    text(g, 6, SCREEN_H - 5, "click: back to the book   A: new word", c);
    if (entryH > view) {   // where in the entry
      int bar = view * view / entryH, by = (view - bar) * scroll / (entryH - view);
      g.fillRect(SCREEN_W - 3, by, 2, bar, rgb565Mix(t.bg, t.text, 6));
    }
    (void)f;
  }

  void drawRuler(Canvas &g, const ReaderTheme &t) {
    if (ruler < 0 || mode == COLOUR) return;
    if (readerPrefs.ruler == RULER_SENTENCES) {
      if (ruler < nSent) layout.tint(g, page, sent[ruler], sent[ruler + 1], t.ruler);
      return;
    }
    if (ruler >= page.n) return;
    int y, h;
    layout.band(page.line[ruler], y, h);
    g.fillRect(0, y, SCREEN_W, h, t.ruler);
  }

  void drawRibbon(Canvas &g, const ReaderTheme &t) {
    int x = SCREEN_W - 18;
    g.fillRect(x, 0, 10, 14, t.cursor);
    g.fillTriangle(x, 14, x + 9, 14, x + 5, 9, t.bg);
  }

  void drawFooter(Canvas &g, const ReaderTheme &t) {
    const Tfn &f = ui();
    uint16_t c = rgb565Mix(t.bg, t.text, 9);
    char left[48], right[8] = "";
    int ch = book.chapterAt(page.start);
    unsigned pct = book.textLen ? (unsigned)((uint64_t)page.start * 100 / book.textLen) : 0;
    snprintf(left, sizeof left, "Ch %d \xC2\xB7 %u%%", ch + 1, pct);
    if (mode == PICK)
      snprintf(left, sizeof left, "%s", pick == P_DICT ? "Dictionary: pick a word" : pick == P_HL_START ? "Highlight: the first word" : "Highlight: the last word");
    int y = SCREEN_H - 5;
    int m = readerPrefs.layout.margin < 6 ? 6 : readerPrefs.layout.margin;
    tfnDraw(g, f, m * 16, y, left, strlen(left), c);
    if (app_time_ok()) {
      const DateTime &n = app_now();
      int h = n.h % 12 ? n.h % 12 : 12;
      snprintf(right, sizeof right, "%d:%02d", h, n.mi);
      int w = f.width16(right, strlen(right));
      tfnDraw(g, f, (SCREEN_W - m) * 16 - w, y, right, strlen(right), c);
    }
  }

  // A panel on the lower part of the screen, so the page above shows the changes as they're made
  void panel(Canvas &g, const ReaderTheme &t, int y0) {
    uint16_t bg = rgb565Mix(t.bg, t.text, 1);
    g.fillRoundRect(4, y0, SCREEN_W - 8, SCREEN_H - y0 - 4, 8, bg);
    g.drawRoundRect(4, y0, SCREEN_W - 8, SCREEN_H - y0 - 4, 8, rgb565Mix(t.bg, t.text, 5));
  }
  void text(Canvas &g, int x, int y, const char *s, uint16_t c, int maxW = SCREEN_W) {
    const Tfn &f = ui();
    int n = strlen(s);
    while (n > 0 && f.width16(s, n) > (maxW - x) * 16) {   // too long: cut it (at a character)
      n--;
      while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    }
    tfnDraw(g, f, x * 16, y, s, n, c);
  }

  void drawList(Canvas &g, const ReaderTheme &t) {
    const Tfn &f = ui();
    int row = f.line + 6, rows = count < 8 ? (count < 3 ? 3 : count) : 8;
    int y0 = SCREEN_H - 4 - (rows + 1) * row - 10;
    panel(g, t, y0);
    const char *head = mode == MENU ? book.title : title;
    text(g, 14, y0 + 6 + f.ascent, head, rgb565Mix(t.bg, t.text, 9), SCREEN_W - 14);
    if (sel < top) top = sel;
    if (sel >= top + rows) top = sel - rows + 1;
    for (int i = 0; i < rows && top + i < count; i++) {
      int y = y0 + 8 + row * (i + 1);
      bool on = top + i == sel;
      if (on) {
        g.fillRect(8, y, SCREEN_W - 16, row, t.ruler);
        g.fillRect(8, y, 3, row, t.cursor);
      }
      bool current = (kind == L_COLOURS && mode == LIST && top + i == (readerPrefs.theme == THEME_CUSTOM ? THEME_PRESETS : readerPrefs.theme));
      if (mode == LIST && kind == L_CUSTOM) {
        g.fillRect(SCREEN_W - 34, y + 3, 18, row - 6, readerPrefs.custom[top + i]);
        g.drawRect(SCREEN_W - 34, y + 3, 18, row - 6, t.text);
      }
      text(g, 16, y + 3 + f.ascent, items[top + i].c_str(), t.text, SCREEN_W - (kind == L_CUSTOM ? 40 : 14));
      if (current) text(g, SCREEN_W - 26, y + 3 + f.ascent, "\xE2\x80\xA2", t.cursor);   // a dot by the one in use
    }
    if (count > rows) {   // where in the list
      int h = rows * row, bar = h * rows / count, by = y0 + 8 + row + (h - bar) * top / (count - rows);
      g.fillRect(SCREEN_W - 9, by, 2, bar, rgb565Mix(t.bg, t.text, 6));
    }
  }

  void drawConfirm(Canvas &g, const ReaderTheme &t) {
    const Tfn &f = ui();
    int y = 120;
    g.fillRoundRect(20, y, SCREEN_W - 40, f.line * 2 + 24, 8, t.text);
    text(g, 32, y + 8 + f.ascent, confirmFrom == READ ? "Remove this highlight?" : confirmIx >= 0 ? "Delete this bookmark?" : "Delete this highlight?", t.bg);
    text(g, 32, y + 14 + f.line + f.ascent, "click = yes   A = no", rgb565Mix(t.text, t.bg, 11));
  }

  void drawPercent(Canvas &g, const ReaderTheme &t) {
    const Tfn &f = ui(), &big = fonts.style(TFN_B);
    int y0 = SCREEN_H - 110;
    panel(g, t, y0);
    text(g, 14, y0 + 8 + f.ascent, "Go to", rgb565Mix(t.bg, t.text, 9));
    char b[16];
    snprintf(b, sizeof b, "%d%%", percent);
    tfnDraw(g, big, (SCREEN_W * 16 - big.width16(b, strlen(b))) / 2, y0 + 50, b, strlen(b), t.text);
    int x0 = 20, w = SCREEN_W - 40, y = y0 + 64;
    g.fillRect(x0, y, w, 6, t.ruler);
    g.fillRect(x0, y, w * percent / 100, 6, t.cursor);
    text(g, 14, SCREEN_H - 12, "turn, then click", rgb565Mix(t.bg, t.text, 7));
  }

  void drawInfo(Canvas &g, const ReaderTheme &t) {
    const Tfn &f = ui();
    int y0 = SCREEN_H - 150;
    panel(g, t, y0);
    char b[128];
    int y = y0 + 8 + f.ascent, step = f.line + 4;
    text(g, 14, y, book.title, t.text, SCREEN_W - 12); y += step;
    text(g, 14, y, book.author, rgb565Mix(t.bg, t.text, 10), SCREEN_W - 12); y += step + 4;
    unsigned mins = (book.words + 125) / 250;   // at 250 words a minute
    if (mins < 60) snprintf(b, sizeof b, "%u words \xC2\xB7 about %u min", (unsigned)book.words, mins ? mins : 1);
    else snprintf(b, sizeof b, "%u words \xC2\xB7 about %u h", (unsigned)book.words, (mins + 30) / 60);
    text(g, 14, y, b, t.text); y += step;
    snprintf(b, sizeof b, "%u%% read \xC2\xB7 chapter %d of %d", (unsigned)((uint64_t)page.start * 100 / book.textLen),
             book.chapterAt(page.start) + 1, book.chapters());
    text(g, 14, y, b, t.text); y += step;
    snprintf(b, sizeof b, "%d bookmarks \xC2\xB7 %d highlights", (int)notes.marks.size(), (int)notes.highlights.size());
    text(g, 14, y, b, t.text);
  }

  void drawColour(Canvas &g, const ReaderTheme &t) {
    const Tfn &f = ui();
    int y0 = SCREEN_H - 168;
    panel(g, t, y0);
    uint16_t c = readerPrefs.custom[colourIx];
    char b[64];
    snprintf(b, sizeof b, "%s", COLOUR_NAMES[colourIx]);
    text(g, 14, y0 + 8 + f.ascent, b, rgb565Mix(t.bg, t.text, 9));
    // the swatches
    int sy = y0 + 30;
    for (int i = 0; i < 16; i++) {
      int x = 14 + i * 13;
      g.fillRect(x, sy, 11, 14, SWATCHES[i]);
      g.drawRect(x, sy, 11, 14, field == 0 && i == swatch ? t.cursor : rgb565Mix(t.bg, t.text, 4));
      if (field == 0 && i == swatch) g.drawRect(x - 1, sy - 1, 13, 16, t.cursor);
    }
    // the channels
    int vals[3] = {c >> 11, (c >> 5) & 63, c & 31}, maxv[3] = {31, 63, 31};
    const char *nm[3] = {"R", "G", "B"};
    for (int i = 0; i < 3; i++) {
      int y = sy + 24 + i * 20;
      if (field == i + 1) g.fillRect(8, y - 2, SCREEN_W - 16, 18, t.ruler);
      snprintf(b, sizeof b, "%s %d", nm[i], vals[i]);
      text(g, 16, y + f.ascent - 1, b, t.text);
      g.fillRect(70, y + 5, 120, 4, rgb565Mix(t.bg, t.text, 3));
      g.fillRect(70, y + 5, 120 * vals[i] / maxv[i], 4, t.cursor);
    }
    g.fillRect(SCREEN_W - 40, sy + 24, 24, 56, c);
    g.drawRect(SCREEN_W - 40, sy + 24, 24, 56, t.text);
    // the preview: text on the background with a highlighted word
    const uint16_t *k = readerPrefs.custom;
    int py = sy + 88;
    g.fillRect(14, py, SCREEN_W - 28, f.line + 8, k[1]);
    const char *w1 = "Text with a ", *w2 = "highlighted", *w3 = " word";
    int x16 = 20 * 16, by = py + 4 + f.ascent;
    x16 = tfnDraw(g, f, x16, by, w1, strlen(w1), k[0]);
    int hw = f.width16(w2, strlen(w2));
    g.fillRect(x16 / 16 - 1, py + 3, hw / 16 + 2, f.line + 2, k[2]);
    x16 = tfnDraw(g, f, x16, by, w2, strlen(w2), k[0]);
    tfnDraw(g, f, x16, by, w3, strlen(w3), k[0]);
    text(g, 14, SCREEN_H - 12, "click: next  hold: keep  A: undo", rgb565Mix(t.bg, t.text, 7));
  }

  void say(const char *m) {
    snprintf(msg, sizeof msg, "%s", m);
    msgUntil = hal_millis() + (strchr(m, '\n') ? 3000 : 1800);
  }
  void drawMsg(Canvas &g, const ReaderTheme &t) {
    const Tfn &f = ui();
    const char *nl = strchr(msg, '\n');   // one line or two
    int n1 = nl ? nl - msg : strlen(msg), n2 = nl ? strlen(nl + 1) : 0;
    int w1 = f.width16(msg, n1), w2 = nl ? f.width16(nl + 1, n2) : 0;
    int w = (w1 > w2 ? w1 : w2) / 16 + 20, lines = nl ? 2 : 1;
    int x = (SCREEN_W - w) / 2, y = 40;
    g.fillRoundRect(x, y, w, f.line * lines + 10, 6, t.text);
    tfnDraw(g, f, (SCREEN_W * 16 - w1) / 2, y + 5 + f.ascent, msg, n1, t.bg);
    if (nl) tfnDraw(g, f, (SCREEN_W * 16 - w2) / 2, y + 5 + f.line + f.ascent, nl + 1, n2, t.bg);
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
    const Tfn &f = footer.ok() ? footer : i;
    if (reward > 0) snprintf(line, sizeof line, "+%d coins", reward);
    else if (reward == 0) snprintf(line, sizeof line, "No coins this time: that was quicker than reading pace");
    else line[0] = 0;
    if (line[0]) {
      w = f.width16(line, strlen(line));
      if (w > (SCREEN_W - 20) * 16) { snprintf(line, sizeof line, "No coins: too quick"); w = f.width16(line, strlen(line)); }
      tfnDraw(g, f, (SCREEN_W * 16 - w) / 2, 200, line, strlen(line), reward > 0 ? RGB565(214, 160, 30) : rgb565Mix(t.bg, t.text, 9));
    }
  }
};

static ReaderScreen readerScreen;
Screen *scrReader = &readerScreen;
const Page &readerPage() { return readerScreen.current(); }
int readerRuler() { return readerScreen.rulerAt(); }
const char *readerMode() { return readerScreen.modeName(); }

// ---------------------------------------------------------------------------------------------
// My Books (docs/ereader.md §7): the books on the Tama, the one read last first.
//   turn = move   click = read it   long click = return it (step 9)   A = back
//   The last row, "+ Borrow a book", opens Browse (step 8).

struct ShelfBook {
  char id[13];
  char title[96], author[64];
  int percent;                    // -1: never opened
  bool finished;
  char lastRead[20];
  std::vector<uint16_t> thumb;    // up to 60 x 90
  int tw = 0, th = 0;
};

// A cover made small: box-averaged into at most w x h, its shape kept
static void shrinkCover(const uint16_t *px, int cw, int ch, int w, int h, ShelfBook &b) {
  int tw = w, th = ch * w / cw;
  if (th > h) { th = h; tw = cw * h / ch; }
  if (tw < 1 || th < 1) return;
  b.thumb.assign(tw * th, 0);
  b.tw = tw;
  b.th = th;
  for (int y = 0; y < th; y++)
    for (int x = 0; x < tw; x++) {
      int x0 = x * cw / tw, x1 = (x + 1) * cw / tw, y0 = y * ch / th, y1 = (y + 1) * ch / th;
      if (x1 <= x0) x1 = x0 + 1;
      if (y1 <= y0) y1 = y0 + 1;
      uint32_t r = 0, g = 0, bl = 0, n = 0;
      for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
          uint16_t c = px[yy * cw + xx];
          r += c >> 11; g += (c >> 5) & 63; bl += c & 31; n++;
        }
      b.thumb[y * tw + x] = (uint16_t)((r / n) << 11 | (g / n) << 5 | (bl / n));
    }
}

class MyBooksScreen : public Screen {
 public:
  MyBooksScreen() : Screen("My Books") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  bool coversScreen() const override { return true; }
  const char *music() const override { return ""; }

  void enter() override {
    readerPrefsLoad();
    titleFont.load("/books/fonts/literata-b-18.tfn");
    small.load("/books/fonts/atkinson-r-14.tfn");
    shelfStale = false;
    asking = false;
    scan();
    if (sel > (int)shelf.size()) sel = 0;
    msgUntil = 0;
  }
  void leave() override {
    titleFont.unload();
    small.unload();
  }
  bool animate(uint32_t now) override {
    if (shelfStale) { shelfStale = false; scan(); sel = top = 0; return true; }   // back from the reader
    if (msgUntil && now >= msgUntil) { msgUntil = 0; return true; }
    return false;
  }
  bool event(Ev e) override {
    if (shelfStale) { shelfStale = false; scan(); sel = top = 0; }
    if (asking) {   // "Return this book?"
      if (e == EV_CLICK) { asking = false; libTaskStart("", "", shelf[sel].id, shelf[sel].title); }
      else if (e == EV_A) asking = false;
      return true;
    }
    int n = shelf.size() + 1;   // and the Borrow row
    if (e == EV_CW) { if (sel < n - 1) sel++; return true; }
    if (e == EV_CCW) { if (sel > 0) sel--; return true; }
    if (e == EV_A || e == EV_ZOOM_OUT) { app_pop(); return true; }
    if (e == EV_CLICK) {
      if (sel == (int)shelf.size()) browseOpen();
      else if (!readerOpen(shelf[sel].id)) say("This book couldn't be opened");
      return true;
    }
    if (e == EV_LONG_CLICK && sel < (int)shelf.size()) { asking = true; return true; }
    return e == EV_B || e == EV_LONG_CLICK;
  }

  void draw(Canvas &g) override {
    if (shelfStale) { shelfStale = false; scan(); sel = top = 0; }
    const ReaderTheme &t = readerTheme();
    g.fillScreen(t.bg);
    const Tfn &tf = titleFont.ok() ? titleFont : small;
    uint16_t dim = rgb565Mix(t.bg, t.text, 9);
    // the heading: My Books, and how many of how many
    label(g, tf, 10, 6 + tf.ascent, "My Books", t.text);
    char b[48];
    snprintf(b, sizeof b, "%d / %d", (int)shelf.size(), readerMaxBooks);
    label(g, small, SCREEN_W - 10 - small.width16(b, strlen(b)) / 16, 6 + tf.ascent, b, dim);
    g.drawFastHLine(10, HEAD - 3, SCREEN_W - 20, rgb565Mix(t.bg, t.text, 3));
    int n = shelf.size() + 1, rows = 3;
    if (sel < top) top = sel;
    if (sel >= top + rows) top = sel - rows + 1;
    for (int i = 0; i < rows && top + i < n; i++) {
      int y = HEAD + i * ROW, k = top + i;
      bool on = k == sel;
      if (k == (int)shelf.size()) { drawBorrow(g, t, y, on); break; }
      drawBook(g, t, tf, shelf[k], y, on);
    }
    if (shelf.empty()) label(g, small, 14, HEAD + ROW / 2 + 40 + small.ascent, "No books on the Tama yet.", dim);
    if (n > rows) {   // where in the list
      int h = SCREEN_H - HEAD - 4, bar = h * rows / n, by = HEAD + (h - bar) * top / (n - rows);
      g.fillRect(SCREEN_W - 4, by, 2, bar, rgb565Mix(t.bg, t.text, 5));
    }
    if (asking && sel < (int)shelf.size()) {
      const ShelfBook &b = shelf[sel];
      int y = 80, h = 130;
      g.fillRoundRect(14, y, SCREEN_W - 28, h, 10, t.text);
      char q[200];
      if (b.finished) snprintf(q, sizeof q, "Return %s to the library?", b.title);
      else if (b.percent > 0) snprintf(q, sizeof q, "You're %d%% through %s. Return it to the library?", b.percent, b.title);
      else snprintf(q, sizeof q, "Return %s to the library? You haven't started it.", b.title);
      uiLines(g, small, 26, y + 12 + small.ascent, q, t.bg, SCREEN_W - 24, 5);
      uiText(g, small, 26, y + h - 12, "click: return it   A: keep it", rgb565Mix(t.text, t.bg, 10), SCREEN_W);
    }
    if (msgUntil) {
      int w = small.width16(msg, strlen(msg)) / 16 + 20, x = (SCREEN_W - w) / 2;
      g.fillRoundRect(x, 140, w, small.line + 10, 6, t.text);
      label(g, small, x + 10, 145 + small.ascent, msg, t.bg);
    }
  }

  // for tests
  int count() const { return shelf.size(); }
  const char *idAt(int i) const { return i < (int)shelf.size() ? shelf[i].id : ""; }
  int percentAt(int i) const { return i < (int)shelf.size() ? shelf[i].percent : -2; }

 private:
  static const int HEAD = 34, ROW = 95;
  std::vector<ShelfBook> shelf;
  Tfn titleFont, small;
  int sel = 0, top = 0;
  bool asking = false;
  char msg[64];
  uint32_t msgUntil = 0;

  void say(const char *m) {
    snprintf(msg, sizeof msg, "%s", m);
    msgUntil = hal_millis() + 1800;
  }

  static void found(const char *name, bool isDir, uint32_t, void *u) {
    int n = strlen(name);
    if (!isDir && n == 16 && !strcmp(name + 12, ".tbk")) ((std::vector<std::string> *)u)->push_back(std::string(name, 12));
  }

  void scan() {
    std::vector<std::string> ids;
    hal_list("/books/lib", found, &ids);
    std::vector<ShelfBook> next;
    for (auto &id : ids) {
      ShelfBook *had = nullptr;   // keep a cover already made
      for (auto &s : shelf) if (id == s.id) had = &s;
      ShelfBook b;
      if (had) b = *had;
      else {
        snprintf(b.id, sizeof b.id, "%s", id.c_str());
        char path[48];
        snprintf(path, sizeof path, "/books/lib/%s.tbk", b.id);
        Book bk;
        if (!bk.open(path)) continue;
        snprintf(b.title, sizeof b.title, "%s", bk.title[0] ? bk.title : b.id);
        snprintf(b.author, sizeof b.author, "%s", bk.author);
        if (uiLoadThumb(b.id, b.thumb)) { b.tw = 60; b.th = 90; }   // the server's thumbnail
        else if (bk.hasCover && bk.coverW && bk.coverH && (uint32_t)bk.coverW * bk.coverH <= 400 * 600) {
          uint16_t *px = (uint16_t *)malloc(2 * bk.coverW * bk.coverH);
          if (px && bk.readCover(px)) shrinkCover(px, bk.coverW, bk.coverH, 60, 90, b);
          free(px);
        }
      }
      b.percent = readerPercent(b.id, &b.finished);
      const BookState *st = readerBook(b.id, false);
      snprintf(b.lastRead, sizeof b.lastRead, "%s", st ? st->lastRead : "");
      next.push_back(std::move(b));
    }
    // the one read last first; never opened ones after, by title
    std::sort(next.begin(), next.end(), [](const ShelfBook &a, const ShelfBook &b) {
      int c = strcmp(a.lastRead, b.lastRead);
      if (c) return c > 0;
      return strcmp(a.title, b.title) < 0;
    });
    shelf.swap(next);
  }

  void label(Canvas &g, const Tfn &f, int x, int y, const char *s, uint16_t c, int maxW = SCREEN_W) {
    if (!f.ok()) { g.setTextColor(c); g.setTextSize(1); g.setCursor(x, y - 8); g.print(s); return; }
    int n = strlen(s);
    bool cut = false;
    while (n > 0 && f.width16(s, n) > (maxW - x) * 16) {
      n--;
      while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
      cut = true;
    }
    int x16 = tfnDraw(g, f, x * 16, y, s, n, c);
    if (cut) tfnDraw(g, f, x16, y, "\xE2\x80\xA6", 3, c);
  }
  // A title over at most two lines, broken between words
  int titleLines(Canvas &g, const Tfn &f, int x, int y, const char *s, uint16_t c, int maxW) {
    int n = strlen(s), w = (maxW - x) * 16;
    if (f.width16(s, n) <= w) { label(g, f, x, y, s, c, maxW); return 1; }
    int brk = 0;
    for (int i = 1; i < n; i++)
      if (s[i] == ' ' && f.width16(s, i) <= w) brk = i;
    if (!brk) { label(g, f, x, y, s, c, maxW); return 1; }
    char first[96];
    snprintf(first, sizeof first, "%.*s", brk, s);
    label(g, f, x, y, first, c, maxW);
    label(g, f, x, y + f.line, s + brk + 1, c, maxW);
    return 2;
  }

  void drawBook(Canvas &g, const ReaderTheme &t, const Tfn &tf, const ShelfBook &b, int y, bool on) {
    if (on) {
      g.fillRect(4, y + 1, SCREEN_W - 10, ROW - 2, t.ruler);
      g.fillRect(4, y + 1, 3, ROW - 2, t.cursor);
    }
    int cx = 12, cy = y + 3;
    if (b.thumb.size()) {
      int ox = cx + (60 - b.tw) / 2, oy = cy + (90 - b.th) / 2;
      for (int yy = 0; yy < b.th; yy++)
        for (int xx = 0; xx < b.tw; xx++) g.drawPixel(ox + xx, oy + yy, b.thumb[yy * b.tw + xx]);
    } else {   // no cover: a plain one with the initial
      g.fillRect(cx, cy, 60, 89, rgb565Mix(t.bg, t.text, 3));
      char ini[5] = {b.title[0], 0};
      label(g, tf, cx + 24, cy + 52, ini, t.bg);
    }
    int x = 80, ty = y + 6 + tf.ascent;
    int lines = titleLines(g, tf, x, ty, b.title, t.text, SCREEN_W - 8);
    uint16_t dim = rgb565Mix(t.bg, t.text, 10);
    label(g, small, x, ty + lines * tf.line + 2, b.author, dim, SCREEN_W - 8);
    // how far: a bar and a number
    int by = y + ROW - 18;
    char p[24];
    if (b.finished) snprintf(p, sizeof p, "Finished");
    else if (b.percent < 0) snprintf(p, sizeof p, "New");
    else snprintf(p, sizeof p, "%d%%", b.percent);
    int pw = small.width16(p, strlen(p)) / 16;
    int bw = SCREEN_W - 14 - x - pw - 8;
    g.fillRect(x, by - 4, bw, 4, rgb565Mix(t.bg, t.text, on ? 4 : 2));
    int pct = b.finished ? 100 : b.percent < 0 ? 0 : b.percent;
    g.fillRect(x, by - 4, bw * pct / 100, 4, t.cursor);
    label(g, small, SCREEN_W - 14 - pw, by, p, dim);
  }

  void drawBorrow(Canvas &g, const ReaderTheme &t, int y, bool on) {
    int h = 44;
    if (on) g.fillRoundRect(10, y + 8, SCREEN_W - 20, h, 8, t.ruler);
    g.drawRoundRect(10, y + 8, SCREEN_W - 20, h, 8, on ? t.cursor : rgb565Mix(t.bg, t.text, 5));
    const char *s = "+  Borrow a book";
    const Tfn &f = small;
    label(g, f, (SCREEN_W - f.width16(s, strlen(s)) / 16) / 2, y + 8 + (h + f.ascent) / 2 - 2, s, t.text);
  }
};

static MyBooksScreen myBooksScreen;
Screen *scrMyBooks = &myBooksScreen;
void myBooksOpen() { app_push(scrMyBooks); }
int myBooksCount() { return myBooksScreen.count(); }
const char *myBooksId(int i) { return myBooksScreen.idAt(i); }
int myBooksPercent(int i) { return myBooksScreen.percentAt(i); }
