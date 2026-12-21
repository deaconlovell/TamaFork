// Browse: the library's catalog (docs/ereader.md §7.1).
//   turn = scroll (faster on fast turns)   click = a book's details   B = sort (Title / Author / Newest)
//   long click = jump to a letter   the Search row at the top: spell part of a title or author
//   A = back (clearing a search first)
// The details page: turn = the next or previous book, click = Borrow (or Read, if it's on the Tama).
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "app.h"
#include "book.h"
#include "library.h"
#include "net.h"
#include "catalog.h"
#include "hal.h"
#include "reader.h"
#include "readerui.h"
#include "screens.h"
#include "tfn.h"

class BrowseScreen : public Screen {
 public:
  enum Mode : uint8_t { LIST, LETTER, SEARCH, DETAIL, TRADE, CONFIRM };

  BrowseScreen() : Screen("Browse") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  bool coversScreen() const override { return true; }
  const char *music() const override { return ""; }

  void enter() override {
    readerPrefsLoad();
    title.load("/books/fonts/literata-b-18.tfn");
    small.load("/books/fonts/atkinson-r-14.tfn");
    italic.load("/books/fonts/literata-i-18.tfn");
    have = cat.load();
    query.clear();
    order = CAT_TITLE;
    mode = LIST;
    sel = top = 0;
    msgUntil = 0;
    scanShelf();
    refresh();
    refreshing = false;
    hal_log("[browse] %d books in the catalog\n", cat.count());
    if (int news = libSyncTakeNews()) {   // the nightly sync brought books
      char t[48];
      snprintf(t, sizeof t, "%d new book%s in the library", news, news == 1 ? "" : "s");
      say(t);
      msgUntil += 1200;
    }
  }
  void leave() override {
    cat.clear();
    thumbs.clear();
    title.unload();
    small.unload();
    italic.unload();
  }
  bool animate(uint32_t now) override {
    if (refreshing && refreshDrawn) { doRefresh(); return true; }
    if (shelfDirty || seenChanges != libChanges) { shelfDirty = false; seenChanges = libChanges; scanShelf(); return true; }
    if (msgUntil && now >= msgUntil) { msgUntil = 0; return true; }
    return false;
  }

  bool event(Ev e) override {
    if (refreshing) return true;
    if (!have) {
      if (e == EV_CLICK) startRefresh();
      else if (e == EV_A || e == EV_ZOOM_OUT) app_pop();
      return true;
    }
    switch (mode) {
      case LIST: return listEvent(e);
      case LETTER: return letterEvent(e);
      case SEARCH: return searchEvent(e);
      case DETAIL: return detailEvent(e);
      case TRADE: return tradeEvent(e);
      case CONFIRM:
        if (e == EV_CLICK) { startTrade(); mode = DETAIL; }
        else if (e == EV_A) mode = TRADE;
        return true;
    }
    return true;
  }

  void draw(Canvas &g) override {
    const ReaderTheme &t = readerTheme();
    g.fillScreen(t.bg);
    if (!have) {
      uiLines(g, small, 14, 120, "The library's catalog isn't on the card yet. It comes with the next sync, or click to get it now.",
              t.text, SCREEN_W - 14, 5);
      if (refreshing) drawRefreshing(g, t);
      if (msgUntil) uiToast(g, small, t, 150, msg);
      return;
    }
    if (mode == DETAIL || mode == TRADE || mode == CONFIRM) drawDetail(g, t);
    else drawList(g, t);
    if (mode == TRADE || mode == CONFIRM) drawTrade(g, t);
    if (mode == CONFIRM) drawConfirm(g, t);
    if (mode == LETTER) drawLetter(g, t);
    if (mode == SEARCH) drawWheel(g, t);
    if (refreshing) drawRefreshing(g, t);
    if (msgUntil) uiToast(g, small, t, 150, msg);
  }
  void drawRefreshing(Canvas &g, const ReaderTheme &t) {
    g.fillRoundRect(24, 120, SCREEN_W - 48, 60, 10, t.text);
    uiText(g, small, 40, 150 + small.ascent / 2, "Asking the library\xE2\x80\xA6", t.bg, SCREEN_W - 30);
    refreshDrawn = true;
  }

  // "Refresh catalog" (docs/ereader.md §9.1): the nightly sync's books part, now (no dictionary)
  bool refreshing = false, refreshDrawn = false;
  void startRefresh() { refreshing = true; refreshDrawn = false; }
  void doRefresh() {
    refreshing = false;
    if (!netHasWifi()) { say("Set up Wi-Fi in the Attic first"); return; }
    LibSyncReport r = libSync(false, nullptr);
    libSyncTakeNews();   // said here instead
    if (r.result != LIB_OK) { say(r.result == LIB_NO_WIFI ? "Couldn't join Wi-Fi" : "Couldn't reach the library"); return; }
    if (r.catalogChanged) {
      thumbs.clear();
      have = cat.load();
      sel = top = 0;
      refresh();
      scanShelf();
    }
    char t[48];
    if (r.newBooks) snprintf(t, sizeof t, "%d new book%s", r.newBooks, r.newBooks == 1 ? "" : "s");
    else snprintf(t, sizeof t, "%s", r.catalogChanged ? "Catalog updated" : "Up to date");
    say(t);
  }
  int refreshRow() const { return (int)lst.size() + 1; }   // the last row, under the books

  // for tests
  int shown() const { return (int)lst.size(); }
  const char *shownId(int i) const { return i >= 0 && i < (int)lst.size() ? cat.book(lst[i]).id : ""; }
  int selected() const { return sel - 1; }   // the book chosen in the list (-1: the Search row)
  const char *modeName() const { static const char *N[] = {"list", "letter", "search", "detail", "trade", "confirm"}; return N[mode]; }
  int sortOrder() const { return order; }
  void markShelfDirty() { shelfDirty = true; }
  int tradeChoices() const { return loans.size(); }

 private:
  static const int HEAD = 28, SEARCH_H = 24, ROW = 89, ROWS = 3;
  static constexpr const char *WHEEL = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 '";
  static constexpr const char *LETTERS = "#ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  Catalog cat;
  bool have = false, shelfDirty = false;
  std::vector<int> lst;
  std::vector<std::string> shelf;   // the ids on the Tama
  CatOrder order = CAT_TITLE;
  Mode mode = LIST;
  int sel = 0, top = 0;   // sel 0 = the Search row, 1.. = books
  std::string query;
  int wheel = 0, letter = 1;
  uint32_t lastTurn = 0, seenChanges = 0;
  struct Loan { char id[13]; char title[96]; int percent; bool finished; };
  std::vector<Loan> loans;   // the trade list
  int tsel = 0;
  int fast = 0;
  Tfn title, small, italic;
  char msg[64];
  uint32_t msgUntil = 0;
  void openTrade();
  bool tradeEvent(Ev e);
  void startTrade();
  void drawTrade(Canvas &g, const ReaderTheme &t);
  void drawConfirm(Canvas &g, const ReaderTheme &t);
  struct Thumb { std::string id; std::vector<uint16_t> px; bool none; uint32_t used; };
  std::vector<Thumb> thumbs;   // the few last drawn
  uint32_t useClock = 0;

  void say(const char *m) {
    snprintf(msg, sizeof msg, "%s", m);
    msgUntil = hal_millis() + 1800;
  }
  void refresh() {
    lst = cat.list(order, query.c_str());
    if (sel > (int)lst.size()) sel = lst.size();
  }
  static void found(const char *name, bool isDir, uint32_t, void *u) {
    if (!isDir && strlen(name) == 16 && !strcmp(name + 12, ".tbk")) ((std::vector<std::string> *)u)->push_back(std::string(name, 12));
  }
  void scanShelf() {
    shelf.clear();
    hal_list("/books/lib", found, &shelf);
  }
  bool onTama(const char *id) const {
    for (auto &s : shelf) if (s == id) return true;
    return false;
  }
  const Thumb &thumb(const char *id) {
    for (auto &t : thumbs) if (t.id == id) { t.used = ++useClock; return t; }
    if (thumbs.size() >= 12) {   // forget the one drawn longest ago
      size_t old = 0;
      for (size_t i = 1; i < thumbs.size(); i++) if (thumbs[i].used < thumbs[old].used) old = i;
      thumbs.erase(thumbs.begin() + old);
    }
    Thumb t;
    t.id = id;
    t.none = !uiLoadThumb(id, t.px);
    t.used = ++useClock;
    thumbs.push_back(std::move(t));
    return thumbs.back();
  }
  void drawCover(Canvas &g, const CatBook &b, int x, int y, int scale2) {
    const Thumb &th = thumb(b.id);
    if (th.none) uiNoCover(g, small, x, y, 60 * scale2 / 2, 90 * scale2 / 2, b.id, b.title);
    else uiPixels(g, x, y, th.px.data(), 60, 90, scale2);
  }

  // --- the list ---

  int step() {   // a quick run of turns goes faster
    uint32_t now = hal_millis(), dt = now - lastTurn;
    lastTurn = now;
    fast = dt < 70 ? fast + 1 : 0;
    return fast >= 3 ? 4 : 1;
  }
  bool listEvent(Ev e) {
    int n = lst.size() + 2;   // Search, the books, Refresh catalog
    switch (e) {
      case EV_CW: sel += step(); if (sel > n - 1) sel = n - 1; return true;
      case EV_CCW: {
        // one deliberate turn back from Search (not the end of a spin up the list): Refresh catalog, at the bottom
        bool fresh = hal_millis() - lastTurn > 600;
        if (sel == 0 && fresh) { lastTurn = hal_millis(); sel = n - 1; return true; }
        sel -= step(); if (sel < 0) sel = 0; return true;
      }
      case EV_B:
        order = (CatOrder)((order + 1) % CAT_ORDERS);
        refresh();
        sel = lst.empty() ? 0 : 1;
        top = 0;
        say(order == CAT_TITLE ? "By title" : order == CAT_AUTHOR ? "By author" : "Newest first");
        return true;
      case EV_LONG_CLICK:
        if (order == CAT_NEWEST) { say("Letters work by title or author"); return true; }
        mode = LETTER;
        letter = sel > 0 && sel < refreshRow() ? strchr(LETTERS, Catalog::letterOf(cat.book(lst[sel - 1]), order)) - LETTERS : 1;
        return true;
      case EV_CLICK:
        if (sel == 0) { mode = SEARCH; wheel = 0; return true; }
        if (sel == refreshRow()) { startRefresh(); return true; }
        mode = DETAIL;
        return true;
      case EV_A: case EV_ZOOM_OUT:
        if (!query.empty()) { query.clear(); refresh(); sel = 0; top = 0; return true; }
        app_pop();
        return true;
      default: return true;
    }
  }

  void drawList(Canvas &g, const ReaderTheme &t) {
    uint16_t dim = rgb565Mix(t.bg, t.text, 9);
    const Tfn &tf = title.ok() ? title : small;
    uiText(g, tf, 10, 4 + tf.ascent - 2, "Library", t.text, 140);
    char b[48];
    snprintf(b, sizeof b, "%s \xC2\xB7 %d", order == CAT_TITLE ? "Title" : order == CAT_AUTHOR ? "Author" : "Newest", (int)lst.size());
    uiText(g, small, SCREEN_W - 10 - uiWidth(small, b), 4 + tf.ascent - 2, b, dim, SCREEN_W);
    // the Search row
    int sy = HEAD;
    bool on = sel == 0;
    g.fillRoundRect(8, sy + 2, SCREEN_W - 16, SEARCH_H - 4, 10, on ? t.ruler : rgb565Mix(t.bg, t.text, 1));
    if (on) g.drawRoundRect(8, sy + 2, SCREEN_W - 16, SEARCH_H - 4, 10, t.cursor);
    std::string s = query.empty() ? std::string("Search titles and authors") : "\xE2\x80\x9C" + query + "\xE2\x80\x9D";
    uiText(g, small, 30, sy + 2 + (SEARCH_H - 4 + small.ascent) / 2 - 1, s.c_str(), query.empty() ? dim : t.text, SCREEN_W - 14);
    g.drawCircle(19, sy + SEARCH_H / 2 - 1, 4, dim);
    g.drawLine(22, sy + SEARCH_H / 2 + 2, 25, sy + SEARCH_H / 2 + 5, dim);
    // the books
    int bsel = sel - 1;
    if (bsel >= 0) {
      if (bsel < top) top = bsel;
      if (bsel >= top + ROWS) top = bsel - ROWS + 1;
    } else top = 0;
    int y0 = HEAD + SEARCH_H;
    for (int i = 0; i < ROWS && top + i <= (int)lst.size(); i++) {
      int y = y0 + i * ROW;
      if (top + i < (int)lst.size()) { drawRow(g, t, cat.book(lst[top + i]), y, top + i == bsel); continue; }
      bool on = top + i == bsel;   // the Refresh catalog row
      g.fillRoundRect(8, y + 8, SCREEN_W - 16, 30, 10, on ? t.ruler : rgb565Mix(t.bg, t.text, 1));
      if (on) g.drawRoundRect(8, y + 8, SCREEN_W - 16, 30, 10, t.cursor);
      const char *r = "Refresh catalog";
      uiText(g, small, (SCREEN_W - uiWidth(small, r)) / 2, y + 23 + small.ascent / 2 - 1, r, t.text, SCREEN_W);
    }
    if (lst.empty()) uiText(g, small, 14, y0 + 40, query.empty() ? "No books in the catalog." : "No books match.", dim, SCREEN_W);
    if ((int)lst.size() > ROWS) {   // where in the list
      int h = SCREEN_H - y0 - 2, bar = h * ROWS / lst.size();
      if (bar < 6) bar = 6;
      int by = y0 + (h - bar) * top / (lst.size() - ROWS);
      g.fillRect(SCREEN_W - 4, by, 2, bar, rgb565Mix(t.bg, t.text, 5));
    }
  }

  // A row: the cover; up to two lines of title; the author (under a one-line title, or at the
  // bottom) and the reading time on the bottom line. Books on the Tama get a strip across the cover.
  void drawRow(Canvas &g, const ReaderTheme &t, const CatBook &b, int y, bool on) {
    g.fillRect(0, y, SCREEN_W - 6, ROW, t.bg);   // over the 1 px of the cover above
    if (on) {
      g.fillRect(4, y, SCREEN_W - 10, ROW, t.ruler);
      g.fillRect(4, y, 3, ROW, t.cursor);
    }
    drawCover(g, b, 12, y, 2);
    if (onTama(b.id)) {
      g.fillRect(12, y + 70, 60, 17, t.cursor);
      const char *s = "On Tama";
      uiText(g, small, 42 - uiWidth(small, s) / 2, y + 70 + (17 + small.ascent) / 2 - 1, s, t.bg, 72);
    }
    const Tfn &tf = title.ok() ? title : small;
    int x = 80, ty = y + 4 + tf.ascent;
    int lines = uiLines(g, tf, x, ty, b.title, t.text, SCREEN_W - 8, 2, on);
    uint16_t dim = rgb565Mix(t.bg, t.text, 10);
    char tm[16];
    catReadingTime(b.words, tm, sizeof tm);
    int by = y + ROW - 8, tw = uiWidth(small, tm);
    uiText(g, small, SCREEN_W - 12 - tw, by, tm, dim, SCREEN_W);
    if (lines == 1) (on ? uiTextLive : uiText)(g, small, x, ty + small.line + 4, b.author, dim, SCREEN_W - 8);
    else (on ? uiTextLive : uiText)(g, small, x, by, b.author, dim, SCREEN_W - 20 - tw);
  }

  // --- jumping to a letter ---

  bool letterEvent(Ev e) {
    int n = strlen(LETTERS);
    if (e == EV_CW) letter = (letter + 1) % n;
    else if (e == EV_CCW) letter = (letter + n - 1) % n;
    else if (e == EV_CLICK) {
      if (!lst.empty()) { sel = cat.letterAt(lst, order, LETTERS[letter]) + 1; top = sel - 1; }
      mode = LIST;
    } else if (e == EV_A || e == EV_LONG_CLICK) mode = LIST;
    return true;
  }
  void drawLetter(Canvas &g, const ReaderTheme &t) {
    int y = 110, h = 90;
    g.fillRoundRect(16, y, SCREEN_W - 32, h, 10, rgb565Mix(t.bg, t.text, 1));
    g.drawRoundRect(16, y, SCREEN_W - 32, h, 10, rgb565Mix(t.bg, t.text, 5));
    uiText(g, small, 28, y + 8 + small.ascent, order == CAT_AUTHOR ? "Jump to authors starting" : "Jump to titles starting",
           rgb565Mix(t.bg, t.text, 9), SCREEN_W - 20);
    drawSpin(g, t, LETTERS, letter, y + 62);
  }
  // A row of characters with the chosen one big in the middle
  void drawSpin(Canvas &g, const ReaderTheme &t, const char *set, int cur, int base) {
    int n = strlen(set);
    const Tfn &big = title.ok() ? title : small;
    for (int k = -3; k <= 3; k++) {
      char c[4] = {set[((cur + k) % n + n) % n], 0};
      if (c[0] == ' ') c[0] = '_';   // a space
      const Tfn &f = k ? small : big;
      int cx = SCREEN_W / 2 + k * 28;
      if (!k) g.fillRoundRect(cx - 15, base - big.ascent - 6, 30, big.line + 8, 6, t.ruler);
      uiText(g, f, cx - uiWidth(f, c) / 2, base, c, k ? rgb565Mix(t.bg, t.text, 7) : t.text, SCREEN_W);
    }
  }

  // --- search: spell part of a title or author ---

  bool searchEvent(Ev e) {
    int n = strlen(WHEEL);
    switch (e) {
      case EV_CW: wheel = (wheel + 1) % n; return true;
      case EV_CCW: wheel = (wheel + n - 1) % n; return true;
      case EV_CLICK:
        if (query.size() < 30) { query += WHEEL[wheel]; refresh(); }
        return true;
      case EV_A:
        if (query.empty()) { mode = LIST; return true; }
        query.pop_back();
        refresh();
        return true;
      case EV_LONG_CLICK: case EV_B: case EV_ZOOM_OUT:
        while (!query.empty() && query.back() == ' ') query.pop_back();
        refresh();
        mode = LIST;
        sel = lst.empty() ? 0 : 1;
        top = 0;
        return true;
      default: return true;
    }
  }
  void drawWheel(Canvas &g, const ReaderTheme &t) {
    int y = SCREEN_H - 96;
    g.fillRect(0, y, SCREEN_W, SCREEN_H - y, rgb565Mix(t.bg, t.text, 1));
    g.drawFastHLine(0, y, SCREEN_W, rgb565Mix(t.bg, t.text, 4));
    char b[48];
    snprintf(b, sizeof b, "%d match%s", (int)lst.size(), lst.size() == 1 ? "" : "es");
    uiText(g, small, 12, y + 6 + small.ascent, b, rgb565Mix(t.bg, t.text, 9), SCREEN_W);
    drawSpin(g, t, WHEEL, wheel, y + 52);
    uiText(g, small, 12, SCREEN_H - 8, "click: add  A: delete  hold: done", rgb565Mix(t.bg, t.text, 7), SCREEN_W);
  }

  // --- a book's details ---

  bool detailEvent(Ev e) {
    int n = lst.size();
    switch (e) {
      case EV_CW: if (sel < n) sel++; return true;
      case EV_CCW: if (sel > 1) sel--; return true;
      case EV_A: case EV_ZOOM_OUT: mode = LIST; return true;
      case EV_CLICK: {
        const CatBook &b = cat.book(lst[sel - 1]);
        if (onTama(b.id)) { readerOpen(b.id); shelfDirty = true; return true; }
        int have = shelf.size();
        if (have < readerMaxBooks) { libTaskStart(b.id, b.title, "", ""); return true; }
        if (have > readerMaxBooks) { say("Return a book first"); return true; }
        openTrade();   // full: trade one in
        return true;
      }
      default: return true;
    }
  }
  void drawDetail(Canvas &g, const ReaderTheme &t) {
    const CatBook &b = cat.book(lst[sel - 1]);
    uint16_t dim = rgb565Mix(t.bg, t.text, 10);
    const Tfn &tf = title.ok() ? title : small;
    drawCover(g, b, 10, 10, 3);   // 90 x 135
    int x = 110, y = 12 + tf.ascent;
    int lines = uiLines(g, tf, x, y, b.title, t.text, SCREEN_W - 8, 4);
    y += lines * tf.line + 2;
    uiLines(g, small, x, y, b.author, dim, SCREEN_W - 8, 2);
    y = 156 + small.ascent;
    const Tfn &it = italic.ok() ? italic : small;
    if (b.subtitle[0]) { int l = uiLines(g, it, 12, y, b.subtitle, t.text, SCREEN_W - 10, 2); y += l * it.line + 4; }
    char line[96];
    if (b.series[0]) {
      if (b.seriesIndex[0]) snprintf(line, sizeof line, "%s, book %s", b.series, b.seriesIndex);
      else snprintf(line, sizeof line, "%s", b.series);
      uiText(g, small, 12, y, line, t.text, SCREEN_W - 10);
      y += small.line + 2;
    }
    char tm[16];
    catReadingTime(b.words, tm, sizeof tm);
    snprintf(line, sizeof line, "%s \xC2\xB7 %u words \xC2\xB7 %.1f MB", tm, (unsigned)b.words, b.size / 1048576.0);
    uiText(g, small, 12, y, line, dim, SCREEN_W - 10);
    y += small.line + 2;
    if (b.added[0]) {
      static const char *MON[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
      int yy = 0, mm = 0, dd = 0;
      if (sscanf(b.added, "%d-%d-%d", &yy, &mm, &dd) == 3 && mm >= 1 && mm <= 12) snprintf(line, sizeof line, "Added %d %s %d", dd, MON[mm - 1], yy);
      else snprintf(line, sizeof line, "Added %s", b.added);
      uiText(g, small, 12, y, line, dim, SCREEN_W - 10);
    }
    // the button
    bool here = onTama(b.id);
    int by = SCREEN_H - 42;
    g.fillRoundRect(40, by, SCREEN_W - 80, 32, 10, t.cursor);
    const char *lab = here ? "Read" : "Borrow";
    uiText(g, tf, (SCREEN_W - uiWidth(tf, lab)) / 2, by + (32 + tf.ascent) / 2 - 2, lab, t.bg, SCREEN_W);
    char pos[24];
    snprintf(pos, sizeof pos, "%d / %d", sel, (int)lst.size());
    uiText(g, small, SCREEN_W - 10 - uiWidth(small, pos), SCREEN_H - 50, pos, rgb565Mix(t.bg, t.text, 6), SCREEN_W);
  }
};

// --- trading a book in, when the Tama is full ---

void BrowseScreen::openTrade() {
  loans.clear();
  for (auto &id : shelf) {
    Loan l;
    snprintf(l.id, sizeof l.id, "%s", id.c_str());
    int c = cat.find(l.id);
    if (c >= 0) snprintf(l.title, sizeof l.title, "%s", cat.book(c).title);
    else {
      char path[48];
      snprintf(path, sizeof path, "/books/lib/%s.tbk", l.id);
      Book bk;
      snprintf(l.title, sizeof l.title, "%s", bk.open(path) && bk.title[0] ? bk.title : l.id);
    }
    uint32_t pos;
    char anchor[33];
    readerProgress(l.id, pos, anchor, l.percent, l.finished);
    loans.push_back(l);
  }
  tsel = 0;
  mode = TRADE;
}

bool BrowseScreen::tradeEvent(Ev e) {
  int n = loans.size();
  if (e == EV_CW && tsel < n - 1) tsel++;
  else if (e == EV_CCW && tsel > 0) tsel--;
  else if (e == EV_A || e == EV_ZOOM_OUT) mode = DETAIL;
  else if (e == EV_CLICK && n) {
    if (loans[tsel].finished) { startTrade(); mode = DETAIL; }
    else mode = CONFIRM;   // unfinished: ask first
  }
  return true;
}

void BrowseScreen::startTrade() {
  const CatBook &b = cat.book(lst[sel - 1]);
  libTaskStart(b.id, b.title, loans[tsel].id, loans[tsel].title);
}

void BrowseScreen::drawTrade(Canvas &g, const ReaderTheme &t) {
  int rows = loans.size(), row = small.line + 10;
  int y0 = SCREEN_H - 30 - rows * row - small.line - 14;
  g.fillRoundRect(6, y0, SCREEN_W - 12, SCREEN_H - y0 - 6, 10, rgb565Mix(t.bg, t.text, 1));
  g.drawRoundRect(6, y0, SCREEN_W - 12, SCREEN_H - y0 - 6, 10, rgb565Mix(t.bg, t.text, 5));
  uiText(g, small, 16, y0 + 8 + small.ascent, "The Tama is full. Trade which book?", rgb565Mix(t.bg, t.text, 9), SCREEN_W - 12);
  for (int i = 0; i < rows; i++) {
    int y = y0 + 14 + small.line + i * row;
    if (i == tsel) { g.fillRect(10, y, SCREEN_W - 20, row, t.ruler); g.fillRect(10, y, 3, row, t.cursor); }
    char p[16];
    if (loans[i].finished) snprintf(p, sizeof p, "Finished");
    else snprintf(p, sizeof p, "%d%%", loans[i].percent);
    int pw = uiWidth(small, p);
    (i == tsel ? uiTextLive : uiText)(g, small, 18, y + 5 + small.ascent, loans[i].title, t.text, SCREEN_W - 24 - pw);
    uiText(g, small, SCREEN_W - 16 - pw, y + 5 + small.ascent, p, rgb565Mix(t.bg, t.text, 9), SCREEN_W);
  }
  uiText(g, small, 16, SCREEN_H - 14, "click: return it  A: keep them", rgb565Mix(t.bg, t.text, 7), SCREEN_W);
}

void BrowseScreen::drawConfirm(Canvas &g, const ReaderTheme &t) {
  const Loan &l = loans[tsel];
  int y = 70, h = 120;
  g.fillRoundRect(14, y, SCREEN_W - 28, h, 10, t.text);
  char q[160];
  snprintf(q, sizeof q, "You're %d%% through %s. Return it?", l.percent, l.title);
  uiLines(g, small, 26, y + 12 + small.ascent, q, t.bg, SCREEN_W - 24, 4);
  uiText(g, small, 26, y + h - 12, "click: yes   A: no", rgb565Mix(t.text, t.bg, 10), SCREEN_W);
}

static BrowseScreen browseScreen;
Screen *scrBrowse = &browseScreen;
void browseOpen() { app_push(scrBrowse); }
int browseShown() { return browseScreen.shown(); }
const char *browseShownId(int i) { return browseScreen.shownId(i); }
int browseSelected() { return browseScreen.selected(); }
const char *browseMode() { return browseScreen.modeName(); }
int browseOrder() { return browseScreen.sortOrder(); }
int browseTradeChoices() { return browseScreen.tradeChoices(); }
