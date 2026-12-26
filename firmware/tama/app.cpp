#include "app.h"
#include "screens.h"
#include "checkin_ui.h"
#include "settings.h"
#include "ui.h"
#include "pet.h"
#include "habits.h"
#include "wallet.h"
#include "items.h"
#include "games.h"
#include "transition.h"
#include "net.h"
#include "music.h"
#include "musicsync.h"
#include "library.h"
#include "sound.h"
#include "room.h"
#include "tour.h"
#include "batlog.h"

static InputDecoder input;
static Screen *stack[8];
static int depth = 0;
static int zoomIdx = 1;                 // index into zoomLevels; 1 = Home
static Screen *zoomLevels[3];
static bool homing = false;  // going straight home: no flying out of rooms on the way
static bool dirty = true;
static bool asleep = false;
static bool sleepBlocked = false;
static bool sleepQuiet = false;         // asleep and the knob has been let go
static bool wakeGuard = false;          // after waking: ignore input until everything is let go
static uint32_t guardQuietSince = 0;
static uint32_t lastInput = 0;
static uint32_t lastClockRead = 0, lastBattery = 0;
static bool clockForce = true;
static DateTime now = {2026, 1, 1, 0, 0, 0};
static bool timeOk = false;
static int lastMinute = -1, lastBatPct = -2;

Screen *app_top() { return depth ? stack[depth - 1] : nullptr; }
int app_depth() { return depth; }
bool app_asleep() { return asleep; }
uint32_t app_coins() { return walletCoins(); }
bool app_time_ok() { return timeOk; }
const DateTime &app_now() { return now; }
void app_dirty() { dirty = true; }
void app_block_sleep(bool on) {
  if (sleepBlocked && !on) lastInput = hal_millis();  // the screen-off countdown starts now, not back then
  sleepBlocked = on;
}
// The jukebox's lists first (they are the biggest), then the rooms' pictures (decision 144).
bool app_make_room(size_t need) {
  if (hal_big_largest() < need) musicRest();
  if (hal_big_largest() < need) roomsRest();
  bool ok = hal_big_largest() >= need;
  if (!ok) hal_log("[memory] wanted %u KB in one piece, only %u\n", (unsigned)(need >> 10), (unsigned)(hal_big_largest() >> 10));
  return ok;
}
void app_inject(Ev e) { input.inject(e); }
void app_time_changed() { clockForce = true; }

void app_push(Screen *s) {
  if (depth >= (int)(sizeof stack / sizeof stack[0])) return;
  stack[depth++] = s;
  s->enter();
  hal_log("[ui] open %s\n", s->title);
  dirty = true;
}

void app_pop() {
  if (depth <= 1) return;
  Screen *s = stack[--depth];
  s->leave();
  hal_log("[ui] back to %s\n", app_top()->title);
  dirty = true;
  // left a room for the dollhouse: fly back out of it
  if (!homing && depth == 1 && stack[0] == scrFloorPlan && s->houseRoom() >= 0) zoomRoom(s->houseRoom(), false, s->backdropDim());
}

// animate: fly between the dollhouse and Home (not when waking up). head: Home <-> the mood form
// dives into the pet's head (or backs out of it), whether by the knob or a button.
static void setZoom(int z, bool animate = false, bool head = false) {
  if (z < 0 || z > 2 || (z == zoomIdx && stack[0] == zoomLevels[z])) return;
  if ((animate || head) && depth == 1 && zoomIdx + z == 3) {
    int hx, hy;
    homePetHead(hx, hy);
    transStart(z == 2 ? TR_HEAD_IN : TR_HEAD_OUT, hx, hy);
  }
  stack[0]->leave();
  int from = zoomIdx;
  zoomIdx = z;
  stack[0] = zoomLevels[z];
  stack[0]->enter();
  hal_log("[ui] zoom to %s\n", stack[0]->title);
  dirty = true;
  if (animate && depth == 1 && from + z == 1) zoomTransition(z == 1);  // floor plan <-> Home
}

static int zoomP;
void app_zoom_to(int level) { zoomP = 0; setZoom(level, true); }
void app_home() {
  zoomP = 0;
  homing = true;
  while (depth > 1) app_pop();
  homing = false;
  setZoom(1);
}

void app_jump(int level) { app_home(); setZoom(level); }

void app_sleep_now() {
  if (asleep) return;
  tourSleep();   // practice is put back before anything runs with the screen off
  asleep = true;
  sleepQuiet = false;
  hal_backlight(0);
  hal_log("[sleep] screen off\n");
}

// Waking fades the screen in from black over FADE_MS (spec 5.5): the backlight rises once Home is drawn.
static const uint32_t FADE_MS = 300;
static bool fading = false;
static uint32_t fadeT0 = 0;
static void fadeStep(uint32_t t) {
  if (!fading || dirty) return;  // wait for the first frame to be on the screen
  if (!fadeT0) fadeT0 = t;
  float k = (t - fadeT0) / (float)FADE_MS;
  if (k >= 1) { fading = false; hal_backlight(settingsBacklight()); return; }
  hal_backlight((uint8_t)(settingsBacklight() * k * k));  // eyes see light roughly squared
}

static void wake(uint32_t t) {
  asleep = false;
  if (petAsleep()) petWake(now);  // put to bed: a click wakes it early (spec 6.4)
  if (!playerActive() || settings.jukeAll) app_home();   // music in the jukebox: wake up still in it (decision 102)
  wakeGuard = true;
  guardQuietSince = t;
  lastInput = t;
  clockForce = true;
  dirty = true;
  fading = true;   // the backlight comes up after Home is drawn
  fadeT0 = 0;
  hal_log("[sleep] awake\n");
}

static void doBShortcut() {
  switch (settings.bAction) {
    case B_SCREEN_OFF: app_sleep_now(); break;
    case B_SETTINGS: if (app_top() != scrSettings) app_push(scrSettings); break;
    case B_SET_CLOCK: if (app_top() != scrSetClock) app_push(scrSetClock); break;
  }
}

// Hold + turn: the zoom follows the knob a click at a time. zoomP counts the clicks toward the next
// level (+ in, - out); at ZOOM_CLICKS the level changes. Let go part-way and it finishes if at
// least half-way there, else slides back. Only the floor plan <-> Home zoom has pictures so far.
static bool zoomPictured(int from, int p) { return (from == 1 && p < 0) || (from == 0 && p > 0); }
static float zoomPos(int from, int p) {  // 0 = the dollhouse, 1 = Home
  return from == 1 ? 1 - (float)-p / InputDecoder::ZOOM_CLICKS : (float)p / InputDecoder::ZOOM_CLICKS;
}

// The whoosh follows the dial (decision 110): a quarter a click, so a quick turn runs them into one
// whoosh and a slow one moves it along a click at a time. Turning back plays the other one's part.
static void zoomWhoosh(int was, int now) {
  const int N = InputDecoder::ZOOM_CLICKS;
  int a = was < 0 ? -was : was, b = now < 0 ? -now : now;
  Sfx s = now > was ? SFX_ZOOM_IN : SFX_ZOOM_OUT;   // which way the picture is moving
  if (b > a) soundScrub(s, a, b, N);                 // further on
  else if (b < a) soundScrub(s, N - a, N - b, N);    // back: the other whoosh, from as far along
}

static void zoomInput(Ev e) {
  if (zoomInRoom()) return;  // flying into or out of a room: let it finish
  if (!zoomBusy() && !(depth == 1 && app_top()->zoomable())) { zoomP = 0; return; }
  if (e == EV_ZOOM_END) {
    if (zoomP && zoomPictured(zoomIdx, zoomP)) {
      bool go = 2 * (zoomP < 0 ? -zoomP : zoomP) >= InputDecoder::ZOOM_CLICKS;
      float here = zoomPos(zoomIdx, zoomP), back = zoomIdx == 1 ? 1.f : 0.f;
      zoomWhoosh(zoomP, go ? (zoomP > 0 ? 1 : -1) * InputDecoder::ZOOM_CLICKS : 0);   // the rest of it
      if (go) setZoom(zoomIdx + (zoomP > 0 ? 1 : -1));  // the level changes now; the picture catches up
      zoomGlide(here, go ? 1 - back : back);
    } else zoomHide();
    zoomP = 0;
    return;
  }
  // still gliding from before: the next step carries on from wherever the picture is
  int was = zoomP;
  zoomP += e == EV_ZOOM_STEP_IN ? 1 : -1;
  int to = zoomIdx + (zoomP > 0 ? 1 : -1);
  if (zoomP && (to < 0 || to > 2)) { zoomP = 0; zoomHide(); return; }  // nothing further that way
  if (zoomPictured(zoomIdx, zoomP ? zoomP : was)) zoomWhoosh(was, zoomP);
  if (zoomP >= InputDecoder::ZOOM_CLICKS || zoomP <= -InputDecoder::ZOOM_CLICKS) {
    bool pictured = zoomPictured(zoomIdx, zoomP);
    float end = zoomP > 0 ? 1.f : 0.f;
    if (!pictured) { zoomHide(); soundPlay(to > zoomIdx ? SFX_ZOOM_IN : SFX_ZOOM_OUT); }   // no picture: all at once
    setZoom(to, false, true);
    if (pictured) zoomGlide(end, end);  // the last step glides there too, then the zoom leaves itself
    zoomP = 0;
    return;
  }
  if (zoomP && zoomPictured(zoomIdx, zoomP)) zoomShow(zoomPos(zoomIdx, zoomP));
  else if (!zoomP && zoomBusy() && zoomIdx <= 1) zoomGlide(zoomIdx, zoomIdx);  // turned back: slide home
  else zoomHide();
}

static void dispatch(Ev e) {
  Screen *top = app_top();
  if (e == EV_ZOOM_STEP_IN || e == EV_ZOOM_STEP_OUT || e == EV_ZOOM_END) {
    if (top->ownsZoomSteps() && top->event(e)) { dirty = true; return; }   // a screen with its own use (the reader)
    zoomInput(e); dirty = true; return;
  }
  if (e == EV_CW || e == EV_CCW) soundPlay(SFX_TICK);
  else if (e == EV_CLICK && !top->wantsPress()) soundPlay(SFX_CLICK);   // (a game playing makes its own)
  else if (e == EV_A) soundPlay(SFX_BACK);
  if (top->event(e)) { dirty = true; return; }
  if (e == EV_LONG_CLICK) { dispatch(EV_CLICK); return; }  // screens without a long click: a normal click
  switch (e) {
    case EV_A:
      if (depth > 1) app_pop();
      else if (zoomIdx != 1) setZoom(1, true);
      break;
    case EV_B: doBShortcut(); break;
    case EV_ZOOM_IN:
    case EV_ZOOM_OUT:
      if (zoomBusy()) zoomHide();
      if (app_depth() == 1 && app_top()->zoomable()) {
        int to = zoomIdx + (e == EV_ZOOM_IN ? 1 : -1);
        if (to >= 0 && to <= 2) soundPlay(e == EV_ZOOM_IN ? SFX_ZOOM_IN : SFX_ZOOM_OUT);   // a whole level: all of it
        setZoom(to, true);
      }
      break;
    default: break;
  }
}

static void readClock(uint32_t t) {
  if (!clockForce && t - lastClockRead < 1000) return;
  clockForce = false;
  lastClockRead = t;
  DateTime d;
  bool ok = hal_rtc_read(d) && dtValid(d);
  if (ok) now = d;
  if (ok != timeOk || (ok && d.mi != lastMinute)) dirty = true;
  timeOk = ok;
  lastMinute = ok ? d.mi : -1;
  // Days count only once the first setup is done: the egg's day 1 is the day setup finishes, however
  // long the setup screen waited (a pet from before setup existed is named, and finishes it on Home).
  bool counting = timeOk && settings.setupDone;
  int before = petAlive() ? petSpecies() * 100 + petDay() : 0;
  petUpdate(now, counting);
  if ((petAlive() ? petSpecies() * 100 + petDay() : 0) != before) dirty = true;
  if (habitsUpdate(now, counting, petDay(), petWakeMinute(), petSleepMinute(), petAsleep())) dirty = true;
  if (counting && walletHabitsUpdate()) dirty = true;
}

static void readBattery(uint32_t t) {
  if (lastBatPct != -2 && t - lastBattery < 30000) return;
  lastBattery = t;
  int p = hal_battery_pct();
  if (p != lastBatPct) { lastBatPct = p; dirty = true; }
}

static bool backdropOn;
bool app_backdrop() { return backdropOn; }

static bool deanDrawn = false;   // he is on the canvas now
static void drawTop(Canvas &g) {
  Screen *top = app_top();
  // inside a room opened from the dollhouse, its menus sit over the room, dimmed
  backdropOn = depth > 1 && stack[0] == scrFloorPlan && stack[1]->houseRoom() >= 0 && !zoomBusy() && !top->coversScreen();
  if (!backdropOn && !top->coversScreen()) g.fillScreen(col::BLACK);  // (8 ms on the board: skip it when we can)
  if (backdropOn) drawBackdrop(g, stack[1]->houseRoom(), top->backdropDim());
  textCheckBegin();
  top->draw(g);
  textCheckEnd(top->title);
  if (top->showHud()) drawHud(g);
  deanDrawn = false;
}
void app_undraw_tour() { if (deanDrawn && depth) drawTop(hal_canvas()); }

static void render() {
  Canvas &g = hal_canvas();
  if (transBusy() && !transWantsPicture()) {  // a transition between two kept pictures
    if (transDraw(g, hal_millis())) { hal_present(); dirty = false; return; }
  }
  drawTop(g);
  if (tourShowing() || tourAsking()) { tourDraw(g); deanDrawn = true; }
  if (transWantsPicture()) {  // the screen we are going to: keep it, and show the first step instead
    transKeep(g);
    transDraw(g, hal_millis());
  }
  hal_present();
  dirty = false;
}

void app_setup() {
  hal_begin();
  hal_low_memory = musicRest;   // a big buffer that doesn't fit: the jukebox's lists make way (decision 144)
  settingsLoad();
  petBegin();
  walletBegin();
  itemsBegin();
  scoresLoad();
  habitsBegin(now, false);
  checkinLoad();
  netBegin();
  musicSyncBegin();
  tourBegin();
  batLogBegin();
  zoomLevels[0] = scrFloorPlan;
  zoomLevels[1] = scrHome;
  zoomLevels[2] = scrCycle;
  depth = 0;
  zoomIdx = 1;
  app_push(scrHome);
  uint32_t t = hal_millis();
  readClock(t);
  readBattery(t);
  render();
  hal_backlight(settingsBacklight());
  lastInput = t;
  hal_log("[app] ready. screen off after %s, B = %s\n", SLEEP_NAMES[settings.sleepIdx],
          B_ACTION_NAMES[settings.bAction]);
}

void app_loop() {
  uint32_t t = hal_millis();
  int clicks = hal_enc_take();
  uint8_t raw = hal_buttons();
  input.rich = !asleep && app_top() && (app_top()->richButtons() || tourWantsRich());
  input.update(t, clicks, raw);
  bool activity = clicks != 0 || raw != 0;
  musicService();   // the music reads ahead from the card, screen on or off
  {   // the background music: the top screen's, or the one below it that has some (decision 113)
    const char *key = nullptr;
    for (int i = depth - 1; i >= 0 && !key; i--) key = stack[i]->music();
    soundMusic(app_asleep() ? nullptr : key);   // none with the screen off
  }
  soundService(t);

  if (asleep) {
    readClock(t);  // the day, habits and the pet's bedtime timer go on with the screen off
    batLogTick(now, timeOk, false);
    if (netDue(now, timeOk, t)) {   // the internet's clock and weather, while nobody's looking (spec 20)
      bool clockSet = false;
      netSync(now, timeOk, clockSet);
      if (clockSet) { clockForce = true; readClock(hal_millis()); }
    } else if (musicSyncDue(now, timeOk, t)) {   // the nightly music sync (spec 20.4): off until Ber turns it on
      // a click stops it (so the device wakes at once); it carries on the next time the screen is off tonight
      MusicSyncReport m = musicSyncRun(false, now, [](const char *, uint64_t, uint64_t) { return !(hal_buttons() & BTN_PUSH); });
      // then the books (docs/ereader.md §9.1): progress, catalog, covers; the dictionary only while charging
      if (m.result != MS_STOPPED && m.result != MS_NO_WIFI && m.result != MS_NO_CARD)
        libSync(hal_charging(), [](uint32_t, uint32_t) { return !(hal_buttons() & BTN_PUSH); });
    }
    // Only a click of the knob wakes it (decision 143): A, B and turns happen by accident in a pocket.
    bool push = raw & BTN_PUSH;
    for (Ev e = input.next(); e != EV_NONE; e = input.next()) push |= e == EV_PRESS || e == EV_CLICK || e == EV_LONG_CLICK;
    // The click that put it to sleep may still be held: wait for it to be let go.
    if (!sleepQuiet) { if (!(raw & BTN_PUSH)) sleepQuiet = true; return; }
    if (push) wake(t);
    else if (!TAMA_NO_SLEEP && !playerPlaying() && hal_idle_sleep()) wake(hal_millis());   // music keeps it awake
    return;
  }

  readClock(t);
  readBattery(t);
  batLogTick(now, timeOk, true);

  if (wakeGuard) {
    // Drop everything until all buttons have been let go for a moment.
    if (activity) guardQuietSince = t;
    input.clear();
    if (t - guardQuietSince >= 150) wakeGuard = false;
  } else {
    for (Ev e = input.next(); e != EV_NONE; e = input.next()) {
      lastInput = t;
      if (e == EV_PRESS && !app_top()->wantsPress()) continue;  // most screens act on the release
      if (petAsleep() && app_top() != scrGoodnight) {   // woken early
        petWake(now);
        dirty = true;
        if (!playerActive() || settings.jukeAll) { app_home(); continue; }   // in the jukebox with music on: stay, and use the press
      }
      e = tourFilter(e);   // during a tour, only what its step is about
      if (e == EV_NONE) continue;
      bool knob = e == EV_ZOOM_STEP_IN || e == EV_ZOOM_STEP_OUT || e == EV_ZOOM_END;
      if (transBusy() && !knob) transEnd();  // skip to the new screen, then act on it
      dispatch(e);
      tourAfter();
      if (transBusy() && zoomBusy()) transEnd();  // the knob carried on to the dollhouse zoom
      if (asleep) { input.clear(); return; }
    }
  }
  if (activity) lastInput = t;
  // What the inputs just did took time, and may have noted it (a timer stopped, a volume shown): look at the clock
  // again, or "now" would be before "then" and the difference four billion (pausing the focus timer put the screen out).
  t = hal_millis();

  uint32_t sleepMs = settingsSleepMs();
  if (sleepMs && app_top() && app_top()->sleepAfterMs()) sleepMs = app_top()->sleepAfterMs();   // the reader: 3 min
  if (sleepMs && sleepMs < 3 * 60000u && (tourShowing() || tourAsking())) sleepMs = 3 * 60000u;   // Dean is talking: time to read
  if (!TAMA_NO_SLEEP && sleepMs && !sleepBlocked && t - lastInput >= sleepMs) {
    app_sleep_now();
    return;
  }
  // The nightly music sync runs with the screen off: left alone 10 minutes when it's due, the screen goes off
  // (even with the screen-off timer off), and the sleep branch above starts it.
  static uint32_t syncLookAt = 0;
  if (!sleepBlocked && t - lastInput >= 10 * 60 * 1000UL && t - syncLookAt >= 30000) {
    syncLookAt = t;
    if (musicSyncDue(now, timeOk, t)) { app_sleep_now(); return; }
  }
  if (timeOk && walletHabitsUpdate()) dirty = true;  // a log just now: its coins show at once
  tourTick(t, timeOk);
  t = hal_millis();   // (as above)
  if (hudAnimating(t)) dirty = true;
  if (app_top()->animate(t)) dirty = true;
  if (transBusy()) dirty = true;
  static uint32_t slideDrawn = 0;   // a picked name sliding to show its end (decision 132): 25 steps a second
  if (textSliding(t) && t - slideDrawn >= 40) dirty = true;
  if (dirty) slideDrawn = t;
  if (dirty) render();
  fadeStep(hal_millis());
}
