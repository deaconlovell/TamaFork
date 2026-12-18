#include "layout.h"
#include <string.h>
#include <stdio.h>
#include "hal.h"

void Layout::setup(Book *b, const TfnSet *f, const ReaderLayout &l) {
  book = b; fonts = f; cfg = l;
  reset();
}

void Layout::reset() {
  chainChapter = -1;
  chain.clear();
  chainEnd = 0;
}

static bool isCode(uint8_t c) { return c == TBK_ITALIC || c == TBK_BOLD; }

uint8_t Layout::styleAt(uint32_t ps, uint32_t pos) {
  uint8_t st = 0;
  uint32_t p = ps;
  while (p < pos) {
    int avail = 0;
    const char *t = book->text(p, 1024, &avail);
    if (!t) break;
    int n = pos - p < (uint32_t)avail ? pos - p : avail;
    for (int i = 0; i < n; i++) {
      if (t[i] == TBK_ITALIC) st ^= 1;
      else if (t[i] == TBK_BOLD) st ^= 2;
    }
    p += n;
  }
  return st;
}

static int utf8Len(uint8_t c) { return c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1; }

Layout::LineOut Layout::lineAt(uint32_t pos, uint32_t limit, int kind, uint8_t style, int width16) {
  LineOut o = {pos, pos, 0, style, false};
  int x16 = 0;
  bool haveBreak = false;
  LineOut brk = o;
  uint32_t prev = 0;
  uint32_t p = pos;
  while (p < limit) {
    int avail = 0;
    const char *t = book->text(p, 4, &avail);
    if (!t) break;
    uint8_t c = (uint8_t)t[0];
    if (c == '\n') { o.end = p; o.next = p + 1; o.w16 = x16; o.styleAfter = 0; o.endsPara = true; return o; }
    if (isCode(c)) { style ^= c == TBK_ITALIC ? 1 : 2; p++; prev = 0; continue; }
    if (c < 0x20) { p++; continue; }   // a code with no meaning here
    int n = utf8Len(c);
    if (n > avail) n = avail;
    const char *q = t;
    uint32_t cp = utf8Next(q, t + n);
    const Tfn &f = fonts->style(kind == LN_HEADING ? (style | TFN_B) : style);
    TfnGlyph g;
    f.glyph(cp, g);
    int adv = g.adv16 + (prev ? f.kern16(prev, cp) : 0);
    if (c == ' ') {   // a place to break: the line can end before it
      brk.end = p; brk.next = p + 1; brk.w16 = x16; brk.styleAfter = style; brk.endsPara = false;
      haveBreak = x16 > 0;
    } else if (x16 + adv > width16) {
      if (haveBreak) return brk;
      if (p > pos) { o.end = p; o.next = p; o.w16 = x16; o.styleAfter = style; return o; }   // a word too long: cut it
    }
    x16 += adv;
    prev = cp;
    p += n;
    if (c == '-' && x16 < width16) {   // after a hyphen is a place to break too
      brk.end = p; brk.next = p; brk.w16 = x16; brk.styleAfter = style; brk.endsPara = false;
      haveBreak = true;
    }
  }
  o.end = p; o.next = p; o.w16 = x16; o.styleAfter = style; o.endsPara = p >= book->textLen;
  return o;
}

bool Layout::page(uint32_t start, Page &pg) {
  pg.start = start; pg.end = start; pg.n = 0; pg.picture = -1;
  if (!book || !fonts || !fonts->ok() || start >= book->textLen) return false;
  int ch = book->chapterAt(start);
  uint32_t limit = book->chapter(ch).start + book->chapter(ch).len;
  if (limit > book->textLen || limit <= start) limit = book->textLen;
  uint32_t ps = book->paraStart(start);
  bool first = ps == start;
  uint8_t style = first ? 0 : styleAt(ps, start);
  int kind = LN_TEXT;
  if (!first) {   // carry on a paragraph from the last page: its kind is at its start
    int c = book->byteAt(ps);
    kind = c == TBK_HEADING ? LN_HEADING : c == TBK_QUOTE ? LN_QUOTE : LN_TEXT;
  }
  const Tfn &reg = fonts->style(TFN_R);
  const int W16 = (SCREEN_W - 2 * cfg.margin) * 16;
  int y = TOP;
  uint32_t pos = start;
  while (pos < limit) {
    int extra = 0;
    if (first) {
      int c = book->byteAt(pos);
      if (c == TBK_PICTURE) {   // a picture has a page of its own
        if (pg.n) break;
        int num = 0;
        uint32_t p = pos + 1;
        for (int d; (d = book->byteAt(p)) >= '0' && d <= '9'; p++) num = num * 10 + d - '0';
        while (p < limit && book->byteAt(p) != '\n') p++;
        pg.picture = num;
        pg.end = p < limit ? p + 1 : limit;
        return true;
      }
      kind = c == TBK_HEADING ? LN_HEADING : c == TBK_QUOTE ? LN_QUOTE : c == TBK_BREAK ? LN_BREAK : LN_TEXT;
      if (kind != LN_TEXT) pos++;   // past its code
      style = 0;
      if (pg.n && (kind == LN_HEADING || kind == LN_BREAK)) extra = reg.line / 2;
      else if (pg.n && cfg.paraSpace) extra = reg.line / 3;
    }
    const Tfn &f = fonts->style(kind == LN_HEADING ? TFN_B : style);
    int lh = lineH(f);
    int base = y + extra + f.ascent;
    if (pg.n && base + f.descent > bottom()) break;   // the page is full
    if (pg.n >= Page::MAX_LINES) break;
    PageLine &L = pg.line[pg.n];
    L.style = style; L.kind = kind; L.y = base;
    if (kind == LN_BREAK) {   // the scene break: the whole paragraph is one centred ornament
      while (pos < limit && book->byteAt(pos) != '\n') pos++;
      L.start = L.end = pos; L.x = SCREEN_W / 2;
      pos = pos < limit ? pos + 1 : limit;
      y = base + f.descent + reg.line / 2;
      pg.n++;
      first = true;
      continue;
    }
    int indent = 0, w16 = W16;
    if (kind == LN_QUOTE) { indent = em() * 3 / 2; w16 -= 2 * indent * 16; }
    if (first && kind == LN_TEXT && cfg.indent) { indent = em(); w16 -= em() * 16; }
    LineOut o = lineAt(pos, limit, kind, style, w16);
    if (o.next == pos && !o.endsPara) { o.next = pos + 1; o.end = pos + 1; }   // never stand still
    L.start = pos; L.end = o.end;
    L.x = cfg.margin + indent;
    if (kind == LN_HEADING) L.x = cfg.margin + ((W16 - o.w16) / 2) / 16;
    pg.n++;
    y = base + f.descent + (lh - f.line);
    pos = o.next;
    style = o.styleAfter;
    first = o.endsPara;
    if (first && kind == LN_HEADING) y += reg.line / 3;
  }
  pg.end = pos > limit ? limit : pos;
  if (pg.end <= start) pg.end = start + 1;
  return true;
}

uint32_t Layout::pageStart(uint32_t pos) {
  if (!book || !book->textLen) return 0;
  if (pos >= book->textLen) pos = book->textLen - 1;
  int ch = book->chapterAt(pos);
  if (ch != chainChapter) {
    chainChapter = ch;
    chain.clear();
    chain.push_back(book->chapter(ch).start);
    chainEnd = book->chapter(ch).start;
  }
  static Page tmp;
  while (chainEnd <= pos) {   // lay the chapter out until the page holding pos
    uint32_t s = chain.back();
    if (s < chainEnd) { chain.push_back(chainEnd); s = chainEnd; }
    if (!page(s, tmp)) break;
    chainEnd = tmp.end;
  }
  // the last start at or before pos
  int lo = 0, hi = (int)chain.size() - 1, at = 0;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (chain[mid] <= pos) { at = mid; lo = mid + 1; } else hi = mid - 1;
  }
  return chain[at];
}

uint32_t Layout::prevStart(uint32_t start) {
  if (start == 0) return 0;
  return pageStart(start - 1);
}

void Layout::draw(Canvas &g, const Page &pg, const ReaderTheme &t, int dy) {
  for (int i = 0; i < pg.n; i++) {
    const PageLine &L = pg.line[i];
    int y = L.y + dy;
    if (y < -40 || y > SCREEN_H + 40) continue;
    if (L.kind == LN_BREAK) {
      const Tfn &f = fonts->style(TFN_R);
      static const char *ORN = "*   *   *";
      int w = f.width16(ORN, strlen(ORN));
      tfnDraw(g, f, L.x * 16 - w / 2, y, ORN, strlen(ORN), t.text);
      continue;
    }
    uint8_t style = L.style;
    int x16 = L.x * 16;
    uint32_t prev = 0;
    for (uint32_t p = L.start; p < L.end;) {
      int avail = 0;
      const char *s = book->text(p, 4, &avail);
      if (!s) break;
      uint8_t c = (uint8_t)s[0];
      if (isCode(c)) { style ^= c == TBK_ITALIC ? 1 : 2; p++; prev = 0; continue; }
      if (c < 0x20) { p++; continue; }
      int n = utf8Len(c);
      if (n > avail) n = avail;
      const char *q = s;
      uint32_t cp = utf8Next(q, s + n);
      const Tfn &f = fonts->style(L.kind == LN_HEADING ? (style | TFN_B) : style);
      TfnGlyph gl;
      f.glyph(cp, gl);
      if (prev) x16 += f.kern16(prev, cp);
      tfnDrawGlyph(g, gl, (x16 + 8) >> 4, y, t.text);
      x16 += gl.adv16;
      prev = cp;
      p += n;
    }
  }
}

int Layout::xAt(const PageLine &L, uint32_t pos) {
  if (L.kind == LN_BREAK) return L.x;
  uint8_t style = L.style;
  int x16 = L.x * 16;
  uint32_t prev = 0;
  for (uint32_t p = L.start; p < pos && p < L.end;) {
    int avail = 0;
    const char *s = book->text(p, 4, &avail);
    if (!s) break;
    uint8_t c = (uint8_t)s[0];
    if (isCode(c)) { style ^= c == TBK_ITALIC ? 1 : 2; p++; prev = 0; continue; }
    if (c < 0x20) { p++; continue; }
    int n = utf8Len(c);
    if (n > avail) n = avail;
    const char *q = s;
    uint32_t cp = utf8Next(q, s + n);
    const Tfn &f = fonts->style(L.kind == LN_HEADING ? (style | TFN_B) : style);
    TfnGlyph gl;
    f.glyph(cp, gl);
    if (prev) x16 += f.kern16(prev, cp);
    x16 += gl.adv16;
    prev = cp;
    p += n;
  }
  return (x16 + 8) >> 4;
}

void Layout::band(const PageLine &L, int &top, int &h) const {
  const Tfn &f = fonts->style(L.kind == LN_HEADING ? TFN_B : TFN_R);
  int lh = lineH(f);
  int pad = (lh - f.line) / 2;
  top = L.y - f.ascent - pad - 1;
  h = f.line + 2 * pad + 2;
}

void Layout::tint(Canvas &g, const Page &p, uint32_t from, uint32_t to, uint16_t color) {
  for (int i = 0; i < p.n; i++) {
    const PageLine &L = p.line[i];
    if (L.kind == LN_BREAK || L.end <= from || L.start >= to) continue;
    int x0 = xAt(L, from > L.start ? from : L.start);
    int x1 = xAt(L, to < L.end ? to : L.end);
    if (to > L.end && i + 1 < p.n) x1 += 4;   // runs on: take in the space at the end
    int top, h;
    band(L, top, h);
    if (x1 > x0) g.fillRect(x0 - 1, top, x1 - x0 + 2, h, color);
  }
}

// A sentence ends at . ! ? or an ellipsis (and any closing quotes or brackets after it) followed by
// a space and more, or at a paragraph's end; but not after a common abbreviation or an initial.
static bool abbreviation(const char *w, int n) {
  static const char *ABBR[] = {"Mr", "Mrs", "Ms", "Dr", "St", "Mt", "vs", "etc", "e.g", "i.e", "a.m", "p.m", "No",
                               "Jr", "Sr", "Prof", "Capt", "Col", "Gen", "Lt", "Rev", "Hon", "Messrs", "Mme", "Mlle"};
  if (n == 1 && w[0] >= 'A' && w[0] <= 'Z') return true;   // an initial
  for (const char *a : ABBR) if ((int)strlen(a) == n && !strncmp(a, w, n)) return true;
  return false;
}

int Layout::sentences(const Page &p, uint32_t *starts, int max) {
  int n = 0;
  if (max < 2 || p.picture >= 0 || !p.n) return 0;
  starts[n++] = p.start;
  char word[12];
  int wl = 0;
  for (uint32_t pos = p.start; pos < p.end && n < max - 1;) {
    int avail = 0;
    const char *t = book->text(pos, 8, &avail);
    if (!t) break;
    uint8_t c = (uint8_t)t[0];
    uint32_t endAt = 0;
    if (c == '\n') {
      endAt = pos + 1;
      wl = 0;
    } else if (c == '.' || c == '!' || c == '?' || (c == 0xE2 && avail >= 3 && (uint8_t)t[1] == 0x80 && (uint8_t)t[2] == 0xA6)) {
      uint32_t q = pos + (c == 0xE2 ? 3 : 1);
      bool abbr = c == '.' && abbreviation(word, wl);
      // past closing quotes and brackets (and style codes)
      for (;;) {
        int a2 = 0;
        const char *u = book->text(q, 4, &a2);
        if (!u) break;
        uint8_t d = (uint8_t)u[0];
        if (d == '"' || d == '\'' || d == ')' || d == ']' || isCode(d)) { q++; continue; }
        if (d == 0xE2 && a2 >= 3 && (uint8_t)u[1] == 0x80 && ((uint8_t)u[2] == 0x9D || (uint8_t)u[2] == 0x99)) { q += 3; continue; }
        break;
      }
      int nx = book->byteAt(q);
      if (!abbr && nx == ' ') endAt = q + 1;
      else if (!abbr && nx == '\n') endAt = q + 1;
      if (!endAt) { if (wl < (int)sizeof word) word[wl++] = '.'; pos = q; continue; }   // e.g. carries on
      wl = 0;
    } else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
      if (wl < (int)sizeof word) word[wl++] = (char)c;
    } else if (!isCode(c)) {
      wl = 0;
    }
    if (endAt) {
      if (endAt < p.end && endAt > starts[n - 1]) starts[n++] = endAt;
      pos = endAt;
      wl = 0;
      continue;
    }
    pos += c >= 0x80 ? utf8Len(c) : 1;
  }
  starts[n] = p.end;
  return n;
}

// A letter or digit starting at t[i] (any non-ASCII letter counts; the general punctuation
// block, E2 80-BF, and Latin-1's C2 signs don't)
static bool letterAt(const uint8_t *t, int i, int n) {
  uint8_t c = t[i];
  if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return true;
  if (c < 0xC3) return false;
  if (c == 0xE2 && i + 1 < n && t[i + 1] >= 0x80 && t[i + 1] <= 0xBF) return false;   // dashes, quotes, arrows...
  return true;
}
// An apostrophe (' or ’) or a hyphen at t[i]: its length, 0 if neither
static int joinerAt(const uint8_t *t, int i, int n) {
  if (t[i] == '\'' || t[i] == '-') return 1;
  if (t[i] == 0xE2 && i + 2 < n && t[i + 1] == 0x80 && t[i + 2] == 0x99) return 3;
  return 0;
}

int Layout::words(const Page &p, uint32_t *starts, uint32_t *ends, int max) {
  if (p.picture >= 0 || !p.n || p.end <= p.start) return 0;
  int len = p.end - p.start;
  if (len > Book::WINDOW - 256) len = Book::WINDOW - 256;
  int avail = 0;
  const uint8_t *t = (const uint8_t *)book->text(p.start, len, &avail);
  if (!t) return 0;
  if (avail < len) len = avail;
  int n = 0;
  for (int i = 0; i < len && n < max;) {
    uint8_t c = t[i];
    if (c == TBK_PICTURE) { i++; while (i < len && t[i] >= '0' && t[i] <= '9') i++; continue; }
    if (!letterAt(t, i, len)) { i += c >= 0x80 ? utf8Len(c) : 1; continue; }
    int a = i;
    int e = i;
    while (i < len) {
      if (letterAt(t, i, len)) { i += t[i] >= 0x80 ? utf8Len(t[i]) : 1; e = i; continue; }
      int j = i;
      while (j < len && isCode(t[j])) j++;                        // italic or bold inside a word
      int jl = j < len ? joinerAt(t, j, len) : 0;
      if (jl && j + jl < len && letterAt(t, j + jl, len)) { i = j + jl; continue; }   // inner ' or -
      if (j > i && j < len && letterAt(t, j, len)) { i = j; continue; }
      break;
    }
    starts[n] = p.start + a;
    ends[n] = p.start + e;
    n++;
    if (i == a) i++;
  }
  return n;
}
