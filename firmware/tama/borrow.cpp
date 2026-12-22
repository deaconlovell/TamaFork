// Borrowing, returning and trading (docs/ereader.md §7.2): a screen that does the work. Wi-Fi goes on for
// it and off after. Borrowing shows the download's progress, then "Borrowed <title>" and the book opens
// where Ber left off. A failure says why and changes nothing (a half download carries on the next time).
#include <stdio.h>
#include <string.h>
#include <vector>
#include "app.h"
#include "hal.h"
#include "library.h"
#include "net.h"
#include "reader.h"
#include "readerui.h"
#include "bookui.h"
#include "screens.h"
#include "tfn.h"

uint32_t libChanges = 0;   // goes up when a book comes or goes (lists on screen look again)

class LibTaskScreen : public Screen {
 public:
  LibTaskScreen() : Screen("Library task") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  bool coversScreen() const override { return true; }
  const char *music() const override { return ""; }

  // borrowId: the book to borrow ("" for a return only); returnId: one to return first ("" for none)
  void start(const char *borrowId, const char *borrowTitle, const char *returnId, const char *returnTitle) {
    snprintf(bId, sizeof bId, "%s", borrowId);
    snprintf(bTitle, sizeof bTitle, "%s", borrowTitle);
    snprintf(rId, sizeof rId, "%s", returnId);
    snprintf(rTitle, sizeof rTitle, "%s", returnTitle);
  }
  void enter() override {
    coverId[0] = 0;
    state = WORKING;
    drawn = false;
    done = total = 0;
    snprintf(line, sizeof line, "Joining Wi-Fi\xE2\x80\xA6");
    msg[0] = 0;
    shownAt = 0;
  }
  void leave() override {
    std::vector<uint16_t>().swap(cover);
  }

  bool animate(uint32_t now) override {
    if (state == WORKING && drawn) { work(); return true; }
    if (state == DONE && bId[0] && now - shownAt > 1500) { openBook(); return true; }
    return false;
  }
  bool event(Ev e) override {
    if (state == WORKING) return true;
    if (state == DONE && bId[0]) { if (e == EV_CLICK || e == EV_B || e == EV_A) openBook(); return true; }
    if (e == EV_CLICK || e == EV_A || e == EV_B || e == EV_ZOOM_OUT) app_pop();
    return true;
  }

  void draw(Canvas &g) override {
    const BookSkin &k = bookSkin();
    const char *id = bId[0] ? bId : rId, *name = bId[0] ? bTitle : rTitle;
    if (strcmp(coverId, id)) {   // (drawn many times during a download: the cover is read once)
      snprintf(coverId, sizeof coverId, "%s", id);
      if (!uiLoadThumb(id, cover)) cover.clear();
    }
    bkBack(g);
    bkSign(g, 8, state == FAILED ? "Oh no!" : state == DONE ? (bId[0] ? "Borrowed!" : "Returned!") : bId[0] ? "Borrowing" : "Returning");
    bkShelf(g, 190);
    bkCover(g, cover.empty() ? nullptr : cover.data(), 60, 90, 75, 50, 3, true, id, name);
    int lines = bkCountLines(SCREEN_W - 44, state == WORKING ? line : msg, 4);
    int h = 30 + (state == WORKING ? 14 + (total ? 14 : 0) : lines * 14), y = 206;
    bkCard(g, 10, y, SCREEN_W - 20, h, k.card);
    bkText(g, 22, y + 9, SCREEN_W - 44, k.text, name, true, TA_CENTRE);
    if (state == WORKING) {
      bkText(g, 22, y + 25, SCREEN_W - 44, k.dim, line, false, TA_CENTRE);
      if (total) bkBar(g, 22, y + 40, SCREEN_W - 44, (int)((uint64_t)100 * done / total));
      drawKeys(g, "A", "hold to stop");
      drawn = true;
    } else {
      bkLines(g, 22, y + 25, SCREEN_W - 44, k.dim, msg, 4, true, TA_CENTRE);
      if (state == DONE && bId[0]) drawKeys(g, "click", "read"); else drawKeys(g, "click", "ok");
    }
  }

  const char *outcome() const { return state == WORKING ? "working" : state == DONE ? "done" : "failed"; }
  const char *message() const { return msg; }

 private:
  enum State : uint8_t { WORKING, DONE, FAILED };
  State state = WORKING;
  bool drawn = false;
  char bId[13], bTitle[96], rId[13], rTitle[96];
  char line[64], msg[140];
  uint32_t done = 0, total = 0, shownAt = 0;
  char coverId[13] = "";
  std::vector<uint16_t> cover;
  static LibTaskScreen *self;

  static bool progress(uint32_t d, uint32_t t) {   // the screen, every half second
    static uint32_t lastAt = 0;
    self->done = d;
    self->total = t;
    if (hal_millis() - lastAt > 500 || d == t) {
      lastAt = hal_millis();
      snprintf(self->line, sizeof self->line, "Downloading: %u of %u KB", (unsigned)(d >> 10), (unsigned)(t >> 10));
      self->draw(hal_canvas());
      hal_present();
    }
    return !(hal_buttons() & BTN_A);   // hold A to stop
  }
  void show(const char *l) {
    snprintf(line, sizeof line, "%s", l);
    draw(hal_canvas());
    hal_present();
  }
  void fail(const char *m) {
    snprintf(msg, sizeof msg, "%s", m);
    state = FAILED;
    hal_wifi_off();
  }

  void work() {
    self = this;
    int pct = hal_battery_pct();
    if (bId[0] && pct >= 0 && pct < 15 && !hal_charging()) { fail("The battery's low. Charge the Tama, then borrow."); return; }
    if (!netHasWifi()) { fail("Set up Wi-Fi in the Attic's Settings first."); return; }
    if (!netJoin()) { fail("Couldn't join Wi-Fi. Try again when you're home."); return; }
    if (rId[0]) {
      show("Returning\xE2\x80\xA6");
      LibReply r = libReturn(rId);
      if (r.result != LIB_OK) { fail(r.message); return; }
      libChanges++;
      if (!bId[0]) {
        hal_wifi_off();
        snprintf(msg, sizeof msg, "Returned. Thank you!");
        state = DONE;
        return;
      }
    }
    show("Asking the library\xE2\x80\xA6");
    LibReply r = libCheckout(bId, progress);
    hal_wifi_off();
    if (r.result != LIB_OK) { fail(r.message); return; }
    libChanges++;
    if (r.title[0]) snprintf(bTitle, sizeof bTitle, "%s", r.title);
    snprintf(msg, sizeof msg, "Borrowed! It opens %s.", r.position ? "where you left off" : "at the start");
    state = DONE;
    shownAt = hal_millis();
  }
  void openBook() {
    char id[13];
    snprintf(id, sizeof id, "%s", bId);
    app_pop();
    readerOpen(id);
  }
};
LibTaskScreen *LibTaskScreen::self = nullptr;

static LibTaskScreen libTask;
void libTaskStart(const char *borrowId, const char *borrowTitle, const char *returnId, const char *returnTitle) {
  libTask.start(borrowId, borrowTitle, returnId, returnTitle);
  app_push(&libTask);
}
const char *libTaskOutcome() { return libTask.outcome(); }
const char *libTaskMessage() { return libTask.message(); }
bool libTaskShowing() { return app_top() == &libTask; }
