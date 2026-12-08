#include "screens.h"
#include "settings.h"
#include "ui.h"
#include "pet.h"
#include <stdio.h>

// ---------------------------------------------------------------- Home
static void drawEgg(Canvas &g, int cx, int groundY) {
  int cy = groundY - 44;
  g.fillCircle(cx, cy + 8, 34, col::CREAM);
  g.fillCircle(cx, cy - 12, 26, col::CREAM);
  g.fillRect(cx - 26, cy - 12, 53, 20, col::CREAM);
  g.drawLine(cx - 20, cy, cx - 8, cy - 8, col::WARN);
  g.drawLine(cx - 8, cy - 8, cx + 2, cy + 2, col::WARN);
  g.drawLine(cx + 2, cy + 2, cx + 14, cy - 6, col::WARN);
}

static void drawShadow(Canvas &g, int cx, int y, int rx) {
  for (int dy = -3; dy <= 3; dy++) {
    int w = rx * (16 - dy * dy) / 16;  // a squashed ellipse
    g.drawFastHLine(cx - w, y + dy, 2 * w, col::MID);
  }
}

struct HomeScreen : Screen {
  static const int GROUND = 262;      // where the pet's feet are
  static const int MIN_X = 70, MAX_X = 170;
  // what the pet is doing right now
  uint8_t act = ACT_IDLE;
  uint32_t actStart = 0, actUntil = 0, lastT = 0;
  float x = SCREEN_W / 2, targetX = SCREEN_W / 2;
  int lastFrame = -1, lastX = -1;

  HomeScreen() : Screen("Home") {}
  bool event(Ev e) override {
    if (e == EV_CLICK) { app_push(scrSettings); return true; }
    return false;
  }
  void enter() override { lastFrame = -1; actUntil = 0; }

  void start(uint8_t a, uint32_t now, uint32_t ms) {
    act = a;
    actStart = now;
    actUntil = now + ms;
  }
  // Pick the next thing to do: mostly stand about, sometimes wander or do a little move.
  void decide(uint32_t now) {
    const Sprite &s = petSprite();
    uint32_t r = hal_random(100);
    if (r < 55 || !s.has(ACT_WALKL)) {
      start(ACT_IDLE, now, 2000 + hal_random(3000));
    } else if (r < 80) {
      targetX = MIN_X + hal_random(MAX_X - MIN_X);
      start(targetX < x ? ACT_WALKL : ACT_WALKR, now, 8000);
    } else {
      static const uint8_t moves[] = {ACT_POSE, ACT_NOD, ACT_HOP, ACT_BREATH, ACT_SIT};
      uint8_t a = moves[hal_random(sizeof moves)];
      if (!s.has(a)) a = ACT_IDLE;
      start(a, now, s.loopMs(a) * (1 + hal_random(2)));
    }
  }
  uint8_t moodAct() const {
    static const uint8_t m[] = {ACT_IDLE, ACT_HAPPY, ACT_SAD, ACT_TIRED, ACT_HUNGRY, ACT_DIRTY, ACT_SICK};
    return m[petMood()];
  }

  bool animate(uint32_t now) override {
    const Sprite &s = petSprite();
    uint32_t dt = lastT ? now - lastT : 0;
    lastT = now;
    if (!s.loaded) return false;
    if (petAsleep()) act = ACT_SLEEP;
    else if (petMood() != MOOD_FINE) act = moodAct();
    else {
      if (act == ACT_SLEEP || act >= ACT_SAD || (int32_t)(now - actUntil) >= 0) decide(now);
      if (act == ACT_WALKL || act == ACT_WALKR) {
        float step = dt * 0.04f;  // 40 pixels a second
        if (act == ACT_WALKL) x = x - step < targetX ? targetX : x - step;
        else x = x + step > targetX ? targetX : x + step;
        if (x == targetX) start(ACT_IDLE, now, 1500 + hal_random(2500));
      }
    }
    if (!s.has(act)) act = ACT_IDLE;
    int f = s.frameAt(act, now - actStart) + act * 32;
    if (f != lastFrame || (int)x != lastX) { lastFrame = f; lastX = (int)x; return true; }
    return false;
  }

  void draw(Canvas &g) override {
    char line[48];
    // name, stage and the cycle's progress
    if (petAlive()) {
      textCentre(g, HUD_H + 6, 2, col::WHITE, petName());
      snprintf(line, sizeof line, "%s - day %d of %d", STAGE_NAMES[petStage()], petDay(), CYCLE_DAYS);
      textCentre(g, HUD_H + 26, 1, col::GREY, line);
      int bx = 20, by = HUD_H + 38, bw = (SCREEN_W - 40) / CYCLE_DAYS;
      for (int d = 1; d <= CYCLE_DAYS; d++) {
        uint16_t c = d < petDay() ? col::ACCENT : d == petDay() ? col::WHITE : col::DARK;
        g.fillRect(bx + (d - 1) * bw, by, bw - 1, 4, c);
        if (d == 10 || d == 20) g.fillRect(bx + d * bw - 1, by - 2, 1, 8, col::GREY);  // stage marks
      }
    } else {
      textCentre(g, HUD_H + 6, 2, col::WHITE, "An egg");
      textCentre(g, HUD_H + 26, 1, col::WARN, "Set the clock and it will hatch");
    }
    // the ground
    g.fillRect(0, GROUND + 2, SCREEN_W, HINT_Y - GROUND - 2, 0x0961);
    const Sprite &s = petSprite();
    if (petAlive() && s.loaded) {
      drawShadow(g, (int)x, GROUND + 1, 34);
      spriteDraw(g, s, act, s.frameAt(act, lastT - actStart), (int)x, GROUND, 1);
      if (act == ACT_SLEEP) {
        textAt(g, (int)x + 30, GROUND - 120, 2, col::GREY, "z");
        textAt(g, (int)x + 42, GROUND - 140, 3, col::GREY, "Z");
      }
    } else {
      drawEgg(g, SCREEN_W / 2, GROUND);
      if (petAlive()) {
        snprintf(line, sizeof line, hal_sd_ok() ? "No picture of #%d on the card" : "No SD card: no pictures",
                 petSpecies());
        textCentre(g, GROUND + 12, 1, col::WARN, line);
      }
    }
    char hint[48];
    snprintf(hint, sizeof hint, "Click: settings   B: %s", B_ACTION_NAMES[settings.bAction]);
    drawHint(g, hint, "Hold click + turn: zoom");
  }
} homeScreen;

// ---------------------------------------------------------------- zoom placeholders
struct PlaceholderScreen : Screen {
  const char *what, *when;
  PlaceholderScreen(const char *t, const char *w, const char *n) : Screen(t), what(w), when(n) {}
  void draw(Canvas &g) override {
    drawTitle(g, title);
    textCentre(g, 120, 2, col::WHITE, what);
    textCentre(g, 150, 2, col::GREY, when);
    drawHint(g, "Hold click + turn: zoom", "A: home");
  }
};
static PlaceholderScreen floorPlan("Floor plan", "Rooms go here", "(step 4)");
static PlaceholderScreen mood("Mood & cycle", "Forms go here", "(step 5)");

// ---------------------------------------------------------------- Settings
struct SettingsScreen : Screen {
  enum { BRIGHT, SLEEP, BKEY, CLOCK, SETTIME, COUNT };
  int sel = 0;
  bool editing = false;
  SettingsScreen() : Screen("Settings") {}
  void enter() override { sel = 0; editing = false; }
  void leave() override { settingsSave(); }

  void change(int dir) {
    switch (sel) {
      case BRIGHT: {
        int b = settings.brightness + dir * 10;
        settings.brightness = b < 10 ? 10 : b > 100 ? 100 : b;
        hal_backlight(settingsBacklight());  // see it change straight away
        break;
      }
      case SLEEP: settings.sleepIdx = (settings.sleepIdx + SLEEP_COUNT + dir) % SLEEP_COUNT; break;
      case BKEY: settings.bAction = (settings.bAction + B_ACTION_COUNT + dir) % B_ACTION_COUNT; break;
      case CLOCK: settings.clock24 = !settings.clock24; break;
    }
  }
  bool event(Ev e) override {
    if (editing) {
      if (e == EV_CW || e == EV_CCW) { change(e == EV_CW ? 1 : -1); return true; }
      if (e == EV_CLICK || e == EV_A) { editing = false; settingsSave(); return true; }
      return e == EV_B;  // B does nothing while a value is being changed
    }
    if (e == EV_CW || e == EV_CCW) { sel = (sel + COUNT + (e == EV_CW ? 1 : -1)) % COUNT; return true; }
    if (e == EV_CLICK) {
      if (sel == SETTIME) app_push(scrSetClock);
      else editing = true;
      return true;
    }
    return false;
  }
  void draw(Canvas &g) override {
    drawTitle(g, title);
    char v[16];
    int y = BODY_Y + 8;
    snprintf(v, sizeof v, "%d%%", settings.brightness);
    drawRow(g, y, sel == BRIGHT, editing && sel == BRIGHT, "Brightness", v);
    drawRow(g, y += ROW_H, sel == SLEEP, editing && sel == SLEEP, "Screen off", SLEEP_NAMES[settings.sleepIdx]);
    drawRow(g, y += ROW_H, sel == BKEY, editing && sel == BKEY, "B button", B_ACTION_NAMES[settings.bAction]);
    drawRow(g, y += ROW_H, sel == CLOCK, editing && sel == CLOCK, "Clock", settings.clock24 ? "24 h" : "12 h");
    drawRow(g, y += ROW_H, sel == SETTIME, false, "Date & time", ">");
    char bat[32];
    int mv = hal_battery_mv();
    if (mv > 0) snprintf(bat, sizeof bat, "Battery %d.%02d V", mv / 1000, mv % 1000 / 10);
    else snprintf(bat, sizeof bat, "Battery: unknown");
    textCentre(g, 260, 1, col::GREY, bat);
    textCentre(g, 274, 1, col::MID, "Tama core v0.2");
    if (editing) drawHint(g, "Turn: change value", "Click or A: done");
    else drawHint(g, "Turn: move   Click: change", "A: back");
  }
} settingsScreen;

// ---------------------------------------------------------------- Set date & time
struct SetClockScreen : Screen {
  enum { YEAR, MONTH, DAY, HOUR, MIN, COUNT };
  DateTime t;
  int field = 0;
  SetClockScreen() : Screen("Date & time") {}
  void enter() override {
    field = 0;
    t = app_time_ok() ? app_now() : DateTime{2026, 1, 1, 12, 0, 0};
    t.s = 0;
  }
  static int wrap(int v, int lo, int hi) { return v < lo ? hi : v > hi ? lo : v; }
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) {
      int d = e == EV_CW ? 1 : -1;
      switch (field) {
        case YEAR: t.y = wrap(t.y + d, 2024, 2099); break;
        case MONTH: t.mo = wrap(t.mo + d, 1, 12); break;
        case DAY: t.d = wrap(t.d + d, 1, daysInMonth(t.y, t.mo)); break;
        case HOUR: t.h = wrap(t.h + d, 0, 23); break;
        case MIN: t.mi = wrap(t.mi + d, 0, 59); break;
      }
      if (t.d > daysInMonth(t.y, t.mo)) t.d = daysInMonth(t.y, t.mo);
      return true;
    }
    if (e == EV_CLICK) {
      if (++field == COUNT) {
        t.s = 0;
        if (hal_rtc_write(t)) hal_log("[clock] set to %04d-%02d-%02d %02d:%02d\n", t.y, t.mo, t.d, t.h, t.mi);
        else hal_log("[clock] could not write the clock chip\n");
        app_time_changed();
        app_pop();
      }
      return true;
    }
    return e == EV_B;  // no shortcut in the middle of setting the time
  }
  void draw(Canvas &g) override {
    drawTitle(g, title);
    static const char *names[] = {"Year", "Month", "Day", "Hour", "Minute"};
    int vals[] = {t.y, t.mo, t.d, t.h, t.mi};
    int y = BODY_Y + 10;
    for (int i = 0; i < COUNT; i++, y += 34) {
      bool sel = i == field;
      g.fillRect(0, y, SCREEN_W, 30, sel ? col::WARN : col::BLACK);
      uint16_t fg = sel ? col::BLACK : (i < field ? col::GOOD : col::WHITE);
      textAt(g, 10, y + 8, 2, fg, names[i]);
      char v[12];
      if (i == MONTH) snprintf(v, sizeof v, "%s", monthName(t.mo));
      else if (i == YEAR) snprintf(v, sizeof v, "%d", vals[i]);
      else snprintf(v, sizeof v, "%02d", vals[i]);
      textRight(g, SCREEN_W - 12, y + 4, 3, fg, v);
    }
    char d[24];
    dtFormatDate(t, d, sizeof d);
    textCentre(g, y + 6, 2, col::GREY, d);
    drawHint(g, "Turn: change   Click: next (last saves)", "A: cancel");
  }
} setClockScreen;

Screen *scrHome = &homeScreen;
Screen *scrFloorPlan = &floorPlan;
Screen *scrMood = &mood;
Screen *scrSettings = &settingsScreen;
Screen *scrSetClock = &setClockScreen;
