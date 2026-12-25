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
#include "bookui.h"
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
    app_make_room(1024 * 1024);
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
  }
  bool animate(uint32_t now) override {
    if (refreshing && refreshDrawn) { doRefresh(); return true; }
    if (shelfDirty || seenChanges != libChanges) { shelfDirty = false; seenChanges = libChanges; scanShelf(); return true; }
    if (msgUntil && now >= msgUntil) { msgUntil = 0; return true; }
    return false;
  }

  int tourState() override { return refreshing ? -1 : !have || lst.empty() ? 2 : mode == LIST ? 0 : mode == DETAIL ? 1 : 3; }
  void tourDo(int what) override { if (what == 1 && mode == LIST) { sel = 1; top = 0; } }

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
    if (!have) {
      const BookSkin &k = bookSkin();
      bkBack(g);
      bkSign(g, 8, "Library");
      bkTile(g, 75, 56, 90, 124, true, BI_REFRESH);
      bkShelf(g, 185);
      bkCard(g, 10, 206, SCREEN_W - 20, 78, k.card);
      bkLines(g, 22, 217, SCREEN_W - 44, k.text, "The library's list of books isn't on the card yet. It comes with the next sync, or click to get it now.", 4, true);
      drawKeys(g, "click", "get it", "A", "back");
    } else if (mode == DETAIL || mode == TRADE || mode == CONFIRM) drawDetail(g);
    else drawList(g);
    if (have) {
      if (mode == TRADE || mode == CONFIRM) drawTrade(g);
      if (mode == CONFIRM) drawConfirm(g);
      if (mode == LETTER) drawLetter(g);
      if (mode == SEARCH) drawWheel(g);
    }
    if (refreshing) { bkToast(g, 130, "Asking the library..\nThis takes a moment"); refreshDrawn = true; }
    if (msgUntil) bkToast(g, 130, msg);
  }

  // "Refresh catalog" (docs/ereader.md §9.1): the nightly sync's books part, now (no dictionary)
  bool refreshing = false, refreshDrawn = false;
  void startRefresh() { refreshing = true; refreshDrawn = false; }
  void doRefresh() {
    refreshing = false;
    if (!netHasWifi()) { say("Set up Wi-Fi in the Attic first"); return; }
    LibSyncReport r = libSync(false, nullptr);
    libSyncTakeNews();   // said here instead
    if (r.result != LIB_OK) { say(r.result == LIB_NO_WIFI ? "Couldn't join Wi-Fi" : r.result == LIB_NO_CARD ? "Not enough memory" : "Couldn't reach the library"); return; }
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
  int refreshRow() const { return (int)lst.size() + 1; }   // the last tile, after the books

  // for tests
  int shown() const { return (int)lst.size(); }
  const char *shownId(int i) const { return i >= 0 && i < (int)lst.size() ? cat.book(lst[i]).id : ""; }
  int selected() const { return sel - 1; }   // the book chosen in the list (-1: the Search row)
  const char *modeName() const { static const char *N[] = {"list", "letter", "search", "detail", "trade", "confirm"}; return N[mode]; }
  int sortOrder() const { return order; }
  void markShelfDirty() { shelfDirty = true; }
  int tradeChoices() const { return loans.size(); }

 private:
  static const int COLS = 3, ROWS = 2, GRID_Y = 38, GRID_H = 104;   // two shelves of three covers
  static constexpr const char *WHEEL = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 '";
  static constexpr const char *LETTERS = "#ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  Catalog cat;
  bool have = false, shelfDirty = false;
  std::vector<int> lst;
  std::vector<std::string> shelf;   // the ids on the Tama
  CatOrder order = CAT_TITLE;
  Mode mode = LIST;
  int sel = 0, top = 0;   // sel 0 = Search, 1.. = books, then Refresh; top = the first shelf shown
  std::string query;
  int wheel = 0, letter = 1;
  uint32_t lastTurn = 0, seenChanges = 0;
  struct Loan { char id[13]; char title[96]; int percent; bool finished; };
  std::vector<Loan> loans;   // the trade list
  int tsel = 0;
  int fast = 0;
  char msg[64];
  uint32_t msgUntil = 0;
  void openTrade();
  bool tradeEvent(Ev e);
  void startTrade();
  void drawTrade(Canvas &g);
  void drawConfirm(Canvas &g);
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
  void drawCover(Canvas &g, const CatBook &b, int x, int y, int scale2, bool on) {
    const Thumb &th = thumb(b.id);
    bkCover(g, th.none ? nullptr : th.px.data(), 60, 90, x, y, scale2, on, b.id, b.title);
    if (onTama(b.id)) {   // a green ribbon across its foot
      int w = 60 * scale2 / 2, yy = y + 90 * scale2 / 2 - 22;
      g.fillRect(x - 2, yy, w + 4, 15, bookSkin().ink);
      g.fillRect(x - 2, yy + 1, w + 4, 13, bkIconColour(BI_CHECK));
      bkText(g, x, yy + 4, w, bookSkin().light == 16 ? col::WHITE : bookSkin().selText, "On Tama", false, TA_CENTRE);
    }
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

  // Two shelves of covers; the chosen one's title and author on the card below
  void drawList(Canvas &g) {
    const BookSkin &k = bookSkin();
    bkBack(g, 9);
    // the top: Search, the sign, the order
    bool on = sel == 0;
    g.fillCircle(17, 17, 13, k.ink);
    g.fillCircle(17, 17, 11, on ? k.sel : k.card);
    bkIconAt(g, 12, 12, BI_SEARCH, on ? k.selText : k.text);
    if (query.empty()) bkSign(g, 4, "Library", 2, 104);
    else bkPill(g, 36, 8, 146, ("\"" + query + "\"").c_str(), k.sign, k.light == 16 ? col::WHITE : k.selText);
    const char *ord = order == CAT_TITLE ? "A-Z" : order == CAT_AUTHOR ? "Author" : "New";
    int ow = bkTextW(ord) + 12;
    bkPill(g, SCREEN_W - 4 - ow, 8, ow, ord, k.card, k.text);
    // the shelves
    int cell = sel - 1, cells = lst.size() + 1, all = (cells + COLS - 1) / COLS;
    if (cell >= 0) {
      int r = cell / COLS;
      if (r < top) top = r;
      if (r >= top + ROWS) top = r - ROWS + 1;
    } else top = 0;
    for (int r = 0; r < ROWS; r++) bkShelf(g, GRID_Y + r * GRID_H + 90);
    for (int pass = 0; pass < 2; pass++)   // the chosen one last, over its neighbours
      for (int i = 0; i < ROWS * COLS && top * COLS + i < cells; i++) {
        int c = top * COLS + i, x = 18 + (i % COLS) * 72, y = GRID_Y + i / COLS * GRID_H;
        if ((c == cell) != (pass == 1)) continue;
        if (pass) y -= 5;
        if (c == (int)lst.size()) bkTile(g, x, y, 60, 90, pass, BI_REFRESH);
        else drawCover(g, cat.book(lst[c]), x, y, 2, pass);
      }
    bkScroll(g, SCREEN_W - 5, GRID_Y, ROWS * GRID_H - 6, top, ROWS, all);
    // what it is
    int y = GRID_Y + ROWS * GRID_H + 2;
    bkCard(g, 6, y, SCREEN_W - 13, 43, k.card);
    char a[64] = "", b[48] = "";
    const char *t1 = a, *t2 = b;
    int w2 = SCREEN_W - 34;
    if (cell < 0) {
      snprintf(a, sizeof a, "%s", query.empty() ? "Search titles and authors" : "Search again");
      if (lst.empty()) snprintf(b, sizeof b, "%s", query.empty() ? "No books in the catalog" : "No books match");
      else snprintf(b, sizeof b, "%d book%s", (int)lst.size(), lst.size() == 1 ? "" : "s");
    } else if (cell == (int)lst.size()) {
      snprintf(a, sizeof a, "Refresh catalog");
      snprintf(b, sizeof b, "Get the newest list of books");
    } else {
      const CatBook &bk = cat.book(lst[cell]);
      t1 = bk.title;
      t2 = bk.author;
      char tm[16];
      catReadingTime(bk.words, tm, sizeof tm);
      int tw = bkTextW(tm);
      bkText(g, SCREEN_W - 17 - tw, y + 26, tw + 2, k.accent, tm);
      w2 -= tw + 8;
    }
    bkText(g, 16, y + 10, SCREEN_W - 34, k.text, t1, true);
    bkText(g, 16, y + 26, w2, k.dim, t2, true);
    if (cell < 0) drawKeys(g, "turn", "browse", "click", "search", "B", "sort", "A", "back");
    else drawKeys(g, "turn", "browse", "click", "open", "B", "sort", "A", "back");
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
  void drawLetter(Canvas &g) {
    const BookSkin &k = bookSkin();
    bkCard(g, 6, 104, SCREEN_W - 13, 84, k.panel);
    bkSign(g, 94, order == CAT_AUTHOR ? "Jump to authors" : "Jump to titles", 1);
    drawSpin(g, LETTERS, letter, 150);
    drawKeys(g, "turn", "letter", "click", "jump", "A", "back");
  }
  // A row of characters on tiles, the chosen one big in the middle (cy)
  void drawSpin(Canvas &g, const char *set, int cur, int cy) {
    const BookSkin &k = bookSkin();
    int n = strlen(set);
    for (int d = -3; d <= 3; d++) {
      char c[4] = {set[((cur + d) % n + n) % n], 0};
      if (c[0] == ' ') c[0] = '_';   // a space
      int cx = SCREEN_W / 2 + d * 29 + (d < 0 ? -4 : d > 0 ? 4 : 0), r = d ? 12 : 17;
      g.fillRoundRect(cx - r, cy - r, 2 * r, 2 * r, 6, k.ink);
      g.fillRoundRect(cx - r + 1 + !d, cy - r + 1 + !d, 2 * r - 2 - 2 * !d, 2 * r - 2 - 2 * !d, 5, d ? k.card : k.sel);
      textMid(g, cx, cy, d ? 1 : 2, d ? k.dim : k.selText, c);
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
  void drawWheel(Canvas &g) {
    const BookSkin &k = bookSkin();
    int y = 176;
    bkCard(g, 5, y, SCREEN_W - 11, HINT_Y - 6 - y, k.panel);
    bkSign(g, y - 10, "Search", 1);
    g.fillRoundRect(14, y + 16, SCREEN_W - 29, 24, 7, k.ink);
    g.fillRoundRect(15, y + 17, SCREEN_W - 31, 22, 6, k.card);
    bkIconAt(g, 21, y + 22, BI_SEARCH, k.dim);
    char b[48];
    int room = SCREEN_W - 24 - 38;   // the end of what's typed always shows
    std::string q = query + "_";
    while (q.size() > 1 && bkTextW(q.c_str()) > room) q.erase(0, 1);
    bkText(g, 38, y + 24, room, k.text, q.c_str());
    drawSpin(g, WHEEL, wheel, y + 68);
    if (lst.empty()) snprintf(b, sizeof b, "No books match");
    else snprintf(b, sizeof b, "%d book%s", (int)lst.size(), lst.size() == 1 ? " matches" : "s match");
    bkText(g, 20, y + 95, SCREEN_W - 40, k.light == 16 ? col::WHITE : k.selText, b, false, TA_CENTRE);
    drawKeys(g, "click", "add", "A", "delete", "hold", "done");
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
  void drawDetail(Canvas &g) {
    const BookSkin &k = bookSkin();
    const CatBook &b = cat.book(lst[sel - 1]);
    bkBack(g);
    bkShelf(g, 160);
    drawCover(g, b, 15, 20, 3, true);   // 90 x 135
    // the title and author on a card beside it
    const int tx = 126, tw = SCREEN_W - 8 - tx - 9;
    int nt = bkCountLines(tw, b.title, 6), na = bkCountLines(tw, b.author, 2);
    int h = (nt + na) * 14 + 22, y = 14 + (136 - h) / 2;
    bkCard(g, tx - 9, y, SCREEN_W - 6 - tx + 9, h, k.card);
    bkLines(g, tx, y + 10, tw, k.text, b.title, 6, true);
    bkLines(g, tx, y + 14 + nt * 14, tw, k.dim, b.author, 2, true);
    // the rest about it
    char line[96], tm[16];
    h = 14 + 15 * (1 + (b.series[0] != 0) + (b.subtitle[0] != 0) + (b.added[0] != 0));
    y = 176 + (74 - h) / 2;
    bkCard(g, 6, y, SCREEN_W - 13, h, k.card);
    y += 10;
    catReadingTime(b.words, tm, sizeof tm);
    bkIconAt(g, 16, y - 1, BI_CLOCK, bkIconColour(BI_CLOCK));
    snprintf(line, sizeof line, "%s, %u words", tm, (unsigned)b.words);
    bkText(g, 32, y, SCREEN_W - 32 - 74, k.text, line, true);
    snprintf(line, sizeof line, "%.1f MB", b.size / 1048576.0);
    bkText(g, SCREEN_W - 68, y, 52, k.dim, line, false, TA_RIGHT);
    y += 15;
    if (b.series[0]) {
      if (b.seriesIndex[0]) snprintf(line, sizeof line, "%s, book %s", b.series, b.seriesIndex);
      else snprintf(line, sizeof line, "%s", b.series);
      bkIconAt(g, 16, y - 1, BI_MARKS, bkIconColour(BI_MARKS));
      bkText(g, 32, y, SCREEN_W - 48, k.text, line, true);
      y += 15;
    }
    if (b.subtitle[0]) {
      bkIconAt(g, 16, y - 1, BI_CHAPTERS, bkIconColour(BI_CHAPTERS));
      bkText(g, 32, y, SCREEN_W - 48, k.text, b.subtitle, true);
      y += 15;
    }
    if (b.added[0]) {
      static const char *MON[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
      int yy = 0, mm = 0, dd = 0;
      if (sscanf(b.added, "%d-%d-%d", &yy, &mm, &dd) == 3 && mm >= 1 && mm <= 12) snprintf(line, sizeof line, "Added %d %s %d", dd, MON[mm - 1], yy);
      else snprintf(line, sizeof line, "Added %s", b.added);
      bkIconAt(g, 16, y - 1, BI_PLUS, bkIconColour(BI_CHECK));
      bkText(g, 32, y, SCREEN_W - 48, k.dim, line);
    }
    // the button, and where in the list
    bool here = onTama(b.id);
    bkButton(g, 10, 256, 140, 30, here ? "Read" : "Borrow");
    snprintf(line, sizeof line, "%d / %d", sel, (int)lst.size());
    bkPill(g, 158, 262, 74, line, k.panel, k.light == 16 ? col::WHITE : k.selText);
    drawKeys(g, "turn", "next", "click", here ? "read" : "borrow", "A", "back");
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

void BrowseScreen::drawTrade(Canvas &g) {
  int n = loans.size(), rows = n < BK_ROWS ? n : BK_ROWS;
  int first = tsel < rows ? 0 : tsel - rows + 1;
  int y0 = bkPanel(g, "Tama's full: return which?", rows * BK_ROW + 1);
  for (int r = 0; r < rows; r++) {
    const Loan &l = loans[first + r];
    char p[16];
    if (l.finished) snprintf(p, sizeof p, "Finished");
    else snprintf(p, sizeof p, "%d%%", l.percent);
    BkRow row;
    row.icon = l.finished ? BI_CHECK : BI_DICT;
    bkRow(g, y0 + r * BK_ROW, first + r == tsel, l.title, p, row);
  }
  bkScroll(g, SCREEN_W - 13, y0, rows * BK_ROW - 2, first, rows, n);
  drawKeys(g, "turn", "pick", "click", "return it", "A", "keep");
}

void BrowseScreen::drawConfirm(Canvas &g) {
  const Loan &l = loans[tsel];
  char q[160];
  snprintf(q, sizeof q, "You're %d%% through %s. Return it?", l.percent, l.title);
  bkAsk(g, q, "yes", "no");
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
