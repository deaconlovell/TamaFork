#include "tour.h"
#include <string.h>
#include "hal.h"
#include "ui.h"
#include "screens.h"
#include "checkin_ui.h"
#include "market.h"
#include "games.h"
#include "items.h"
#include "wallet.h"
#include "habits.h"
#include "pet.h"
#include "settings.h"
#include "sound.h"
#include "transition.h"
#include "reader.h"
#include "music.h"
#include "tour_art_data.h"

bool tourAuto = true;

// ---------------------------------------------------------------- what is remembered
static const char *KEY = "tours";
static const int WELCOME_COINS = 50;
struct TourSave { uint8_t version, on, coins; uint32_t seen; };   // coins: the welcome money was given (or never due)
static TourSave rec;
static void saveRec() { hal_save(KEY, &rec, sizeof rec); }

// ---------------------------------------------------------------- the steps
enum Where : uint8_t { NO, YES, WAIT };   // is the step's screen there? WAIT: something is still moving
#define E(x) (1UL << (x))
static const uint32_t TURN = E(EV_CW) | E(EV_CCW), CLICK = E(EV_CLICK), LONG = E(EV_LONG_CLICK), KA = E(EV_A), KB = E(EV_B), BLONG = E(EV_B_LONG),
                      ZIN = E(EV_ZOOM_STEP_IN) | E(EV_ZOOM_IN), ZOUT = E(EV_ZOOM_STEP_OUT) | E(EV_ZOOM_OUT);
struct Act {
  Where (*at)();
  uint32_t want;            // what goes on to the next step
  int turns = 0;            // ...after this many of them, and a moment's rest
  uint32_t allow = 0;       // what the screen also gets, without going on
  bool eat = false;         // the screen doesn't get `want`
  bool (*until)() = nullptr;     // go on when this is so, instead of at the press
  void (*begin)() = nullptr;
  bool (*when)() = nullptr;      // false: this step is left out
  bool (*guard)(Ev) = nullptr;   // false: not that press, now
};

static Screen *top() { return app_top(); }
static int st() { return top()->tourState(); }
static Where on(Screen *s, int state = 0) {
  if (top() != s) return NO;
  int v = st();
  return v < 0 ? WAIT : v == state ? YES : NO;
}
static Where onAny(Screen *s) { return top() != s ? NO : st() < 0 ? WAIT : YES; }

// ---- the welcome
static Where setup(int page) { return on(scrSetup, page); }
static Where atHome() { return top() == scrHome && petNamed() ? YES : NO; }
static Where atPlan() { return on(scrFloorPlan); }
static const int WELCOME_HOME = 8;    // the first step on Home: a replay starts there
static const Act WELCOME[] = {
  {[] { return setup(0); }, CLICK, 0, 0, true},
  {[] { return setup(0); }, CLICK},
  {[] { return setup(1); }, KB, 0, CLICK | KA, false, [] { return false; }},     // (another page: see follow())
  {[] { return setup(2); }, KB, 0, TURN | CLICK | KA, false, [] { return false; }},
  {[] { return setup(3); }, KB, 0, TURN | CLICK | KA, false, [] { return false; }},
  {[] { return setup(4); }, KB, 0, CLICK | KA, false, [] { return false; }},
  {[] { return on(scrHatch, 1) == YES ? YES : NO; }, CLICK},   // (while it hatches a click may hurry it)
  {[] { return onAny(scrName); }, KB, 0, TURN | CLICK | KA, false, [] { return petNamed() && top() != scrName; }},
  {atHome, CLICK, 0, 0, false, [] { return top() == scrStatus; }},
  {[] { return on(scrStatus); }, CLICK, 0, TURN, false, [] { return top() != scrStatus; }},
  {atHome, ZIN, 0, 0, false, [] { return top() == scrCycle; }},
  {[] { return onAny(scrCycle); }, KA, 0, 0, false, [] { return top() == scrHome; }},
  {atHome, ZOUT, 0, 0, false, [] { return top() == scrFloorPlan; }},
  {atPlan, TURN, 4},
  {atPlan, KA, 0, 0, false, [] { return top() == scrHome; }},
  {atHome, CLICK, 0, 0, true},
  {atHome, CLICK, 0, 0, true},
};

// ---- rooms that log habits: try it, undo it, put it right by hand
enum { RS_IDLE, RS_TOAST, RS_EDIT };   // HabitRoomScreen::tourState
static int wantRoom = 0;               // the room this tour is about (tourRoom)
static Where room(int state) { return top() == scrHabitRoom && habitRoomSlot() == wantRoom ? on(scrHabitRoom, state) : NO; }
static Where roomIdle() { return room(RS_IDLE); }
static Where roomToast() { return room(RS_TOAST); }
static Where roomEdit() { return room(RS_EDIT); }
static bool toasting() { return top() == scrHabitRoom && st() == RS_TOAST; }
static bool notToasting() { return top() == scrHabitRoom && st() != RS_TOAST; }
static bool isEditing() { return top() == scrHabitRoom && st() == RS_EDIT; }
static bool notEditing() { return top() == scrHabitRoom && st() != RS_EDIT; }
#define UNDO {roomToast, KA, 0, 0, false, notToasting}
#define EDIT {roomIdle, KB, 0, 0, false, isEditing}
#define SAVE {roomEdit, CLICK, 0, TURN, false, notEditing}
static const Act KITCHEN[] = {
  {roomIdle, TURN, 2},
  {roomIdle, CLICK, 0, TURN, false, toasting},
  UNDO, EDIT, SAVE,
  {roomIdle, CLICK, 0, 0, true},
};
static const Act BATHROOM[] = {{roomIdle, TURN, 1}, {roomIdle, CLICK, 0, TURN, false, toasting}, UNDO, EDIT, SAVE};

enum { BED_SLEEP, BED_WARDROBE, BED_TIDY };
static bool tidyOn() { return habitConfig(HABIT_TIDY).enabled; }
static void toBroom() { top()->tourDo(BED_TIDY); }
static const Act BEDROOM[] = {
  {roomIdle, CLICK, 0, 0, false, [] { return top() == scrSleepPick; }, [] { top()->tourDo(BED_SLEEP); }},
  {[] { return on(scrSleepPick); }, KA, 0, TURN, false, [] { return top() == scrHabitRoom; }},   // no click: nobody goes to sleep
  {roomIdle, TURN, 1, 0, true, nullptr, [] { top()->tourDo(BED_WARDROBE); }},
  {roomIdle, CLICK, 0, 0, false, toasting, toBroom, tidyOn},
  {roomToast, KA, 0, 0, false, notToasting, nullptr, tidyOn},
  {roomIdle, KB, 0, 0, false, isEditing, nullptr, tidyOn},
  {roomEdit, CLICK, 0, TURN, false, notEditing, nullptr, tidyOn},
};

// ---- the library and what's in it
static const Act LIBRARY[] = {{[] { return on(scrLibrary); }, TURN, 4}, {[] { return on(scrLibrary); }, CLICK, 0, TURN, true}};

enum { FS_FRESH, FS_RUNNING, FS_PAUSED, FS_TIMER };   // FocusScreen::tourState
static bool focusIs(int s) { return top() == scrFocus && st() == s; }
static const Act FOCUS[] = {
  {[] { return focusIs(FS_TIMER) ? YES : on(scrFocus, FS_FRESH); }, CLICK, 0, 0, false, [] { return focusIs(FS_RUNNING); },
   [] { top()->tourDo(TOUR_RESET); }},
  {[] { return on(scrFocus, FS_RUNNING); }, CLICK, 0, 0, false, [] { return focusIs(FS_PAUSED); }},
  {[] { return on(scrFocus, FS_PAUSED); }, LONG, 0, 0, false, [] { return focusIs(FS_FRESH); }},
  {[] { return on(scrFocus, FS_FRESH); }, KB, 0, 0, false, [] { return focusIs(FS_TIMER); }},
  {[] { return on(scrFocus, FS_TIMER); }, TURN, 3},
};

enum { MB_FIRST, MB_BORROW, MB_RETURNED };            // MyBooksScreen::tourDo
static Where atShelf() { return on(scrMyBooks); }
static const Act MYBOOKS[] = {
  {atShelf, TURN, 2, 0, false, nullptr, nullptr, [] { return myBooksCount() > 0; }},
  {atShelf, CLICK, 0, 0, true, nullptr, nullptr, [] { return !myBooksCount(); }},   // nothing to turn to yet
  {atShelf, LONG, 0, 0, true, nullptr, [] { top()->tourDo(MB_FIRST); }, [] { return myBooksCount() > 0; }},
  {atShelf, CLICK, 0, 0, false, nullptr, [] { top()->tourDo(MB_BORROW); }},
};

enum { BR_LIST, BR_DETAIL, BR_NONE };                 // BrowseScreen::tourState
static Where atList() { return on(scrBrowse, BR_LIST); }
#define CHAT(place) {place, CLICK, 0, 0, true}
static const Act BROWSE[] = {
  {atList, TURN, 5},
  CHAT(atList), CHAT(atList), CHAT(atList),
  {atList, KB},
  {atList, TURN, 0, 0, false, [] { return browseSelected() == -1; }},
  {atList, CLICK, 0, 0, false, [] { return top()->tourState() == BR_DETAIL; }, [] { top()->tourDo(1); }},
  {[] { return on(scrBrowse, BR_DETAIL); }, CLICK, 0, 0, true},
};

enum { RD_READ, RD_MENU, RD_OTHER };                  // ReaderScreen::tourState
static Where atPage() { return on(scrReader, RD_READ); }
static const Act READER[] = {
  {atPage, KB},
  {atPage, KA},
  {atPage, TURN, 3},
  {atPage, CLICK, 0, 0, false, [] { return top() == scrReader && st() == RD_MENU; }},
  {[] { return on(scrReader, RD_MENU); }, KA, 0, TURN, false, [] { return top() == scrReader && st() == RD_READ; }},
  {atPage, ZOUT, 0, 0, false, [] { return top() != scrReader; }},
};

enum { JB_CARDS, JB_RECORD, JB_STILL, JB_MENU, JB_EMPTY };   // JukeboxScreen::tourState; tourSel: the cards' level (0: the main ones)
static bool juke(int s) { return top() == scrMusic && st() == s; }
static Where atCards() { return on(scrMusic, JB_CARDS); }
static Where atRecord() { return on(scrMusic, JB_RECORD); }
static const Act JUKEBOX[] = {
  {[] { return top() == scrMusic && st() == JB_EMPTY ? NO : onAny(scrMusic); }, TURN, 3, 0, false, nullptr, [] { top()->tourDo(0); }},
  {atCards, CLICK, 0, 0, false, [] { return top()->tourSel() > 0; }, [] { top()->tourDo(1); }},
  CHAT(atCards), CHAT(atCards),
  {[] { return juke(JB_MENU) ? YES : atCards(); }, CLICK, 0, TURN | KA, false, [] { return juke(JB_RECORD); }, nullptr, nullptr,
   [](Ev e) { return e != EV_A || juke(JB_MENU) || top()->tourSel() > 0; }},   // (A at the top would ask to leave)
  {atRecord, TURN, 3, CLICK},
  {atRecord, KB, 0, 0, false, [] { return juke(JB_MENU); }},
  {[] { return on(scrMusic, JB_MENU); }, KA, 0, TURN, false, [] { return juke(JB_RECORD); }},
  {atRecord, BLONG},
  {atRecord, LONG, 0, 0, false, [] { return juke(JB_CARDS); }},
};

static Where atBestiary() { return onAny(scrBestiary); }
static const Act BESTIARY[] = {{atBestiary, TURN, 2}, {atBestiary, KB}, {atBestiary, CLICK, 0, 0, true}};

// ---- the check-in and the cycle page
enum { CI_TILES, CI_CARD };                           // CheckinScreen::tourState; tourSel: 1 on Next
enum { CI_OFF_NEXT, CI_ON_NEXT, CI_OPEN_CARD };       // ...::tourDo
static Where atTiles() { return on(scrCheckin, CI_TILES); }
static const Act CHECKIN[] = {
  {atTiles, TURN, 3},
  {atTiles, CLICK, 0, TURN, false, nullptr, [] { top()->tourDo(CI_OFF_NEXT); }, nullptr,
   [](Ev e) { return e != EV_CLICK || !top()->tourSel(); }},
  {atTiles, CLICK, 0, 0, false, nullptr, [] { top()->tourDo(CI_ON_NEXT); }},
  {[] { return top() == scrCheckin ? YES : NO; }, KA, 0, TURN | CLICK, false, [] { return top() == scrCheckin && st() == CI_TILES; },
   [] { top()->tourDo(CI_OPEN_CARD); }},
  {atTiles, KB, 0, 0, false, [] { return top() != scrCheckin; }},
};

enum { CY_CHECKIN, CY_PAST, CY_TODAY, CY_PATTERNS };  // CycleScreen::tourDo
static Where atCycle() { return on(scrCycle); }
#define WHEEL_CHAT {atCycle, CLICK, 0, TURN, true}   // the cards still scroll
static const Act CYCLE[] = {
  {atCycle, TURN, 1, 0, false, nullptr, [] { top()->tourDo(CY_CHECKIN); }},
  {atCycle, CLICK, 0, 0, false, [] { return top() == scrPastDays; }, [] { top()->tourDo(CY_PAST); }},
  {[] { return on(scrPastDays); }, KA, 0, TURN, false, [] { return top() == scrCycle; }},
  {atCycle, TURN, 1, 0, false, nullptr, [] { top()->tourDo(CY_TODAY); }},
  {atCycle, CLICK, 0, TURN, true, nullptr, [] { top()->tourDo(CY_TODAY); }}, WHEEL_CHAT, WHEEL_CHAT,
  {atCycle, CLICK, 0, 0, true, nullptr, [] { top()->tourDo(CY_PATTERNS); }},
};

// ---- out of the front door
static Where atSquare() { return on(scrOutdoor); }
static Where atWheel() { return on(scrCarnival); }
static const Act OUTDOORS[] = {{atSquare, TURN, 2}, {atSquare, CLICK, 0, TURN}};
static const Act CARNIVAL[] = {{atWheel, KB}, {atWheel, CLICK, 0, 0, false, nullptr, [] { top()->tourDo(0); }}};

static const Act MARKET[] = {
  {[] { return on(scrMarket); }, TURN, 3},
  {[] { return top() == scrShelf ? on(scrShelf) : on(scrMarket); }, CLICK, 0, TURN, false, [] { return top() == scrTry; },
   [] { top()->tourDo(0); }},
  {[] { return on(scrTry); }, CLICK, 0, 0, false, [] { return top() == scrShelf && cartCount() > 0; }},
  {[] { return on(scrShelf); }, KB, 0, 0, false, [] { return top() == scrTill; }},
  {[] { return on(scrTill); }, KA, 0, TURN, false, [] { return top() != scrTill; }},   // no click: nothing is paid for
};

static bool wearing() { for (int k = 0; k < WEAR_SLOTS; k++) if (itemWorn((ItemKind)k)) return true; return false; }
static Where atWardrobe() { return on(scrWardrobe); }
static const Act WARDROBE[] = {
  {atWardrobe, TURN, 2},
  {[] { return top() == scrPick ? YES : atWardrobe(); }, CLICK, 0, TURN, false, [] { return top() == scrWardrobe && wearing(); }},
  {atWardrobe, KB, 0, 0, false, [] { return top() == scrFit; }},
  {[] { return on(scrFit); }, KA, 0, TURN | CLICK, false, [] { return top() == scrWardrobe; }},
};
static Where atDecorate() { return on(scrDecorate); }
static const Act DECORATE[] = {{atDecorate, TURN, 3}, {atDecorate, CLICK, 0, TURN, true}};
static Where atAttic() { return on(scrSettings); }
static const Act ATTIC[] = {{atAttic, TURN, 3}, {atAttic, CLICK, 0, TURN, true}};

struct Tour { const TourLine *line; const Act *act; int n; bool practice; };
#define TOUR(L, A, P) {L, A, (int)(sizeof A / sizeof A[0]), P}
#define SAME(L, A) static_assert(sizeof L / sizeof L[0] == sizeof A / sizeof A[0], #A ": as many lines as steps")
SAME(LINES_WELCOME, WELCOME); SAME(LINES_KITCHEN, KITCHEN); SAME(LINES_BATHROOM, BATHROOM); SAME(LINES_BEDROOM, BEDROOM);
SAME(LINES_LIBRARY, LIBRARY); SAME(LINES_FOCUS, FOCUS); SAME(LINES_MYBOOKS, MYBOOKS); SAME(LINES_BROWSE, BROWSE);
SAME(LINES_READER, READER); SAME(LINES_JUKEBOX, JUKEBOX); SAME(LINES_BESTIARY, BESTIARY); SAME(LINES_CHECKIN, CHECKIN);
SAME(LINES_CYCLE, CYCLE); SAME(LINES_OUTDOORS, OUTDOORS); SAME(LINES_CARNIVAL, CARNIVAL); SAME(LINES_MARKET, MARKET);
SAME(LINES_WARDROBE, WARDROBE); SAME(LINES_DECORATE, DECORATE); SAME(LINES_SETTINGS, ATTIC);
static const Tour TOURS[TOUR_COUNT] = {
  TOUR(LINES_WELCOME, WELCOME, false), TOUR(LINES_KITCHEN, KITCHEN, true), TOUR(LINES_BATHROOM, BATHROOM, true),
  TOUR(LINES_BEDROOM, BEDROOM, true), TOUR(LINES_LIBRARY, LIBRARY, false), TOUR(LINES_FOCUS, FOCUS, true),
  TOUR(LINES_MYBOOKS, MYBOOKS, false), TOUR(LINES_BROWSE, BROWSE, false), TOUR(LINES_READER, READER, false),
  TOUR(LINES_JUKEBOX, JUKEBOX, false), TOUR(LINES_BESTIARY, BESTIARY, false), TOUR(LINES_CHECKIN, CHECKIN, true),
  TOUR(LINES_CYCLE, CYCLE, false), TOUR(LINES_OUTDOORS, OUTDOORS, false), TOUR(LINES_CARNIVAL, CARNIVAL, false),
  TOUR(LINES_MARKET, MARKET, true), TOUR(LINES_WARDROBE, WARDROBE, true), TOUR(LINES_DECORATE, DECORATE, false),
  TOUR(LINES_SETTINGS, ATTIC, false)};
static const TourLine SKIP_LINE = LINES_SKIP[0];

// ---------------------------------------------------------------- running one
static int cur = -1, step = 0;
static bool begun = false, advance = false, asking = false, replaying = false, wasShowing = false, clockOk = false;
static int askSel = 0, turned = 0, baseDepth = 0;
static uint32_t turnedAt = 0, nudgeAt = 0, startedAt = 0;
static uint8_t cartWas[32];
static int cartWasN = 0;
static int pending = -1;          // a replay, waiting for its screen to settle
static uint32_t pendingAt = 0;

static bool moving() { return zoomBusy() || transBusy(); }
static const Act &act() { return TOURS[cur].act[step]; }
static void setRoom(int id) {
  if (id == TOUR_KITCHEN) wantRoom = habitRoomSlotOf(0);
  else if (id == TOUR_BATHROOM) wantRoom = habitRoomSlotOf(1);
  else if (id == TOUR_BEDROOM) wantRoom = habitRoomSlotOf(2);
}
static bool here() { return cur >= 0 && begun && !app_asleep() && !moving() && act().at() == YES; }

bool tourShowing() { return here(); }
int tourBottom(int y) { return here() && !TOURS[cur].line[step].top ? 212 : y; }
int tourTop(int y) { return here() && TOURS[cur].line[step].top ? 107 : y; }
bool tourWantsRich() { return asking || here(); }
bool tourPractising() { return cur >= 0 && hal_practice; }
bool tourBubble() { return cur == TOUR_WELCOME && step == WELCOME_HOME; }
int tourNow() { return cur; }
int tourStep() { return step; }
bool tourAsking() { return asking; }
bool tourSeen(int id) { return rec.seen >> id & 1; }
bool tourAutoOn() { return rec.on; }

void tourBegin() {
  cur = pending = -1;
  asking = begun = advance = wasShowing = false;
  hal_practice = false;
  memset(&rec, 0, sizeof rec);
  if (hal_load(KEY, &rec, sizeof rec) == sizeof rec && rec.version == 1) return;
  // no record: a device as new (a Fresh start) gets the tours; one already in use doesn't
  memset(&rec, 0, sizeof rec);
  rec.version = 1;
  rec.on = !settings.setupDone && !(petAlive() && petNamed());
  rec.coins = !rec.on;
  if (rec.on) saveRec();
}

void tourSetAuto(bool on) {
  rec.on = on;
  if (on) { rec.seen |= 1UL << TOUR_WELCOME; }   // (a device in use has no need of the welcome)
  saveRec();
}

static void enterStep() {
  begun = advance = false;
  turned = 0;
  while (step < TOURS[cur].n && act().when && !act().when()) step++;
}

static void practiceStart() {
  cartWasN = cartCount();
  for (int i = 0; i < cartWasN; i++) cartWas[i] = (uint8_t)cartAt(i);
  if (cur == TOUR_MARKET) cartClear();
  hal_practice = true;
  if (cur == TOUR_WARDROBE)   // something to try on for every spot, lent for the tour
    for (int k = 0; k < WEAR_SLOTS; k++) itemLend((ItemKind)k);
}
static void practiceEnd() {   // what was saved is as it was: read it all back
  if (!hal_practice) return;
  hal_practice = false;
  habitsBegin(app_now(), clockOk);
  walletBegin();
  itemsBegin();
  if (cur == TOUR_CHECKIN) { petBegin(); checkinLoad(); }
  cartClear();
  for (int i = 0; i < cartWasN; i++) cartAdd(cartWas[i]);
  app_time_changed();
  while (app_depth() > baseDepth) app_pop();
  if (app_depth() == baseDepth) top()->tourDo(TOUR_RESET);
}

static void start(int id, bool again) {
  cur = id;
  step = id == TOUR_WELCOME && again ? WELCOME_HOME : 0;
  asking = false;
  replaying = again;
  baseDepth = app_depth();
  startedAt = hal_millis();
  if (TOURS[id].practice) practiceStart();
  enterStep();
  hal_log("[tour] %s\n", TOUR_NAMES[id]);
}
static void stop(bool seen) {
  if (cur < 0) return;
  practiceEnd();
  if (seen) { rec.seen |= 1UL << cur; saveRec(); }
  hal_log("[tour] %s %s\n", TOUR_NAMES[cur], seen ? "over" : "left");
  cur = -1;
  asking = begun = false;
  app_dirty();
}
static void next() {
  step++;
  if (step < TOURS[cur].n) enterStep();
  if (step >= TOURS[cur].n) stop(true);
  app_dirty();
}

void tourSleep() { if (cur > TOUR_WELCOME) stop(false); asking = false; }

// The welcome crosses many screens, some of which go back and forth (setup's pages), and the screen may
// go off half-way: pick the step that belongs to what is showing, the latest one not past this one first.
static void follow() {
  for (int i = step; i >= (replaying ? WELCOME_HOME : 0); i--) if (WELCOME[i].at() == YES) { if (i != step) { step = i; enterStep(); } return; }
  for (int i = step + 1; i < TOURS[cur].n; i++) if (WELCOME[i].at() == YES) { step = i; enterStep(); return; }
}

void tourAfter() {
  if (cur < 0 || asking || !begun) return;
  if (advance) { advance = false; next(); return; }
  if (zoomBusy()) return;
  const Act &a = act();
  if (a.until ? a.until() : a.turns && turned >= a.turns && hal_millis() - turnedAt > 700) next();
}

void tourTick(uint32_t now, bool ok) {
  clockOk = ok;
  if (app_asleep()) return;
  if (cur >= 0 && !asking) {
    tourAfter();
    if (cur >= 0 && !moving()) {
      Where w = act().at();
      if (w == NO) {
        if (cur == TOUR_WELCOME) { follow(); w = act().at(); }
        else stop(false);                       // gone somewhere else
      }
      if (cur >= 0 && w == YES && !begun) {
        begun = true;
        if (act().begin) act().begin();
        app_dirty();
      }
    }
  }
  if (cur < 0 && !moving() && !petAsleep()) {
    if (pending >= 0) {   // a replay: its screen may still be on its way (the wheel spins)
      setRoom(pending);
      const Act &a = TOURS[pending].act[pending == TOUR_WELCOME ? WELCOME_HOME : 0];
      if (a.at() == YES) { int id = pending; pending = -1; start(id, true); tourTick(now, ok); return; }
      if (now - pendingAt > 6000) pending = -1;
    } else if (tourAuto && rec.on) {
      for (int i = tourSeen(TOUR_WELCOME) ? 1 : 0; i < (tourSeen(TOUR_WELCOME) ? (int)TOUR_COUNT : 1); i++) {
        if (tourSeen(i)) continue;
        setRoom(i);
        bool go = TOURS[i].act[0].at() == YES;
        if (i == TOUR_WELCOME) go = go || atHome() == YES || on(scrHatch, 1) == YES || onAny(scrName) == YES;
        if (go) { start(i, false); tourTick(now, ok); return; }
      }
      if (!rec.coins && tourSeen(TOUR_WELCOME) && atHome() == YES) {   // the send-off, once, on Home where the counter shows
        rec.coins = 1;
        saveRec();
        walletEarn(WELCOME_COINS, "welcome");
        app_dirty();
      }
    }
  }
  bool show = here() || asking;
  if (show != wasShowing) { wasShowing = show; app_dirty(); }
  if (nudgeAt && (int32_t)(now - nudgeAt) > 260) { nudgeAt = 0; app_dirty(); }
}

static void nudge() { nudgeAt = hal_millis() | 1; app_dirty(); }

Ev tourFilter(Ev e) {
  if (cur < 0) return e;
  if (asking) {
    app_dirty();
    if (e == EV_CW || e == EV_CCW) { askSel ^= 1; soundPlay(SFX_TICK); }
    else if (e == EV_A || ((e == EV_CLICK || e == EV_LONG_CLICK) && !askSel)) { asking = false; soundPlay(SFX_BACK); }
    else if (e == EV_CLICK || e == EV_LONG_CLICK) { soundPlay(SFX_CLICK); stop(true); }
    return EV_NONE;
  }
  if (e == EV_ZOOM_END) return e;                 // the knob let go: a zoom finishes by itself
  const Act &a = act();
  uint32_t may = a.want | a.allow;
  bool knob = e == EV_ZOOM_STEP_IN || e == EV_ZOOM_STEP_OUT;
  if (moving()) return begun && knob && (may & E(e)) ? e : EV_NONE;
  if (!here()) return cur == TOUR_WELCOME && a.at() == NO ? e : EV_NONE;   // (setting the clock, the egg: no Dean, all as usual)
  if (e == EV_A_LONG) { asking = true; askSel = 0; soundPlay(SFX_CLICK); app_dirty(); return EV_NONE; }
  if (!top()->richButtons()) {
    if (e == EV_B_LONG) e = EV_B;
    if (e == EV_A_CW || e == EV_A_CCW) return EV_NONE;
  }
  if (e == EV_LONG_CLICK && !(may & E(e))) e = EV_CLICK;
  if (!(may & E(e)) || (a.guard && !a.guard(e))) { nudge(); return EV_NONE; }
  if (a.want & E(e)) {
    if (a.turns) { turned++; turnedAt = hal_millis(); }
    else if (!a.until) advance = true;
    if (a.eat) {
      soundPlay(e == EV_CLICK || e == EV_LONG_CLICK ? SFX_CLICK : SFX_TICK);
      if (cur == TOUR_MYBOOKS && e == EV_LONG_CLICK) top()->tourDo(MB_RETURNED);
      return EV_NONE;
    }
  }
  return e;
}

// ---------------------------------------------------------------- Dean and his box
static const uint16_t T_INK = 0x2888, T_CREAM = 0xFFBC, T_GOLD = 0xFE88, T_PINK = 0xF292;

static void dimAround(Canvas &g, int x0, int y0, int x1, int y1) {
  uint16_t *fb = g.getFramebuffer();
  for (int y = 0; y < SCREEN_H; y++) {
    uint16_t *row = fb + y * SCREEN_W;
    bool in = y >= y0 && y < y1;
    for (int x = 0; x < SCREEN_W; x++) {
      if (in && x == x0) { x = x1 - 1; continue; }
      uint16_t c = row[x];
      row[x] = ((c >> 2) & 0x39E7) + ((c >> 3) & 0x18E3);   // three eighths
    }
  }
}
static void portrait(Canvas &g, int x, int y, DeanFace f) {
  uint16_t *fb = g.getFramebuffer();
  for (int r = 0; r < DEAN_H; r++) memcpy(fb + (y + r) * SCREEN_W + x, DEAN_PX[f] + r * DEAN_W, DEAN_W * 2);
}
static void box(Canvas &g, int x, int y, int w, int h) {
  g.fillRoundRect(x, y, w, h, 6, T_INK);
  g.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 5, T_GOLD);
  g.fillRoundRect(x + 3, y + 3, w - 6, h - 6, 4, T_CREAM);
}
static void say(Canvas &g, int x, int y, int w, const char *s) {   // wrapped, 14 px a line
  char line[64];
  int n = 0;
  line[0] = 0;
  while (*s) {
    const char *e = strchr(s, ' ');
    int len = e ? (int)(e - s) : (int)strlen(s);
    char t[64];
    snprintf(t, sizeof t, "%s%s%.*s", line, n ? " " : "", len, s);
    if (n && textW(t, 1) > w) {
      textAt(g, x, y, 1, T_INK, line);
      y += 14;
      snprintf(line, sizeof line, "%.*s", len, s);
    } else strcpy(line, t);
    n = 1;
    s += len;
    while (*s == ' ') s++;
  }
  textAt(g, x, y, 1, T_INK, line);
}
static void button(Canvas &g, int x, int y, int w, int h, uint16_t fill, uint16_t c, const char *s) {
  g.fillRoundRect(x, y, w, h, 5, T_INK);
  g.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 4, fill);
  textAt(g, x + (w - textW(s, 1)) / 2, y + (h - 7) / 2, 1, c, s);
}

void tourDraw(Canvas &g) {
  if (asking) {
    dimAround(g, 0, 0, 0, 0);
    box(g, 15, 85, 210, 152);
    portrait(g, 24, 94, SKIP_LINE.face);
    say(g, 98, 97, 122, SKIP_LINE.say);
    const char *bar = strchr(SKIP_LINE.act, '|');
    char no[32];
    snprintf(no, sizeof no, "%.*s", (int)(bar - SKIP_LINE.act), SKIP_LINE.act);
    button(g, 27, 172, 186, 24, askSel ? T_CREAM : T_PINK, askSel ? T_INK : col::WHITE, no);
    button(g, 27, 202, 186, 24, askSel ? T_PINK : T_CREAM, askSel ? col::WHITE : T_INK, bar + 1);
    return;
  }
  if (!here()) return;
  const TourLine &l = TOURS[cur].line[step];
  int x0 = l.x0, y0 = l.y0, x1 = l.x1, y1 = l.y1;
  if (tourBubble()) homeBubbleRect(x0, y0, x1, y1);
  else if (!x1) top()->tourSpot(x0, y0, x1, y1);
  dimAround(g, x0, y0, x1, y1);
  if (x1 > x0)
    for (int i = 0; i < 3; i++) g.drawRect(x0 - i, y0 - i, x1 - x0 + 2 * i, y1 - y0 + 2 * i, i == 2 ? T_INK : T_GOLD);
  int y = l.top ? 26 : 215;
  box(g, 4, y, 232, 78);
  portrait(g, 9, y + 4, l.face);
  const char *text = l.say;
  if (cur == TOUR_WELCOME && replaying && step == TOURS[cur].n - 1) text = "That's it! Have fun, you two!";   // no money the second time
  say(g, 80, y + 5, 150, text);
  bool flash = nudgeAt != 0;
  button(g, 78, y + 60, 153, 15, flash ? T_GOLD : T_PINK, flash ? T_INK : col::WHITE, l.act);
}

// ---------------------------------------------------------------- Attic > Tutorials
const char *tourReplay(int id) {
  if (cur >= 0) stop(false);
  bool pet = petAlive() && petNamed();
  if (!clockOk) return "Set the clock first";
  if (!pet && id != TOUR_SETTINGS) return "It needs a pet first";
  static char book[16];
  if (id == TOUR_READER && !readerFirstBook(book)) return "Borrow a book first";
  if (id == TOUR_BROWSE && !hal_file_exists("/books/catalog.json")) return "No library list yet";
  if (id == TOUR_JUKEBOX && !musicHasSongs()) return "No songs yet";
  if (id == TOUR_KITCHEN || id == TOUR_BATHROOM) {
    bool any = false;
    static const HabitID IN[2][3] = {{HABIT_WATER, HABIT_FOOD, HABIT_COFFEE}, {HABIT_TEETH, HABIT_SHOWER, HABIT_SHOWER}};
    for (HabitID h : IN[id == TOUR_BATHROOM]) any = any || habitConfig(h).enabled;
    if (!any) return "Its habits are off";
  }
  app_jump(id == TOUR_WELCOME || id == TOUR_DECORATE ? 1 : id == TOUR_CYCLE || id == TOUR_CHECKIN ? 2 : 0);
  switch (id) {
    case TOUR_KITCHEN: habitRoomOpen(habitRoomSlotOf(0)); break;
    case TOUR_BATHROOM: habitRoomOpen(habitRoomSlotOf(1)); break;
    case TOUR_BEDROOM: habitRoomOpen(habitRoomSlotOf(2)); break;
    case TOUR_WARDROBE: habitRoomOpen(habitRoomSlotOf(2)); app_push(scrWardrobe); break;
    case TOUR_LIBRARY: app_push(scrLibrary); break;
    case TOUR_FOCUS: app_push(scrLibrary); app_push(scrFocus); top()->tourDo(TOUR_RESET); break;
    case TOUR_MYBOOKS: app_push(scrLibrary); app_push(scrMyBooks); break;
    case TOUR_BROWSE: app_push(scrLibrary); app_push(scrMyBooks); browseOpen(); break;
    case TOUR_READER: app_push(scrLibrary); app_push(scrMyBooks); readerOpen(book); break;
    case TOUR_JUKEBOX: app_push(scrLibrary); app_push(scrMusic); break;
    case TOUR_BESTIARY: app_push(scrLibrary); app_push(scrBestiary); break;
    case TOUR_CHECKIN: checkinOpen(checkinTodayDay()); break;
    case TOUR_OUTDOORS: app_push(scrOutdoor); break;
    case TOUR_CARNIVAL: app_push(scrOutdoor); app_push(scrCarnival); break;
    case TOUR_MARKET: app_push(scrOutdoor); app_push(scrMarket); break;
    case TOUR_DECORATE: app_push(scrDecorate); break;
    case TOUR_SETTINGS: app_push(scrSettings); break;
    default: break;
  }
  pending = id;
  pendingAt = hal_millis();
  return nullptr;
}
