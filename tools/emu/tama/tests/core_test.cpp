#include <time.h>
// Headless tests of the core and the pet: no window, no board. Time only moves when
// the test says so. Pass a folder to also get a PNG of each screen.
//
//   bash tools/emu/tama/build.sh test        (builds and runs this)
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include "tour.h"
#include "batlog.h"
#include "app.h"
#include "emu_hal.h"
#include "input.h"
#include "screens.h"
#include "checkin_ui.h"
#include "ui.h"
#include "settings.h"
#include "pet.h"
#include "habits.h"
#include "wallet.h"
#include "games.h"
#include "sprite.h"
#include "room.h"
#include "items.h"
#include "wear.h"
#include "market.h"
#include "species.h"
#include "species_pool.h"
#include "cycle_score.h"
#include "tfn.h"
#include "emoji.h"
#include "book.h"
#include "layout.h"
#include "notes.h"
#include "dict.h"
#include "catalog.h"
#include "library.h"
#include "reading.h"
#include "reader.h"
#include "bestiary.h"
#include "overlay.h"
#include "net.h"
#include "music.h"
#include "musicsync.h"
#include "fresh.h"
#include "sound.h"
#include <filesystem>
#include "weather_fx.h"
#include "json.h"
#include "cycle_score.h"
#include <vector>
#include <cstdlib>
#include <filesystem>

static int fails = 0, checks = 0;
#define CHECK(cond)                                                       \
  do {                                                                    \
    checks++;                                                             \
    if (!(cond)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)

static std::string shots;
static void shot(const char *name) {
  if (shots.empty()) return;
  emuSavePng((shots + "/" + name + ".png").c_str());
}

static void run(uint32_t ms) {  // let the app run for ms, in 5 ms loops
  for (uint32_t t = 0; t < ms; t += 5) { emuAdvance(5); app_loop(); }
}
static void press(uint8_t bit) {
  emu.buttons |= bit; run(60); emu.buttons &= ~bit; run(60);
  if (app_top() && !strcmp(app_top()->title, "Zoom")) run(700);  // A from the floor plan flies home
}
static void turn(int n) { emu.clicks += n; run(20); }
static void zoom(int n) {  // hold the click and turn n zoom steps (4 clicks each)
  emu.buttons |= BTN_PUSH; run(60);
  emu.clicks += n * InputDecoder::ZOOM_CLICKS; run(40);
  emu.buttons &= ~BTN_PUSH; run(60);
  run(700);  // the fly-in/out between the floor plan and Home
}

static void testCalendar() {
  CHECK(dayOfWeek(2026, 12, 7) == 1);   // a Monday
  CHECK(dayOfWeek(2000, 1, 1) == 6);    // a Saturday
  CHECK(daysInMonth(2028, 2) == 29);
  CHECK(daysInMonth(2100, 2) == 28);
  CHECK(daysInMonth(2026, 4) == 30);
  DateTime t = {2026, 12, 7, 14, 5, 9};
  char s[32];
  dtFormatTime(t, true, s, sizeof s);  CHECK(!strcmp(s, "14:05"));
  dtFormatTime(t, false, s, sizeof s); CHECK(!strcmp(s, "2:05 PM"));
  t.h = 0;
  dtFormatTime(t, false, s, sizeof s); CHECK(!strcmp(s, "12:05 AM"));
  dtFormatDate(t, s, sizeof s);        CHECK(!strcmp(s, "Mon 7 Dec"));
  t.d = 32; CHECK(!dtValid(t));
}


static void longPress() { emu.buttons |= BTN_PUSH; run(700); emu.buttons &= ~BTN_PUSH; run(60); }
static void turnBy(int n) { while (n) { int k = n > 8 ? 8 : n < -8 ? -8 : n; turn(k); n -= k; } }   // a long turn, as hands do it (the queue holds 16)
static void holdA() { emu.buttons |= BTN_A; run(700); emu.buttons &= ~BTN_A; run(60); }
static void holdB() { emu.buttons |= BTN_B; run(700); emu.buttons &= ~BTN_B; run(60); }
static void aTurn(int n) { emu.buttons |= BTN_A; run(60); emu.clicks += n; run(20); emu.buttons &= ~BTN_A; run(60); }   // hold A + turn

// A new pet: watch it hatch (a click skips ahead), then name it and confirm with B.
static void skipSetup() {
  if (app_top() != scrSetup) return;  // the very first time: setup, all defaults
  press(BTN_PUSH);                 // welcome
  press(BTN_B);                    // the clock is right
  press(BTN_B);                    // habits
  press(BTN_B);                    // goals
  press(BTN_B);                    // waking hours: let's go
  run(20);
}
static void onboard() {
  run(100);
  skipSetup();
  for (int i = 0; i < 8 && app_top() == scrFarewell; i++) press(BTN_PUSH);   // a pet that moved out says goodbye first
  run(100);
  CHECK(app_top() == scrHatch);
  press(BTN_PUSH);                 // skip to the burst
  run(2600);
  shot("hatch-reveal");
  press(BTN_PUSH);                 // on to naming
  run(50);
  CHECK(app_top() == scrName && !petNamed());
  press(BTN_B);                    // nothing typed yet: refused
  CHECK(app_top() == scrName && !petNamed());
  press(BTN_PUSH);                 // "A"
  turn(1); press(BTN_PUSH);        // "B"
  press(BTN_A);                    // delete the B
  turn(2); press(BTN_PUSH);        // "D"
  shot("name");
  press(BTN_B);                    // done
  CHECK(app_top() == scrHome && petNamed() && !strcmp(petName(), "AD"));
}

// Home > floor plan > Attic = Settings
static void openSettings() {
  zoom(-1);
  CHECK(app_top() == scrFloorPlan);
  for (int i = 0; i < 7; i++) {    // the floor plan remembers the last room: go round to the Attic
    press(BTN_PUSH);
    if (app_top() == scrSettings) break;
    if (app_top() == scrHome) zoom(-1);   // the Living Room is Home (decision 131)
    else press(BTN_A);
    turn(1);
  }
  CHECK(app_top() == scrSettings);
}
// A until Home (a new pet's hatching and naming can't be backed out of)
static void backHome() {
  for (int i = 0; i < 6 && app_top() != scrHome && app_top() != scrHatch && app_top() != scrName; i++) press(BTN_A);
}

static void testDecoder() {
  InputDecoder in;
  uint32_t t = 0;
  in.update(t, 0, BTN_A);  t += 5;  in.update(t, 0, 0);     // a 5 ms blip: bounce, ignored
  t += 100; in.update(t, 0, 0);
  CHECK(in.next() == EV_NONE);
  // A and B on press, and turning with A held is an ordinary turn...
  in.update(t, 0, BTN_A); t += 25; in.update(t, 1, BTN_A);
  CHECK(in.next() == EV_A && in.next() == EV_CW && in.next() == EV_NONE);
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, BTN_B); t += 25; in.update(t, 0, BTN_B);
  CHECK(in.next() == EV_B && in.next() == EV_NONE);
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_NONE);
  // ...but with rich on (the jukebox): A is sent when it's let go, and turning while it's held is A + turn
  in.rich = true;
  in.update(t, 0, BTN_A); t += 25; in.update(t, 0, BTN_A);
  CHECK(in.next() == EV_NONE);
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_A && in.next() == EV_NONE);
  in.update(t, 0, BTN_A); t += 25; in.update(t, 2, BTN_A); in.update(t, -1, BTN_A);
  CHECK(in.next() == EV_A_CW && in.next() == EV_A_CW && in.next() == EV_A_CCW && in.next() == EV_NONE);
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_NONE);
  // B on release; held long, B-long at once and nothing on release
  in.update(t, 0, BTN_B); t += 25; in.update(t, 0, BTN_B);
  CHECK(in.next() == EV_NONE);
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_B && in.next() == EV_NONE);
  in.update(t, 0, BTN_B); t += 25; in.update(t, 0, BTN_B); t += 700; in.update(t, 0, BTN_B);
  CHECK(in.next() == EV_B_LONG && in.next() == EV_NONE);
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_NONE);
  // A held long without turning: A-long at once, and nothing on release
  in.update(t, 0, BTN_A); t += 25; in.update(t, 0, BTN_A); t += 700; in.update(t, 0, BTN_A);
  CHECK(in.next() == EV_A_LONG && in.next() == EV_NONE);
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_NONE);
  // pressed while it was off and let go once on: nothing extra
  in.rich = false;
  in.update(t, 0, BTN_A); t += 25; in.update(t, 0, BTN_A);
  CHECK(in.next() == EV_A);
  in.rich = true;
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_NONE);
  in.rich = false;
  in.update(t, 0, BTN_PUSH); t += 25; in.update(t, 0, BTN_PUSH);   // held...
  CHECK(in.next() == EV_PRESS && in.next() == EV_NONE);           // the press (games), no click yet
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_CLICK);                                    // click on release
  in.update(t, 0, BTN_PUSH); t += 25; in.update(t, 2, BTN_PUSH);   // hold + turn: a zoom step per click
  CHECK(in.next() == EV_PRESS && in.next() == EV_ZOOM_STEP_IN && in.next() == EV_ZOOM_STEP_IN && in.next() == EV_NONE);
  in.update(t, -1, BTN_PUSH);
  CHECK(in.next() == EV_ZOOM_STEP_OUT);
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_ZOOM_END && in.next() == EV_NONE);         // let go: the end, and no click
  in.update(t, -1, 0);
  CHECK(in.next() == EV_CCW);
  // a long press without turning is a long click; a long press with a turn is still only zoom
  in.update(t, 0, BTN_PUSH); t += 25; in.update(t, 0, BTN_PUSH);
  t += 700; in.update(t, 0, BTN_PUSH);
  CHECK(in.next() == EV_PRESS && in.next() == EV_NONE);           // sent on release, not while held
  in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_LONG_CLICK);
  in.update(t, 0, BTN_PUSH); t += 25; in.update(t, 1, BTN_PUSH);
  t += 700; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_PRESS && in.next() == EV_ZOOM_STEP_IN && in.next() == EV_ZOOM_END && in.next() == EV_NONE);
}

// The zoom follows the knob: part-way shows the picture part-way; let go before half-way and it
// slides back, from half-way on it goes through.
static void testZoomSteps() {  // runs after testHomeWithPet: a pet on Home
  backHome();
  CHECK(app_top() == scrHome);
  emu.buttons |= BTN_PUSH; run(60);
  emu.clicks -= 1; run(40);
  CHECK(app_top() != scrHome && app_depth() == 2);                 // a step: the zoom picture, held
  emu.clicks += 1; run(300);
  CHECK(app_top() == scrHome);                                     // turned back: slides to Home again
  emu.clicks -= 1; run(40);
  emu.buttons &= ~BTN_PUSH; run(800);
  CHECK(app_top() == scrHome);                                     // 1 of 4 and let go: back home
  emu.buttons |= BTN_PUSH; run(60);
  emu.clicks -= 2; run(40);
  emu.buttons &= ~BTN_PUSH; run(800);
  CHECK(app_top() == scrFloorPlan);                                // half-way: through to the floor plan
  emu.buttons |= BTN_PUSH; run(60);
  for (int i = 0; i < 4; i++) { emu.clicks += 1; run(40); }
  run(600);
  CHECK(app_top() == scrHome);                                     // four steps: glides the rest of the way
  emu.buttons &= ~BTN_PUSH; run(100);
  CHECK(app_top() == scrHome);
}

// First setup: welcome, clock, habits on/off, goals, hours; then the egg. A pet from an
// older version skips it.
static void testSetup() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.rtcFixedTime = 0;
  emuClearStore();
  DateTime start = {2026, 12, 7, 9, 0, 0};
  hal_rtc_write(start);
  app_setup();
  run(100);
  CHECK(app_top() == scrSetup);
  shot("0a-setup-welcome");
  press(BTN_A);                    // nothing before the welcome
  CHECK(app_top() == scrSetup);
  press(BTN_PUSH);
  shot("0b-setup-clock");
  press(BTN_PUSH);                 // change the clock: back to setup when done
  CHECK(app_top() == scrSetClock);
  for (int i = 0; i < 5; i++) press(BTN_PUSH);
  CHECK(app_top() == scrSetup);
  press(BTN_B);
  // habits: Coffee off, Steps on
  turn(2); press(BTN_PUSH);
  turn(-3); press(BTN_PUSH);
  CHECK(!habitConfig(HABIT_COFFEE).enabled && habitConfig(HABIT_STEPS).enabled);
  shot("0c-setup-habits");
  press(BTN_B);
  // goals (Coffee isn't listed): Water 9 -> 8
  press(BTN_PUSH); turn(-1); press(BTN_PUSH);
  CHECK(habitConfig(HABIT_WATER).goal == 8);
  shot("0d-setup-goals");
  press(BTN_A);                    // back to habits and forward again keeps it all
  press(BTN_B);
  CHECK(habitConfig(HABIT_WATER).goal == 8 && !habitConfig(HABIT_COFFEE).enabled);
  press(BTN_B);
  shot("0e-setup-hours");
  CHECK(!settings.setupDone);
  // setup left waiting for a week: no pet yet, and no days counted
  DateTime later = {2026, 12, 14, 9, 0, 0};
  hal_rtc_write(later);
  run(1500);
  CHECK(!petAlive() && app_top() == scrSetup);
  press(BTN_B);
  run(100);
  CHECK(settings.setupDone && app_top() == scrHatch);
  CHECK(petAlive() && petDay() == 1);   // day 1 is the day setup finished

  // restart: setup doesn't come back
  app_setup();
  run(100);
  CHECK(app_top() != scrSetup);
}

static void testApp() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.rtcFixedTime = 0;
  emuClearStore();
  DateTime start = {2026, 12, 7, 9, 41, 0};
  hal_rtc_write(start);

  app_setup();
  CHECK(emu.backlight == settingsBacklight());
  CHECK(app_time_ok() && app_now().h == 9 && app_now().mi == 41);
  onboard();                       // the clock is set, so a pet hatches straight away
  shot("1-home");

  // Click on Home: the status card
  press(BTN_PUSH);
  CHECK(app_top() == scrStatus);
  shot("2-status");
  press(BTN_A);
  CHECK(app_top() == scrHome);

  // Settings live in the Attic: brightness down one step, then back home
  openSettings();
  shot("3-settings");
  turn(2);                         // past "Pet name" and "Habits"
  press(BTN_PUSH);                 // edit brightness
  turn(-1);
  CHECK(settings.brightness == 70);
  CHECK(emu.backlight == settingsBacklight());   // applied straight away
  press(BTN_A);                    // done editing
  CHECK(app_top() == scrSettings);
  press(BTN_A);                    // back to the floor plan
  CHECK(app_top() == scrFloorPlan);
  press(BTN_A);                    // and home
  CHECK(app_top() == scrHome);
  Settings copy = settings;        // it was saved: loading gives the same back
  settingsLoad();
  CHECK(settings.brightness == 70 && !memcmp(&copy, &settings, sizeof copy));

  // Rename from Settings: A on an empty name cancels, and the old name stays
  openSettings();
  press(BTN_PUSH);
  CHECK(app_top() == scrName);
  press(BTN_A); press(BTN_A);      // delete both letters
  press(BTN_A);                    // empty: cancel
  CHECK(app_top() == scrSettings && !strcmp(petName(), "AD"));
  backHome();

  // About shows the version and the card; Reset asks first (No is the default), then resets
  openSettings();
  turn(14);                        // to "About"
  press(BTN_PUSH);
  run(400);
  shot("6f-about");
  press(BTN_A);
  turn(1);                         // "Reset settings"
  press(BTN_PUSH);
  run(400);
  shot("6g-reset");
  press(BTN_PUSH);                 // "No, keep them"
  CHECK(app_top() == scrSettings && settings.brightness == 70);
  press(BTN_PUSH);
  turn(1);                         // "Yes, reset"
  press(BTN_PUSH);
  CHECK(app_top() == scrSettings && settings.brightness == 80);
  CHECK(emu.backlight == settingsBacklight());
  settings.brightness = 70;        // as the rest of the test expects
  settingsSave();
  backHome();

  // Zoom: in to Mood, out past Home to the floor plan, A goes home
  zoom(+1);
  CHECK(app_top() == scrCycle);
  shot("4-mood");
  zoom(-2);
  CHECK(app_top() == scrFloorPlan);
  shot("5-floorplan");
  zoom(-1);
  CHECK(app_top() == scrFloorPlan);   // already the furthest out
  turn(1); press(BTN_PUSH);           // a room that isn't built yet
  CHECK(app_top() != scrFloorPlan && app_depth() == 2);
  press(BTN_A);
  press(BTN_A);
  CHECK(app_top() == scrHome);

  // Zoom is only at the bottom of the stack
  press(BTN_PUSH);
  zoom(+1);
  CHECK(app_top() == scrStatus);
  press(BTN_A);

  // Set the clock: Attic > Settings > Date & time, year +1, then click through to save
  openSettings();
  turn(9);                         // down to "Date & time"
  press(BTN_PUSH);
  CHECK(app_top() == scrSetClock);
  turn(1);                         // 2027
  shot("6-set-clock");
  for (int i = 0; i < 5; i++) press(BTN_PUSH);
  CHECK(app_top() == scrSettings);
  run(1100);
  CHECK(app_now().y == 2027 && app_now().mo == 12 && app_now().d == 7 && app_now().h == 9);
  backHome();
  run(200);
  if (app_top() != scrHome) {       // a year later the old pet has moved out: name the new one
    onboard();
  }

  // Screen sleep after 30 s idle; the press that wakes it does nothing else
  CHECK(app_top() == scrHome && !app_asleep());
  run(29000);
  CHECK(!app_asleep());
  run(1500);
  CHECK(app_asleep() && emu.backlight == 0);
  press(BTN_PUSH);                 // would open the status card if it weren't waking
  run(300);
  CHECK(!app_asleep() && app_top() == scrHome);
  CHECK(emu.backlight == settingsBacklight());

  // Only a click wakes it, to Home, even from deep in a menu: not a turn, A or B, however long (decision 143)
  openSettings(); turn(9); press(BTN_PUSH);
  CHECK(app_top() == scrSetClock);
  run(31000);
  CHECK(app_asleep());
  turn(1); run(300);
  CHECK(app_asleep() && emu.backlight == 0);
  turn(-9); press(BTN_A); press(BTN_B); holdA(); holdB(); aTurn(3); run(300);
  CHECK(app_asleep() && emu.backlight == 0);
  emu.buttons |= BTN_A; run(200);   // A squashed against something: the click still wakes it
  press(BTN_PUSH);
  CHECK(!app_asleep());
  emu.buttons &= ~BTN_A; run(300);
  CHECK(!app_asleep() && app_top() == scrHome && app_depth() == 1);

  // B = "Screen off" by default; holding B doesn't wake it straight back up
  emu.buttons |= BTN_B; run(200);
  CHECK(app_asleep());
  run(500);
  CHECK(app_asleep());
  emu.buttons &= ~BTN_B; run(500);
  CHECK(app_asleep());
  press(BTN_PUSH); run(300);
  CHECK(!app_asleep());

  // The focus timer (later) will block sleep
  app_block_sleep(true);
  run(40000);
  CHECK(!app_asleep());
  app_block_sleep(false);
  run(31000);
  CHECK(app_asleep());
  press(BTN_PUSH); run(300);

  // Settings > Habits > Water: 9 a day up to 11, and Coffee off
  openSettings(); turn(1); press(BTN_PUSH);
  CHECK(app_top() == scrHabits);
  press(BTN_PUSH);                 // Water
  CHECK(app_top() == scrHabitEdit);
  turn(2); press(BTN_PUSH); turn(2);
  CHECK(habitConfig(HABIT_WATER).goal == 11);
  turn(50);                        // stops at the top of its range
  CHECK(habitConfig(HABIT_WATER).goal == 20);
  turn(-9);
  press(BTN_A);
  shot("6b-habit-edit");
  press(BTN_A);
  turn(2); press(BTN_PUSH);        // Coffee
  press(BTN_PUSH);                 // Habit: off
  CHECK(!habitConfig(HABIT_COFFEE).enabled && habitConfig(HABIT_WATER).goal == 11);
  press(BTN_A);
  shot("6c-habit-list");
  backHome();

  // B can be set to open Settings instead
  openSettings(); turn(7); press(BTN_PUSH); turn(1); press(BTN_PUSH);
  CHECK(settings.bAction == B_SETTINGS);
  backHome();
  press(BTN_B);
  CHECK(app_top() == scrSettings);
  press(BTN_A);
  shot("7-home-b-settings");
}

// A tiny TPK2 file: 2 colours, an IDLE of 3x2 with 2 frames, and an action id
// this build doesn't know (it must be skipped, not rejected).
static std::vector<uint8_t> tinySprite() {
  std::vector<uint8_t> b = {'T', 'P', 'K', '2', 2, 2, 0, 0x00, 0xF8, 0xE0, 0x07};
  b.insert(b.end(), {ACT_IDLE, 3, 2, 2, 100, 0, 0, 0});        // 100 ms, then 0 ms (means 100)
  b.insert(b.end(), {0, 1, 0xFF, 0xFF, 0xFF, 0xFF,              // frame 0: feet on row 0
                     0xFF, 0xFF, 0xFF, 0, 0, 1});               // frame 1: feet on row 1
  b.insert(b.end(), {200, 1, 1, 1, 50, 0, 7});
  return b;
}

static void testSprite() {
  auto make = [](const std::vector<uint8_t> &v) {
    uint8_t *p = (uint8_t *)malloc(v.size());
    memcpy(p, v.data(), v.size());
    return p;
  };
  Sprite s;
  auto v = tinySprite();
  CHECK(s.parse(make(v), v.size()));
  CHECK(s.has(ACT_IDLE) && !s.has(ACT_WALKL));
  CHECK(s.acts[ACT_IDLE].base == 2);              // the lowest painted row of any frame
  CHECK(s.loopMs(ACT_IDLE) == 200);               // a 0 ms frame became 100
  CHECK(s.frameAt(ACT_IDLE, 50) == 0 && s.frameAt(ACT_IDLE, 150) == 1 && s.frameAt(ACT_IDLE, 250) == 0);
  CHECK(s.palCount == 2 && s.pal[0] == 0xF800);
  auto cut = v; cut.resize(cut.size() - 9);       // a file cut short must be refused
  CHECK(!s.parse(make(cut), cut.size()) && !s.loaded);
  auto bad = v; bad[3] = '1';
  CHECK(!s.parse(make(bad), bad.size()));
  // the pale rim outside the outline is peeled off; pale inside the outline stays
  std::vector<uint8_t> rim = {'T', 'P', 'K', '2', 1, 2, 0, 0xFF, 0xFF, 0x00, 0x00,
                              ACT_IDLE, 3, 3, 1, 100, 0,
                              0, 1, 0,
                              1, 0, 1,
                              1, 1, 1};
  CHECK(s.parse(make(rim), rim.size()));
  {
    const uint8_t *d = s.acts[ACT_IDLE].data;
    CHECK(d[0] == 0xFF && d[2] == 0xFF && d[4] == 0 && d[1] == 1);
  }
  // the real card, if this computer has the sprites unpacked
  emu.sdPath = "sdcard";
  if (hal_sd_ok()) {
    CHECK(s.load(1, 0) && s.dex == 1 && s.stage == 0 && s.has(ACT_SLEEP) && s.has(ACT_HAPPY));
    // which way they face: right as drawn (a phoenix's big raised wing doesn't fool it) ...
    CHECK(s.load(376, 2) && !spriteFacesLeft(s, ACT_IDLE) && spriteFacesLeft(s, ACT_WALKL) && !spriteFacesLeft(s, ACT_WALKR));
    WearSpots ws;   // and its glasses go on its head (right of the middle), not on the wing
    CHECK(wearSpots(s, ACT_IDLE, 0, false, ws) && ws.eyeX > s.acts[ACT_IDLE].w / 2);
    // ... but the baby elephant looks left, so standing it matches its walk left, not its walk right
    CHECK(s.load(5, 0) && spriteFacesLeft(s, ACT_IDLE) && spriteFacesLeft(s, ACT_WALKL) && !spriteFacesLeft(s, ACT_WALKR));
    {
      auto off = [&](uint8_t w) {   // how many of the lowest 100 rows' pixels differ, solid or not
        long n = 0;
        const SpriteAct &i = s.acts[ACT_IDLE], &k = s.acts[w];
        for (int y = 1; y <= 100; y++)
          for (int x = 0; x < i.w && x < k.w; x++)
            n += (i.data[(i.h - y) * i.w + x] == 0xFF) != (k.data[(k.h - y) * k.w + x] == 0xFF);
        return n;
      };
      CHECK(off(ACT_WALKL) < off(ACT_WALKR));
    }
    CHECK(s.load(325, 2) && s.dex == 325);
    CHECK(s.load(SPECIES_COUNT, 2) && s.dex == SPECIES_COUNT);   // the last fantasy creature
  } else {
    printf("(no tools/emu/tama/sdcard: skipping the real-sprite checks)\n");
  }
  emu.sdPath = "";
  s.unload();
}

static void testPet() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emuClearStore();
  petBegin();
  DateTime t = {2026, 12, 7, 12, 0, 0};
  petUpdate(t, false);
  CHECK(!petAlive());                           // no clock, no pet
  petUpdate(t, true);
  CHECK(petAlive() && petDay() == 1 && petStage() == 0 && petCycles() == 1);
  int first = petSpecies();
  CHECK(first >= 1 && first <= SPECIES_COUNT && petRaised(first));
  // a new pet hatches, then is named
  CHECK(petNeedsHatch() && !petNamed() && !strcmp(petName(), petSpeciesName()));
  petHatchShown();
  CHECK(!petNeedsHatch() && !petNeedsEvolve());
  petSetName("BERTIE");
  CHECK(petNamed() && !strcmp(petName(), "BERTIE"));
  // no mood until one is logged, and no needs of its own
  CHECK(petMood() == MOOD_NONE);
  petLogMood(MOOD_CALM);
  CHECK(petMood() == MOOD_CALM && moodAction(MOOD_CALM) == ACT_BREATH);
  // it never falls asleep by itself, even late at night
  t.h = 23; petUpdate(t, true); CHECK(!petAsleep());
  t.h = 12;

  // the stages follow the calendar, across a month end; days start at 4 am
  auto at = [&](int y, int m, int d) { t.y = y; t.mo = m; t.d = d; petUpdate(t, true); };
  at(2026, 12, 16); CHECK(petDay() == 10 && petStage() == 0);
  t.h = 3; at(2026, 12, 17); CHECK(petDay() == 10);   // 3 am still belongs to the day before
  t.h = 4; at(2026, 12, 17); CHECK(petDay() == 11 && petStage() == 1);
  t.h = 12;
  CHECK(petNeedsEvolve());                      // grew: the animation is due
  petEvolveShown();
  CHECK(!petNeedsEvolve());
  at(2026, 12, 27); CHECK(petDay() == 21 && petStage() == 2 && petNeedsEvolve());
  petEvolveShown();

  // bedtime: asleep until the time is up (across midnight and 4 am); the waking hours are learned from it
  DateTime bed = t; bed.h = 23; bed.mi = 30;    // Dec 27, 23:30, for 8 hours
  petPutToBed(bed, 8 * 60);
  CHECK(petAsleep());
  DateTime later = bed; later.d = 28; later.h = 7; later.mi = 0;
  petUpdate(later, true);
  CHECK(petAsleep());                           // 7:00 < 7:30
  later.mi = 31;
  petUpdate(later, true);
  CHECK(!petAsleep() && petSchedule().n == 1);
  CHECK(petSleepMinute() == 23 * 60 + 30 && petWakeMinute() == 7 * 60 + 31);
  uint16_t across[] = {23 * 60 + 30, 30};       // 23:30 and 00:30 average to midnight
  CHECK(circularMean(across, 2) == 0);
  uint16_t morning[] = {6 * 60, 8 * 60, 7 * 60};
  CHECK(circularMean(morning, 3) == 7 * 60);
  at(2027, 1, 5);   CHECK(petDay() == 30 && petStage() == 2 && petSpecies() == first);

  int filed = bestiaryCount();
  at(2027, 1, 6);   // day 31: moved out, the next one hatched today, unnamed and moodless
  CHECK(petDay() == 1 && petSpecies() != first && petCycles() == 2);
  BestiaryEntry be;   // and it went into the Bestiary, 30 days lived
  CHECK(bestiaryCount() == filed + 1 && bestiaryAt(filed, be) && be.species == first && be.days == 30);
  CHECK(be.born == dayNumber(2026, 12, 7));
  CHECK(petNeedsHatch() && !petNamed() && petMood() == MOOD_NONE);
  CHECK(petFarewell() == be.id);   // its goodbye waits for the next screen-on (spec 11.6)

  // saved and loaded back
  int second = petSpecies();
  petBegin();
  petUpdate(t, true);
  CHECK(petFarewell() == be.id);   // kept over a restart
  petFarewellShown();
  CHECK(!petFarewell());
  CHECK(petSpecies() == second && petDay() == 1 && petCycles() == 2 && petRaised(first));
  CHECK(petSchedule().n == 1);                  // waking hours carry over to the next pet

  // a new creature every time until every one has been raised
  bool seen[SPECIES_COUNT + 1] = {};
  seen[first] = seen[second] = true;
  bool repeat = false, retired = false;
  int inGame = 0;
  for (int d = 1; d <= SPECIES_COUNT; d++) inGame += !speciesRetired(d);
  CHECK(inGame == SPECIES_COUNT - 177);
  for (int i = 2; i < inGame; i++) {
    petNewCycle(t);
    if (seen[petSpecies()]) repeat = true;
    retired |= speciesRetired(petSpecies());
    seen[petSpecies()] = true;
  }
  CHECK(!repeat && !retired);
  petNewCycle(t);                               // all raised: the list starts over
  CHECK(petAlive() && petSpecies() >= 1);

  // the clock going backwards doesn't break the day count
  petJumpToDay(5, t);
  at(2027, 1, 1);
  CHECK(petDay() == 1);

  // a save from step 3 (before names) is brought over, not lost
  struct { uint8_t version, alive; int16_t species; int32_t bornDay; uint16_t cycles; uint8_t raised[41]; } v1 = {};
  v1.version = 1; v1.alive = 1; v1.species = 133; v1.bornDay = tamaDay(t) - 2; v1.cycles = 1;
  v1.raised[133 / 8] = 1 << (133 % 8);
  emuClearStore();
  hal_save("pet", &v1, sizeof v1);
  petBegin();
  petUpdate(t, true);
  CHECK(petAlive() && petSpecies() == 133 && petDay() == 3 && petRaised(133));
  CHECK(!petNeedsHatch() && !petNamed() && !petNeedsEvolve());
}

// With the real sprites (if unpacked here): the pet on Home, for the screenshots.
// Home > floor plan > a habit room (Kitchen, Bathroom, Living Room)
static void openRoom(const char *name) {
  if (app_top() != scrFloorPlan) zoom(-1);
  CHECK(app_top() == scrFloorPlan);
  for (int i = 0; i < 8; i++) {
    press(BTN_PUSH);
    if (app_top() == scrHabitRoom && !strcmp(habitRoomName(), name)) return;
    if (app_top() == scrHome) zoom(-1);   // the Living Room is Home (decision 131)
    else if (app_top() != scrFloorPlan) press(BTN_A);
    turn(1);
  }
  CHECK(!"room not found");
}

static void testRooms() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.rtcFixedTime = 0;
  emuClearStore();
  DateTime start = {2026, 12, 7, 13, 0, 0};
  hal_rtc_write(start);
  app_setup();
  onboard();
  run(1500);

  // Kitchen: a click logs a glass at once; A in the next 3 s takes it back
  openRoom("Kitchen");
  shot("13a-kitchen");
  CHECK(habitToday(HABIT_WATER) == 0);
  press(BTN_PUSH);
  CHECK(habitToday(HABIT_WATER) == 1);
  run(200);
  shot("13b-kitchen-logged");
  press(BTN_A);                    // undo
  CHECK(habitToday(HABIT_WATER) == 0 && app_top() == scrHabitRoom);
  press(BTN_PUSH);
  run(3500);                       // the prompt goes; the Kitchen stays open
  CHECK(habitToday(HABIT_WATER) == 1 && app_top() == scrHabitRoom);
  press(BTN_A);                    // no prompt now: A leaves
  CHECK(app_top() == scrFloorPlan);
  openRoom("Kitchen");
  turn(1);                         // Food
  press(BTN_B);                    // edit today's meals by hand: 0 -> 4
  turn(4);
  shot("13c-kitchen-edit");
  press(BTN_PUSH);
  CHECK(habitToday(HABIT_FOOD) == 4);
  turn(1); press(BTN_B); turn(-3); press(BTN_A);   // Coffee: an edit cancelled with A
  CHECK(habitToday(HABIT_COFFEE) == 0);
  for (int i = 0; i < 3; i++) press(BTN_PUSH);     // three coffees: the goal
  run(150);
  shot("13d-kitchen-goal");
  CHECK(habitToday(HABIT_COFFEE) == 3);
  run(3500);
  press(BTN_A);

  // Bathroom: a bath logs, then it goes back to the floor plan by itself
  openRoom("Bathroom");
  uint32_t before = habitLastTs(HABIT_SHOWER);
  press(BTN_PUSH);
  run(300);
  shot("14a-bathroom-bathe");
  CHECK(habitLastTs(HABIT_SHOWER) > before && habitToday(HABIT_SHOWER) == 1);
  run(3500);
  CHECK(app_top() == scrFloorPlan);
  openRoom("Bathroom");
  press(BTN_B);                    // the last bath was really 5 h ago
  turn(5);
  press(BTN_PUSH);
  uint32_t ago = dtSecs(app_now()) - habitLastTs(HABIT_SHOWER);
  CHECK(ago >= 5 * 3600 && ago < 5 * 3600 + 60);
  turn(1);                         // teeth, then undo it: the room stays open
  press(BTN_PUSH);
  press(BTN_A);
  CHECK(habitToday(HABIT_TEETH) == 0 && app_top() == scrHabitRoom);
  run(1500);
  CHECK(app_top() == scrHabitRoom);
  press(BTN_A);

  // Bedroom: tidy up (decision 131: after Sleep and the Wardrobe)
  openRoom("Bedroom");
  turn(2);
  run(300); shot("15a-bedroom-tidy");
  press(BTN_PUSH);
  run(400);
  shot("15b-bedroom-tidied");
  CHECK(habitToday(HABIT_TIDY) == 1);
  run(3500);
  CHECK(app_top() == scrFloorPlan);
  shot("16-floorplan-needs");
  press(BTN_A);
  CHECK(app_top() == scrHome);
}

// Home > floor plan > the room that opens `target`
static void openScreen(Screen *target) {
  if (app_top() != scrFloorPlan) zoom(-1);
  CHECK(app_top() == scrFloorPlan);
  for (int i = 0; i < 8; i++) {
    press(BTN_PUSH);
    if (app_top() == target) return;
    if (app_top() == scrHome) zoom(-1);   // the Living Room is Home (decision 131)
    else if (app_top() != scrFloorPlan) press(BTN_A);
    turn(1);
  }
  CHECK(!"screen not found");
}

static void testBedAndFocus() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.rtcFixedTime = 0;
  emuClearStore();
  DateTime start = {2026, 12, 7, 22, 30, 0};
  hal_rtc_write(start);
  app_setup();
  onboard();

  // Bedroom > Put to sleep: 8 h the first time, 7 h 30 after two turns back
  openRoom("Bedroom");
  shot("17a-bedroom");
  press(BTN_PUSH);
  CHECK(app_top() == scrSleepPick);
  turn(-2);
  shot("17b-sleep-pick");
  press(BTN_PUSH);
  CHECK(app_top() == scrGoodnight && petAsleep());
  press(BTN_A);                    // falling asleep: buttons don't wake it yet
  CHECK(petAsleep());
  run(1000);
  shot("17c-goodnight");
  run(2500);
  CHECK(app_asleep() && app_top() == scrHome && petAsleep());
  CHECK(petSchedule().lastSleepDurMin == 450);
  // two hours on, a click wakes it early, and the time is remembered
  DateTime later = {2026, 12, 8, 0, 30, 0};
  hal_rtc_write(later);
  run(1200);
  CHECK(app_asleep() && petAsleep());
  press(BTN_A); press(BTN_B); turn(2);
  CHECK(app_asleep() && petAsleep());
  press(BTN_PUSH);
  CHECK(!app_asleep() && !petAsleep() && app_top() == scrHome);
  CHECK(petSchedule().n == 1 && petSchedule().wakeMin[0] == 30);
  run(300);                       // buttons count again once all are let go

  // a short nap that runs out by itself: the pet wakes, the screen stays off
  openRoom("Bedroom");
  press(BTN_PUSH);
  for (int i = 0; i < 40; i++) turn(-1);   // stops at 15 min
  press(BTN_PUSH);
  run(3500);
  CHECK(app_asleep() && petAsleep() && petSchedule().lastSleepDurMin == 15);
  DateTime after = {2026, 12, 8, 0, 50, 0};
  hal_rtc_write(after);
  run(1200);
  CHECK(app_asleep() && !petAsleep() && petSchedule().n == 2);
  press(BTN_PUSH);                 // wakes the screen only
  CHECK(!app_asleep());
  run(300);

  // Library > Focus timer: stopwatch for 2 min 5 s, pause, hold click to save 2 min
  openScreen(scrLibrary);
  press(BTN_PUSH);
  CHECK(app_top() == scrFocus);
  shot("18a-focus");
  press(BTN_PUSH);                 // start
  run(125000);
  CHECK(!app_asleep());            // the screen stays on while it runs
  shot("18b-focus-running");
  press(BTN_PUSH);                 // pause
  longPress();                     // finish & save
  CHECK(habitToday(HABIT_FOCUS) == 2);
  shot("18c-focus-done");
  // timer: B switches, turn down to 10 min, start; it logs itself at 0
  press(BTN_B);
  turn(-3);
  shot("18d-timer");
  press(BTN_PUSH);
  run(10 * 60000 + 600);
  CHECK(habitToday(HABIT_FOCUS) == 12);
  // A while running asks first: A keeps going, click throws it away
  press(BTN_PUSH);
  run(3000);
  press(BTN_A);
  shot("18e-focus-exit");
  press(BTN_A);
  run(1000);
  press(BTN_A);
  press(BTN_PUSH);
  CHECK(app_top() == scrLibrary && habitToday(HABIT_FOCUS) == 12);
  // today's minutes by hand: +10
  turn(1); press(BTN_PUSH); turn(2); press(BTN_PUSH);
  CHECK(habitToday(HABIT_FOCUS) == 22);
  shot("18f-library");
  backHome();
  CHECK(app_top() == scrHome);
}

// The Home room: the light by the hour, and that the room really is darker at night.
static void testRoom() {
  auto L = [](int h, int m) { DateTime t = {2026, 12, 7, (int8_t)h, (int8_t)m, 0}; return lightAt(t); };
  CHECK(L(5, 59) == LIGHT_NIGHT && L(6, 0) == LIGHT_GOLDEN && L(7, 59) == LIGHT_GOLDEN && L(8, 0) == LIGHT_DAY);
  CHECK(L(17, 59) == LIGHT_DAY && L(18, 0) == LIGHT_GOLDEN && L(19, 59) == LIGHT_GOLDEN && L(20, 0) == LIGHT_NIGHT);
  CHECK(L(0, 30) == LIGHT_NIGHT && L(23, 59) == LIGHT_NIGHT);
  Canvas &g = hal_canvas();
  long sum[LIGHT_COUNT][3] = {};
  for (int l = 0; l < LIGHT_COUNT; l++) {
    roomDraw(g, HUD_H, (Light)l);
    const uint16_t *fb = g.getFramebuffer();
    for (int y = HUD_H; y < HUD_H + roomHeight(); y++)
      for (int x = 0; x < SCREEN_W; x++) {
        uint16_t c = fb[y * SCREEN_W + x];
        sum[l][0] += c >> 11; sum[l][1] += (c >> 5) & 63; sum[l][2] += c & 31;
      }
  }
  CHECK(sum[LIGHT_NIGHT][1] < sum[LIGHT_DAY][1] * 6 / 10);                                       // night is dark
  CHECK(sum[LIGHT_GOLDEN][2] * 100 / sum[LIGHT_GOLDEN][0] < sum[LIGHT_DAY][2] * 100 / sum[LIGHT_DAY][0]);  // dusk is warmer
  // a colourway changes the wall, not the floor's shape
  roomDraw(g, HUD_H, LIGHT_DAY);
  uint16_t a = g.getFramebuffer()[(HUD_H + 120) * SCREEN_W + 200];
  roomStyle(1, 0);
  roomDraw(g, HUD_H, LIGHT_DAY);
  uint16_t b = g.getFramebuffer()[(HUD_H + 120) * SCREEN_W + 200];
  roomStyle(0, 0);
  CHECK(a != b);
  CHECK(roomWallpaperCount() >= 1 && roomFloorCount() >= 1 && !strcmp(roomWallpaperName(0), "Cream"));
}

static void testHomeWithPet() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.sdPath = "sdcard";
  if (!hal_sd_ok()) return;
  emuClearStore();
  DateTime start = {2026, 12, 7, 15, 20, 0};
  hal_rtc_write(start);
  app_setup();
  onboard();
  run(3000);
  CHECK(petAlive() && petSprite().loaded && app_top() == scrHome);
  shot("8-home-baby");
  petJumpToDay(14, app_now()); app_time_changed(); run(100);
  CHECK(app_top() == scrEvolve);
  run(1200);
  shot("9a-evolve-shake");
  run(2700);
  shot("9b-evolve-done");
  press(BTN_PUSH);
  run(3000);
  CHECK(app_top() == scrHome && petStage() == 1 && petSprite().stage == 1);
  shot("9-home-little");
  petJumpToDay(25, app_now()); app_time_changed(); run(100);
  CHECK(app_top() == scrEvolve);
  run(4000);
  press(BTN_PUSH);
  petLogMood(MOOD_HAPPY);
  run(1500);
  CHECK(petStage() == 2 && petSprite().stage == 2 && app_top() == scrHome);
  shot("10-home-adult");
  emu.charging = true;              // the battery shows in the HUD only when charging or low
  app_dirty(); run(100);
  shot("11-home-charging");
  zoom(-1);
  shot("12-floorplan");
}

static void testHabits() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emuClearStore();
  // the slot rule: 9 drinks over 16 waking hours = one every 107 minutes
  CHECK(habitExpected(9, 0, 960) == 0 && habitExpected(9, 106, 960) == 0 && habitExpected(9, 107, 960) == 1);
  CHECK(habitExpected(9, 960, 960) == 9 && habitExpected(9, 2000, 960) == 9 && habitExpected(0, 500, 960) == 0);

  const uint16_t WAKE = 7 * 60, SLEEP = 23 * 60;
  DateTime t = {2026, 12, 7, 6, 0, 0};
  habitsBegin(t, true);
  auto at = [&](int d, int h, int mi, bool asleep = false) {
    t.d = d; t.h = h; t.mi = mi;
    habitsUpdate(t, true, d - 6, WAKE, SLEEP, asleep);   // the pet hatched on the 7th
  };
  at(7, 6, 0);
  CHECK(habitDueCount() == 0 && habitTopNeed() == HABIT_NONE);          // before waking: nothing
  at(7, 9, 0);                                                           // 2 h up: 1 drink expected
  CHECK(habitDue(HABIT_WATER) && !habitDue(HABIT_FOOD) && !habitDue(HABIT_TEETH));
  CHECK(habitTopNeed() == HABIT_WATER && habitFaceAction() == ACT_HUNGRY);
  habitLog(HABIT_WATER, t);
  at(7, 9, 1);
  CHECK(!habitDue(HABIT_WATER) && habitToday(HABIT_WATER) == 1 && habitFaceAction() == 0xFF);
  at(7, 15, 0);                                                          // halfway through the day
  CHECK(habitDue(HABIT_WATER) && habitDue(HABIT_TEETH) && habitDue(HABIT_FOOD) && habitDue(HABIT_FOCUS));
  CHECK(habitTopNeed() == HABIT_TEETH);                                  // teeth first...
  CHECK(habitFaceAction() == ACT_HUNGRY);                                // ...but teeth has no face of its own
  habitLog(HABIT_FOCUS, t, 25);
  habitLog(HABIT_TEETH, t);
  at(7, 15, 1);
  CHECK(!habitDue(HABIT_FOCUS) && !habitDue(HABIT_TEETH) && habitToday(HABIT_FOCUS) == 25);
  // undo takes back only the last log
  habitLog(HABIT_COFFEE, t);
  CHECK(habitToday(HABIT_COFFEE) == 1 && habitUndo() && habitToday(HABIT_COFFEE) == 0 && !habitUndo());
  // editing a count by hand
  habitSetToday(HABIT_WATER, 4);
  CHECK(habitToday(HABIT_WATER) == 4);
  // reminders off: still logged, never due; turned off: never due
  HabitConfig c = habitConfig(HABIT_FOOD);
  c.reminders = 0;
  habitSetConfig(HABIT_FOOD, c);
  c = habitConfig(HABIT_COFFEE);
  c.enabled = 0;
  habitSetConfig(HABIT_COFFEE, c);
  at(7, 22, 0);
  CHECK(!habitDue(HABIT_FOOD) && !habitDue(HABIT_COFFEE) && habitDue(HABIT_WATER));
  // asleep in bed: nothing is due
  at(7, 22, 1, true);
  CHECK(habitDueCount() == 0);
  // entertainment: by the end of the waking day today's bored time(s) have gone off
  at(7, 22, 58);
  CHECK(habitDue(HABIT_ENTERTAIN));
  habitLog(HABIT_ENTERTAIN, t);
  at(7, 22, 59);
  CHECK(!habitDue(HABIT_ENTERTAIN) || habitState().boredDone == 1);

  // the day rolls over at 4 am: 3 am still counts as the 7th
  at(8, 3, 0);
  CHECK(habitToday(HABIT_WATER) == 4);
  at(8, 4, 0);
  CHECK(habitToday(HABIT_WATER) == 0 && habitState().log[0][HABIT_WATER] == 4);
  CHECK(habitState().log[0][HABIT_FOCUS] == 25 && habitState().goalLog[0][HABIT_WATER] == 9);
  CHECK(habitState().goalLog[0][HABIT_COFFEE] == 0);                     // off that day
  // a few days off: the missed days are zero
  habitLog(HABIT_WATER, t);
  at(11, 9, 0);
  CHECK(habitState().log[1][HABIT_WATER] == 1 && habitState().log[2][HABIT_WATER] == 0 &&
        habitState().log[3][HABIT_WATER] == 0 && habitToday(HABIT_WATER) == 0);

  // shower: due 36 h after the last one (begin time = Dec 7 06:00); the stink shows even at night
  CHECK(habitSmelly() && habitDue(HABIT_SHOWER) && habitTopNeed() == HABIT_SHOWER);  // no brushing due yet at 9 am
  CHECK(habitMessy());                                                   // and 72 h for tidy
  habitLog(HABIT_SHOWER, t);
  habitLog(HABIT_TIDY, t);
  at(11, 9, 1);
  CHECK(!habitSmelly() && !habitMessy() && !habitDue(HABIT_SHOWER));
  at(12, 21, 2);                                                         // 36 h + 1 min later
  CHECK(habitSmelly() && habitDue(HABIT_SHOWER));
  at(12, 23, 30);                                                        // after bedtime: no reminder, still stinky
  CHECK(habitSmelly() && !habitDue(HABIT_SHOWER));

  // saved: loading gives the same back
  habitsBegin(t, true);
  at(12, 23, 31);
  CHECK(habitState().log[0][HABIT_WATER] == 4 && habitConfig(HABIT_COFFEE).enabled == 0 && habitSmelly());
  // a new pet: its log starts empty, today's counts and the shower clock carry on
  habitsNewCycle();
  CHECK(habitState().log[0][HABIT_WATER] == 0 && habitSmelly());
}

// The carnival: the highscore bonuses, the leaderboard, and a visit through every screen.
static void testCarnival() {
  scoresClearAll();
  GameResult r = scoresRecord(G_MATHS, 10, 20);                 // the first game: both bests
  CHECK(r.petBest && r.deviceBest && r.petBonus == 5 && r.deviceBonus == 10 && r.total == 35 && r.rank == 0);
  r = scoresRecord(G_MATHS, 8, 16);
  CHECK(!r.petBest && !r.deviceBest && r.total == 16 && r.rank == 1);
  r = scoresRecord(G_MATHS, 10, 20);                            // a tie is no record, and goes below
  CHECK(!r.petBest && r.total == 20 && r.rank == 1);
  scoresNewPet();
  r = scoresRecord(G_MATHS, 5, 11);                             // a new pet: its own best (+25%, rounded down)
  CHECK(r.petBest && !r.deviceBest && r.total == 13 && scoresPetBest(G_MATHS) == 5);
  r = scoresRecord(G_MATHS, 0, 0);
  CHECK(!r.petBest && r.total == 0 && r.rank == -1);            // nothing scored: not on the board
  for (int i = 0; i < 30; i++) scoresRecord(G_DINO, i + 1, i + 1);
  CHECK(scoresCount(G_DINO) == SCORES_KEPT && scoresAt(G_DINO, 0).score == 30 && scoresAt(G_DINO, 19).score == 11);
  scoresLoad();                                                  // kept in flash
  CHECK(scoresCount(G_MATHS) == 4 && scoresAt(G_MATHS, 0).score == 10 && scoresPetBest(G_MATHS) == 5);
  scoresClearAll();

  // through the front door
  app_home(); run(20);
  settings.sleepIdx = SLEEP_COUNT - 1;
  openScreen(scrOutdoor);
  CHECK(app_top() == scrOutdoor);
  run(100); shot("25a-outdoors");                                 // 19:00: dusk
  emu.rtcFixedTime += 2 * 3600; app_time_changed(); run(1100);
  shot("25a2-outdoors-night");                                   // 21:00
  emu.rtcFixedTime -= 13 * 3600; app_time_changed(); run(1100);
  shot("25a3-outdoors-day");                                     // 08:00, the same day
  emu.rtcFixedTime += 11 * 3600; app_time_changed(); run(1100);
  turn(1); press(BTN_PUSH);
  run(100); shot("25b-outdoors-market");
  CHECK(app_top() == scrMarket);
  press(BTN_A);
  turn(-1); press(BTN_PUSH);
  CHECK(app_top() == scrCarnival);
  run(500); shot("25c-carnival-spin");
  run(2400); shot("25d-carnival");
  // each game: before, playing, paused, results
  uint32_t before = walletCoins();
  carnivalPlay(G_MATHS);
  run(100); shot("25e-maths-pre");
  // two levels: single digits a point each, double digits two
  Game *mg = gameGet(G_MATHS);
  CHECK(mg->levels() == 2 && mg->level() == 0);
  for (int l = 1; l >= 0; l--) {
    turn(1);
    CHECK(mg->level() == l);
    if (l) { run(100); shot("25e2-maths-double"); }
    mg->score = mg->coins = 0;
    mg->start(0);
    int right = 0;
    for (int k = 0; k < 60; k++) {
      int was = mg->score;
      mg->input(EV_CLICK, 1000 * k + 1);
      if (mg->score > was) { right++; CHECK(mg->score - was == 1 + l); }
      if (l && k == 3) { mg->draw(hal_canvas(), 1000 * k + 2); shot("25e3-maths-double-play"); }
      mg->update(1000 * k + 500 < 59000 ? 1000 * k + 500 : 59000);
    }
    CHECK(right > 0 && mg->score == right * (1 + l) && mg->coins == mg->score);
  }
  uint8_t kept = 9;
  CHECK(hal_load("mathslvl", &kept, 1) == 1 && kept == 0);
  // Sword Shoot: careless throws still pay about a coin for every other sword
  Game *sg = gameGet(G_SWORD);
  int swords = 0, took = 0;
  for (int k = 0; k < 400; k++) {
    sg->score = sg->coins = 0; sg->over = false;
    uint32_t t = 0;
    sg->start(t);
    while (!sg->over && t < 200000) {
      sg->input(EV_CLICK, t);
      for (uint32_t end = t + 200 + hal_random(1500); t < end && !sg->over; ) { t += 20; sg->update(t); }
    }
    swords += sg->score; took += sg->coins;
  }
  printf("sword shoot: %.1f swords and %.1f coins a careless game\n", swords / 400.0, took / 400.0);
  CHECK(took * 100 > swords * 35 && took * 100 < swords * 85);
  press(BTN_PUSH);
  run(500); shot("25f-maths");
  for (int i = 0; i < 6; i++) { turn(i % 3); press(BTN_PUSH); run(600); }
  press(BTN_A);
  shot("25g-maths-paused");
  int score = gameGet(G_MATHS)->score;
  CHECK(score >= 0 && score <= 6);
  press(BTN_A);                                                  // finish with that score
  run(1700); shot("25h-maths-results");
  CHECK(walletCoins() >= before + score && gameGet(G_MATHS)->coins == score && habitToday(HABIT_ENTERTAIN) >= 1);
  turn(1); press(BTN_PUSH);
  run(100); shot("25i-leaderboard");
  press(BTN_A);
  turn(1); press(BTN_PUSH);                                      // Exit to Carnival: a new spin
  printf("exit: top %s depth %d\n", app_top()->title, app_depth());
  CHECK(app_top() == scrCarnival);
  run(1700);

  carnivalPlay(G_DINO);
  press(BTN_PUSH);
  run(1700); press(BTN_PUSH); run(250); shot("25j-dino");
  run(20000);                                                    // nobody jumps: it ends
  CHECK(gameGet(G_DINO)->over);
  run(1700); shot("25k-dino-results");
  press(BTN_A);                                                  // back at the carnival

  carnivalPlay(G_CLOCK);
  press(BTN_PUSH);
  turn(2);
  run(300); shot("25l-clock");
  press(BTN_PUSH);
  run(200); shot("25m-clock-answer");
  run(40000);
  CHECK(gameGet(G_CLOCK)->over);
  press(BTN_A);
  CHECK(app_top() == scrCarnival);

  // the seven newer games: each starts, draws, and ends (or is ended with A)
  carnivalPlay(G_SWORD);
  press(BTN_PUSH);
  for (int k = 0; k < 80 && !gameGet(G_SWORD)->over; k++) {   // throw until one hits
    press(BTN_PUSH); run(250);
    if (k == 2) shot("25n-sword");
  }
  CHECK(gameGet(G_SWORD)->over && gameGet(G_SWORD)->score >= 1);
  press(BTN_A);
  CHECK(app_top() == scrCarnival);

  carnivalPlay(G_FLIP);
  press(BTN_PUSH);
  run(300);
  emu.buttons |= BTN_PUSH; run(200); shot("25o-flip"); emu.buttons &= ~BTN_PUSH;
  run(6000);                                                     // it lands askew sooner or later
  CHECK(gameGet(G_FLIP)->over);
  press(BTN_A);

  carnivalPlay(G_FROG);
  press(BTN_PUSH);
  turn(-3);                                                      // aim a little to the left
  emu.buttons |= BTN_A; run(700); shot("25p-frog-aim");          // hold A: slow time, charge
  emu.buttons &= ~BTN_A; run(500); shot("25q-frog-jump");
  run(3000);
  press(BTN_B); press(BTN_A);                                    // B pauses, then A stops
  CHECK(app_top() != scrCarnival);
  press(BTN_A);

  carnivalPlay(G_TRAIN);
  press(BTN_PUSH);
  run(300); shot("25r-train");
  turn(1); run(100); shot("25r2-train-pick");
  run(7000);                                                     // the round runs out, or the piece was wrong
  CHECK(gameGet(G_TRAIN)->over);
  // Train Turn pays one coin a round, whatever the points; the endless games one for every other point
  CHECK(gameGet(G_SWORD)->coins <= gameGet(G_SWORD)->score && gameGet(G_FLIP)->coins == (gameGet(G_FLIP)->score + 1) / 2);
  CHECK(gameGet(G_FROG)->coins == (gameGet(G_FROG)->score + 1) / 2 && gameGet(G_DINO)->coins <= (gameGet(G_DINO)->score + 1) / 2);
  bool round1 = false;
  for (int tries = 0; tries < 60 && !round1; tries++) {   // guess the piece until a train gets through
    Game *tr = gameGet(G_TRAIN);
    tr->over = false;
    tr->score = tr->coins = 0;
    tr->start(1000);
    tr->input(EV_CLICK, 1100);
    for (uint32_t t = 1100; t < 12000 && !tr->over && !tr->score; t += 20) tr->update(t);
    if (tr->score) { round1 = true; CHECK(tr->score == 11 && tr->coins == 1); }
  }
  CHECK(round1);
  press(BTN_A);

  carnivalPlay(G_SHADOW);
  press(BTN_PUSH);
  run(300); shot("25s-shadow");
  press(BTN_PUSH); run(100); shot("25s2-shadow-answer");
  run(61000);
  CHECK(gameGet(G_SHADOW)->over);
  press(BTN_A);

  carnivalPlay(G_SHAPE);
  press(BTN_PUSH);
  run(300); shot("25t-shape");
  for (int k = 0; k < 6; k++) { press(BTN_PUSH); run(100); }
  shot("25t2-shape-picked");
  run(61000);
  CHECK(gameGet(G_SHAPE)->over);
  press(BTN_A);

  carnivalPlay(G_CUBES);
  press(BTN_PUSH);
  turn(6);
  run(300); shot("25u-cubes");
  press(BTN_PUSH); run(100); shot("25u2-cubes-answer");
  run(61000);
  CHECK(gameGet(G_CUBES)->over);
  press(BTN_A);
  CHECK(app_top() == scrCarnival);
  press(BTN_A);
  press(BTN_A);
  CHECK(app_top() == scrFloorPlan);
  app_home(); run(20);
}

// Coins (decision 25): the habit allowance follows today's logs (an undo takes it back), a
// full day pays a bonus once, a new day starts again, and spending can't go below zero.
static void testWallet() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emuClearStore();
  walletBegin();
  CHECK(walletCoins() == 0);
  const uint16_t WAKE = 7 * 60, SLEEP = 23 * 60;
  DateTime t = {2026, 12, 7, 9, 0, 0};
  habitsBegin(t, true);
  auto at = [&](int d, int h, int mi) {
    t.d = d; t.h = h; t.mi = mi;
    habitsUpdate(t, true, d - 6, WAKE, SLEEP, false);
    walletHabitsUpdate();
  };
  for (int h = 0; h < HABIT_COUNT; h++) {   // just water (goal 3) and teeth (goal 2), to keep it short
    HabitConfig c = habitConfig((HabitID)h);
    c.enabled = h == HABIT_WATER || h == HABIT_TEETH;
    if (h == HABIT_WATER) c.goal = 3;
    if (h == HABIT_TEETH) c.goal = 2;
    habitSetConfig((HabitID)h, c);
  }
  at(7, 9, 0);
  CHECK(walletCoins() == 0);
  habitLog(HABIT_WATER, t); at(7, 9, 1);
  CHECK(walletCoins() == 1);
  habitLog(HABIT_WATER, t); at(7, 9, 2);
  CHECK(walletCoins() == 2 && habitUndo());
  at(7, 9, 3);
  CHECK(walletCoins() == 1);                          // the undo took its coin back
  for (int i = 0; i < 4; i++) habitLog(HABIT_WATER, t);
  at(7, 9, 4);
  CHECK(walletCoins() == 3);                          // no more than the goal pays
  habitLog(HABIT_TEETH, t); habitLog(HABIT_TEETH, t);
  at(7, 9, 5);
  CHECK(habitDayComplete() && walletCoins() == 5 + HABIT_FULL_DAY_COINS);
  uint32_t ms;
  CHECK(walletFullDayJustNow(ms) && walletLastChange(ms) == 2 + HABIT_FULL_DAY_COINS);
  at(7, 9, 6);
  CHECK(walletCoins() == 15);                         // paid once
  habitSetToday(HABIT_TEETH, 1);
  at(7, 9, 7);
  CHECK(walletCoins() == 4);                          // edited down: the bonus goes too
  habitSetToday(HABIT_TEETH, 2);
  at(7, 9, 8);
  CHECK(walletCoins() == 15 && wallet().lifetimeEarned == 15);
  // the next day starts again; yesterday's coins stay
  at(8, 9, 0);
  CHECK(walletCoins() == 15 && wallet().habitPaid == 0 && !wallet().bonusPaid);
  habitLog(HABIT_WATER, t); at(8, 9, 1);
  CHECK(walletCoins() == 16);
  // games and spending
  walletEarn(30, "test");
  CHECK(walletCoins() == 46 && wallet().earnedThisCycle == 46);
  CHECK(!walletSpend(100, "too much") && walletCoins() == 46);
  CHECK(walletSpend(40, "hat") && walletCoins() == 6 && wallet().lifetimeSpent == 40);
  // an undo after spending can't take the wallet below zero
  habitSetToday(HABIT_WATER, 0); habitSetToday(HABIT_TEETH, 0);
  at(8, 9, 1);
  CHECK(walletCoins() == 5 && walletSpend(5, "all"));
  habitLog(HABIT_WATER, t); at(8, 9, 2);
  CHECK(walletSpend(1, "all"));
  habitUndo(); at(8, 9, 3);
  CHECK(walletCoins() == 0);
  // saved, and a new pet only resets this cycle's count
  walletBegin();
  CHECK(wallet().lifetimeSpent == 46);
  walletNewCycle();
  CHECK(wallet().earnedThisCycle == 0 && wallet().lifetimeSpent == 46);
  habitsBegin(t, true);
}

// Clicking a room on the floor plan flies into it, and its menu sits over the room, dimmed;
// leaving flies back out. Stills of each room's menu for the reel.
static void testRoomZoom() {
  openRoom("Bedroom");                                          // press() waits out the fly-in
  CHECK(app_top() == scrBedroom && app_depth() == 2);
  run(400); shot("22a-bedroom-menu");
  emu.buttons |= BTN_A; run(60); emu.buttons &= ~BTN_A; run(60);
  CHECK(!strcmp(app_top()->title, "Zoom") && app_depth() == 2);   // flying back out
  run(700);
  CHECK(app_top() == scrFloorPlan && app_depth() == 1);
  openScreen(scrSettings);
  CHECK(app_top() == scrSettings);
  run(400); shot("22b-attic-menu");
  press(BTN_A);
  openScreen(scrLibrary);
  run(400); shot("22c-library-menu");
  press(BTN_A);
  app_home(); run(20);
  turn(1); run(400); shot("22d-home-decorate");   // Home: the Decorate bubble
  CHECK(app_top() == scrHome);
  run(8200);                                       // it clears itself
  turn(1); press(BTN_PUSH);
  CHECK(app_top() == scrDecorate);
  press(BTN_A);
  CHECK(app_top() == scrHome);
  press(BTN_PUSH);                                 // nothing picked: the status card
  CHECK(app_top() == scrStatus);
  press(BTN_A);
  openRoom("Kitchen");
  run(400); shot("22e-kitchen-menu");
  // going straight home from inside a room doesn't fly out first
  app_home(); run(20);
  CHECK(app_top() == scrHome && app_depth() == 1);
}

// Frames of an animation for tools/emu/tama/make_gifs.py: shots/film-<name>/NNN.png every `every` ms.
// `first` numbers the frames on from an earlier call, to join several scenes into one film.
static uint32_t film(const char *name, uint32_t ms, uint32_t every = 80, uint32_t first = 0) {
  std::string dir = shots + "/film-" + name;
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  uint32_t n = first;
  for (uint32_t t = 0; t < ms; t += every, n++) {
    run(every);
    char f[32];
    snprintf(f, sizeof f, "/%03u.png", (unsigned)n);
    emuSavePng((dir + f).c_str());
  }
  return n;
}

// With a folder and the real sprites: record the hatch and both evolutions as frames.
// ---------------------------------------------------------------- the daily check-in (spec 12, 13)
// Fills `cycles` past cycles of `len` days ending the day before `lastStart`, plus the current one up
// to yesterday: 5 bleeding days, egg-white discharge on cycle day 14, a headache 2 days before each
// period and feeling low with it.
static void seedCycles(int32_t lastStart, int cycles, int len, int32_t upTo) {
  for (int32_t d = lastStart - cycles * len; d < upTo; d++) {
    int cd = (int)((d - (lastStart - cycles * len)) % len);   // 0-based cycle day
    CheckIn c = {};
    static const uint8_t FLOW[] = {3, 4, 3, 2, 2};
    if (cd < 5) c.flow = FLOW[cd];
    if (cd == 13) c.discharge = 5;
    if (cd == len - 3) {
      c.cats |= 1UL << CK_CAT_HEAD | 1UL << CK_CAT_MOOD;
      ckSet(c, CK_HEADACHE, true);
      ckSet(c, CK_LOW, true);
    }
    CheckInMore m = {};
    if (cd == len - 3) ckDetail(m, CK_LOW, true)->sev = 3;   // strongly
    checkinPut(d, c, &m);
  }
}

static void testCheckinLabels() {   // every tile's label fits on its tile (70 px, less the border)
  for (int i = 0; i < CK_ITEM_COUNT; i++)
    if (textW(CK_ITEMS[i].label, 1) > 64) { printf("too wide: %s %d\n", CK_ITEMS[i].label, textW(CK_ITEMS[i].label, 1)); CHECK(false); }
  for (int i = 0; i < CK_CAT_COUNT; i++)
    if (textW(CK_CATS[i].label, 1) > 64) { printf("too wide: %s %d\n", CK_CATS[i].label, textW(CK_CATS[i].label, 1)); CHECK(false); }
}

// The symptom model (spec 13.2): six 28-day cycles where acne, bloating and irritability come 2-4 days
// before each period. This cycle the calendar says 10 more days, but those three turn up: the estimate
// moves to a few days off, the phase follows, and the calendar's guess is kept to compare.
static void seedPms(int32_t today) {
  checkinClearAll();
  int32_t start = today - 18;                    // today is cycle day 19
  for (int32_t d = start - 6 * 28; d <= today; d++) {
    int cd = (int)((d - (start - 6 * 28)) % 28);   // 0-based
    CheckIn c = {};
    static const uint8_t FLOW[] = {3, 4, 3, 2, 2};
    if (cd < 5) c.flow = FLOW[cd];
    if (cd == 13) c.discharge = 5;
    bool pms = d < start ? cd >= 24 && cd <= 26 : d >= today - 1;   // before: 4-2 days before; now: today and yesterday
    if (pms) {
      c.cats |= 1UL << CK_CAT_SKIN | 1UL << CK_CAT_GUT | 1UL << CK_CAT_MOOD;
      ckSet(c, CK_ACNE, true);
      ckSet(c, CK_BLOAT, true);
      ckSet(c, CK_IRRITABLE, true);
    }
    checkinPut(d, c);
  }
}
// Strengths (the follow-up answers): cramps come on many days, mildly (2 of 10), so their being there
// says little; but 8 of 10 cramps come only on the period's first two days and the day before it.
// Today's 8/10 cramps say the period is close; the same cramps at 2/10 don't move the dates.
static void testStrengths(int32_t today) {
  checkinClearAll();
  int32_t start = today - 18;                    // cycle day 19
  auto put = [](int32_t d, int flow, int sev) {
    CheckIn c = {};
    c.flow = flow;
    CheckInMore m = {};
    if (sev) {
      c.cats |= 1UL << CK_CAT_PAIN;
      ckSet(c, CK_CRAMPS, true);
      ckDetail(m, CK_CRAMPS, true)->sev = sev;
    }
    checkinPut(d, c, &m);
  };
  for (int32_t d = start - 6 * 28; d < today; d++) {
    int cd = (int)((d - (start - 6 * 28)) % 28);
    static const uint8_t FLOW[] = {3, 4, 3, 2, 2};
    int sev = cd < 2 || cd == 27 ? 8 : (cd % 3 == 0 ? 2 : 0);
    put(d, cd < 5 ? FLOW[cd] : 0, sev);
  }
  put(today, 0, 8);
  CycleInfo i = cycleInfo(today);
  printf("strong cramps: period in %d (%d-%d), calendar %d\n", i.periodIn, i.periodLo, i.periodHi, i.calIn);
  CHECK(i.calIn == 10 && i.bySymptoms && i.periodIn <= 4);
  put(today, 0, 2);
  i = cycleInfo(today);
  printf("mild cramps: period in %d, calendar %d\n", i.periodIn, i.calIn);
  CHECK(i.periodIn >= 8);
  // the pattern knows how bad they get, and when it's worst
  const Pattern *p;
  int n = cyclePatterns(today, p);
  bool found = false;
  for (int k = 0; k < n; k++) {
    if (p[k].item != CK_CRAMPS) continue;
    char t[96], st[16];
    patternText(p[k], t, sizeof t);
    printf("pattern: %s: %s\n", patternName(p[k]), t);
    found = patternStrength(p[k], st, sizeof st) && p[k].sev10 >= 50;
  }
  CHECK(found);
}

static void testSymptomModel(int32_t today) {
  seedPms(today);
  CycleInfo i = cycleInfo(today);
  printf("symptoms: period in %d (%d-%d), calendar %d, %d signals, %d clues, %d%% sure, %s\n", i.periodIn, i.periodLo,
         i.periodHi, i.calIn, i.signals, i.clues, i.sure, PHASE_NAMES[i.phase]);
  CHECK(i.cycleDay == 19 && i.calIn == 10);
  CHECK(i.bySymptoms && i.periodIn >= 1 && i.periodIn <= 5 && i.periodLo <= i.periodIn && i.periodHi >= i.periodIn);
  CHECK(i.phase == PH_LUTEAL && i.clues >= 3 && i.signals >= 4);
  const float *b = cycleBelief(today);
  CHECK(b && b[i.periodIn] > b[10]);
  // the same cycle with nothing out of the ordinary lately: the calendar stands
  CheckIn quiet = {};
  checkinPut(today, quiet);
  checkinPut(today - 1, quiet);
  i = cycleInfo(today);
  CHECK(!i.bySymptoms && i.periodIn == 10);
  testStrengths(today);
}

// The end of the cycle's scores (spec 11.1-11.4).
static void testCycleScore() {
  HabitState st = {};
  for (int d = 0; d < 30; d++) {
    auto set = [&](HabitID h, int goal, int done) { st.goalLog[d][h] = goal; st.log[d][h] = done; };
    set(HABIT_WATER, 8, 8);                          // 100%
    set(HABIT_FOOD, 3, 1);                           // 33%
    set(HABIT_COFFEE, d < 15 ? 2 : 0, d < 15 ? 2 : 0);   // on for 15 days, kept: 100%
    set(HABIT_TEETH, 2, 1);                          // 50%: neither
    set(HABIT_SHOWER, 36, d < 20 ? 1 : 0);           // 20 of 30 x 24/36 = 20: 100%
    set(HABIT_TIDY, 72, d == 3 || d == 9 ? 1 : 0);   // 2 of 10: 20%
    set(HABIT_FOCUS, 30, 27);                        // 90%
    set(HABIT_ENTERTAIN, 2, 0);                      // never scored
    set(HABIT_STEPS, 0, 500);                        // off all cycle
  }
  CHECK(habitScore(st, HABIT_WATER, 30) == 100 && habitScore(st, HABIT_FOOD, 30) == 33);
  CHECK(habitScore(st, HABIT_COFFEE, 30) == 100 && habitScore(st, HABIT_TEETH, 30) == 50);
  CHECK(habitScore(st, HABIT_SHOWER, 30) == 100 && habitScore(st, HABIT_TIDY, 30) == 20);
  CHECK(habitScore(st, HABIT_FOCUS, 30) == 90);
  CHECK(habitScore(st, HABIT_ENTERTAIN, 30) == SCORE_NONE && habitScore(st, HABIT_STEPS, 30) == SCORE_NONE);
  st.log[0][HABIT_WATER] = 40;                       // capped at 100
  CHECK(habitScore(st, HABIT_WATER, 30) == 100);
  CHECK(habitScore(st, HABIT_TIDY, 9) == 33);        // fewer days lived: 1 of 3
  // moods from the check-ins: sad on three days, happy on three later ones: a tie goes to the latest
  checkinClearAll();
  int32_t born = dayNumber(2026, 11, 1);
  auto feel = [&](int d, int item) {
    CheckIn c = {};
    c.cats |= 1UL << CK_ITEMS[item].cat;
    ckSet(c, item, true);
    checkinPut(born + d, c);
  };
  feel(2, CK_LOW); feel(5, CK_LOW); feel(8, CK_LOW);
  feel(12, CK_HAPPY); feel(20, CK_HAPPY); feel(25, CK_HAPPY);
  int n = 0;
  CHECK(dominantMood(born, 30, &n) == MOOD_HAPPY && n == 3);
  feel(27, CK_LOW);
  CHECK(dominantMood(born, 30, &n) == MOOD_SAD && n == 4);
  CHECK(dominantMood(born, 10) == MOOD_SAD);
  CHECK(dominantMood(born + 40, 30, &n) == MOOD_MEH && n == 0);   // nothing logged
  CycleScores cs;
  cycleScore(st, born, 30, cs);
  // good: shower, water and coffee all 100 (the need order breaks the tie: teeth > shower > water > food > coffee),
  // so shower and water; bad: tidy (20) then food (33)
  CHECK(cs.nOverlays == 4);
  CHECK(cs.overlay[0] == overlayId(HABIT_SHOWER, false) && cs.overlay[1] == overlayId(HABIT_WATER, false));
  CHECK(cs.overlay[2] == overlayId(HABIT_TIDY, true) && cs.overlay[3] == overlayId(HABIT_FOOD, true));
  CHECK(cs.mood == MOOD_SAD && cs.moodDays == 4 && cs.days == 30);
  CHECK(!strcmp(overlayName(cs.overlay[0]), "Fresh Sparkle") && !strcmp(overlayName(cs.overlay[2]), "Clutter Cloud"));
  // nothing over 80 or under 40: no overlays
  for (int d = 0; d < 30; d++) for (int h = 0; h < HABIT_COUNT; h++) { st.goalLog[d][h] = h == HABIT_WATER ? 10 : 0; st.log[d][h] = 6; }
  cycleScore(st, born, 30, cs);
  CHECK(cs.score[HABIT_WATER] == 60 && cs.nOverlays == 0);
  checkinClearAll();
}

// The Bestiary's files (spec 19.4, 24): a pet's record and the index.
static void testBestiary() {
  emu = EmuState();
  emuClearStore();
  checkinLoad();
  checkinClearAll();
  bestiaryClearAll();
  CHECK(bestiaryCount() == 0 && !bestiaryRecord(1));
  int32_t born = dayNumber(2026, 11, 1);
  char iso[16];
  dayIso(born, iso, sizeof iso);
  CHECK(!strcmp(iso, "2026-11-01"));
  dayIso(dayNumber(2028, 2, 29), iso, sizeof iso);
  CHECK(!strcmp(iso, "2028-02-29"));
  // a few check-ins: a sad, crampy day 3 and two happy days
  CheckIn c = {};
  CheckInMore m = {};
  c.flow = 3;
  c.cats |= 1UL << CK_ITEMS[CK_CRAMPS].cat | 1UL << CK_ITEMS[CK_LOW].cat;
  ckSet(c, CK_CRAMPS, true);
  ckSet(c, CK_LOW, true);
  ckDetail(m, CK_CRAMPS, true)->sev = 7;
  ckDetail(m, CK_CRAMPS, true)->bits = 1;
  checkinPut(born + 2, c, &m);
  CheckIn h = {};
  h.cats |= 1UL << CK_ITEMS[CK_HAPPY].cat;
  ckSet(h, CK_HAPPY, true);
  checkinPut(born + 10, h);
  checkinPut(born + 20, h);
  BestiaryPet p = {"Gloop", 1, born, 30};
  CHECK(bestiaryFile(p) == 1);
  BestiaryPet q = {"Bo\"b", 2, born + 30, 30};    // a quote in the name stays valid JSON
  CHECK(bestiaryFile(q) == 2 && bestiaryCount() == 2);
  BestiaryEntry e;
  CHECK(bestiaryAt(0, e) && e.id == 1 && !strcmp(e.name, "Gloop") && e.species == 1 && e.born == born && e.days == 30);
  CHECK(e.mood == MOOD_HAPPY && e.score[HABIT_ENTERTAIN] == SCORE_NONE);
  CHECK(bestiaryAt(1, e) && e.id == 2 && e.mood == MOOD_MEH && !bestiaryAt(2, e));
  size_t len = 0;
  char *r = bestiaryRecord(1, &len);
  CHECK(r && len > 1000);
  if (r) {
    CHECK(strstr(r, "\"schemaVersion\":2") && strstr(r, "\"name\":\"Gloop\"") && strstr(r, "\"speciesName\":\"Lion\""));
    CHECK(strstr(r, "\"hatchDate\":\"2026-11-01\"") && strstr(r, "\"endDate\":\"2026-11-30\""));
    CHECK(strstr(r, "\"dominantMood\":\"MOOD_HAPPY\"") && strstr(r, "\"flow\":\"FLOW_MEDIUM\""));
    CHECK(strstr(r, "\"pain\":7") && strstr(r, "\"HABIT_WATER\":{\"enabled\""));
    FILE *f = fopen("shots/bestiary-001.json", "wb");
    if (f) { fwrite(r, 1, len, f); fclose(f); }
    free(r);
  }
  r = bestiaryRecord(2, &len);
  CHECK(r && strstr(r, "\"name\":\"Bo\\\"b\""));
  if (r) {
    FILE *f = fopen("shots/bestiary-002.json", "wb");
    if (f) { fwrite(r, 1, len, f); fclose(f); }
    free(r);
  }
  bestiaryClearAll();
  CHECK(bestiaryCount() == 0);
  checkinClearAll();
}


static DateTime dtFromDay(int32_t day, int h, int mi) {   // a tamaDay() at h:mi
  char iso[16];
  dayIso(day, iso, sizeof iso);
  int y = 2026, mo = 1, d = 1;
  sscanf(iso, "%d-%d-%d", &y, &mo, &d);
  DateTime t = {(uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, 0};
  return t;
}

// A day's check-in: a feeling, a flow, and maybe cramps (with how strong)
static void putCheckin(int32_t day, int feel, int flow, int cramps) {
  CheckIn c = {};
  CheckInMore m = {};
  c.flow = (uint8_t)flow;
  c.cats |= 1UL << CK_ITEMS[feel].cat;
  ckSet(c, feel, true);
  if (cramps) {
    c.cats |= 1UL << CK_ITEMS[CK_CRAMPS].cat;
    ckSet(c, CK_CRAMPS, true);
    ckDetail(m, CK_CRAMPS, true)->sev = (uint8_t)cramps;
    c.cats |= 1UL << CK_ITEMS[CK_BLOAT].cat;
    ckSet(c, CK_BLOAT, true);
  }
  checkinPut(day, c, &m);
}

// Lives a pet's 30 days: each day noon, the habits `logDay` logs, and the check-ins.
static void livePet(int32_t born, int which) {
  for (int d = 0; d < 30; d++) {
    DateTime t = dtFromDay(born + d, 12, 0);
    hal_rtc_write(t);
    run(1100);
    for (int i = 0; i < 4 && app_top() == scrEvolve; i++) { press(BTN_PUSH); run(3000); }   // it grew
    if (which == 0) {   // great with water and teeth; no coffee, showers or tidying
      habitLog(HABIT_WATER, t, 9);
      habitLog(HABIT_TEETH, t, 2);
      habitLog(HABIT_FOOD, t, 2);
      habitLog(HABIT_FOCUS, t, 20);
      putCheckin(born + d, d >= 14 && d < 21 ? CK_CALM : CK_HAPPY, d >= 3 && d <= 7 ? (d == 4 || d == 5 ? 3 : 2) : 0,
                 d >= 3 && d <= 5 ? 6 : 0);
    } else {            // studious and tidy, thirsty
      habitLog(HABIT_WATER, t, 3);
      habitLog(HABIT_TEETH, t, 1);
      habitLog(HABIT_FOOD, t, 2);
      habitLog(HABIT_COFFEE, t, 2);
      habitLog(HABIT_FOCUS, t, 40);
      if (d % 3 == 0) habitLog(HABIT_TIDY, t, 1);
      if (d % 2 == 0) habitLog(HABIT_SHOWER, t, 1);
      if (d % 2) putCheckin(born + d, CK_CALM, 0, 0);
    }
  }
}

// The Bestiary's screens and the goodbye (spec 19, 11.6), with two pets raised the whole way.
static void testBestiaryScreens() {
  emu = EmuState();
  emu.sdPath = "sdcard";   // the real creatures, when unpacked here
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.rtcFixedTime = 0;
  emuClearStore();
  checkinLoad();
  checkinClearAll();
  bestiaryClearAll();
  int32_t born = dayNumber(2026, 11, 1);
  hal_rtc_write(dtFromDay(born, 12, 0));
  app_setup();
  onboard();
  run(500);
  CHECK(petBornDay() == born);
  livePet(born, 0);
  // the pet so far, as the overview reads it
  PetSummary ps;
  CHECK(bestiarySummary(0, ps) && ps.live && ps.e.days == 30 && ps.daily[HABIT_WATER][4] == 9 && ps.goal[HABIT_WATER][4] == 9);
  CHECK(ps.moodDay[0] == MOOD_HAPPY && ps.moodDay[15] == MOOD_CALM && ps.flow[4] == 3 && ps.flow[0] == 0);
  CHECK(ps.nSymptoms == 2 && ps.symptom[0] == CK_CRAMPS && ps.symptomDays[0] == 3 && ps.pain[3] == 6);
  CHECK(ps.focusMin == 600 && ps.bestWater == 9 && ps.bestWaterDay == 0 && ps.checkins == 30);

  // day 31: it moves out; the goodbye plays when the screen is next on
  hal_rtc_write(dtFromDay(born + 30, 12, 0));
  run(1500);
  CHECK(bestiaryCount() == 1 && petFarewell() == 1 && app_top() == scrFarewell);
  BestiaryEntry e1;
  CHECK(bestiaryAt(0, e1) && e1.nOverlays == 4 && e1.mood == MOOD_HAPPY);
  CHECK(e1.overlay[0] == overlayId(HABIT_TEETH, false) && e1.overlay[1] == overlayId(HABIT_WATER, false));
  CHECK(e1.overlay[2] == overlayId(HABIT_SHOWER, true) && e1.overlay[3] == overlayId(HABIT_COFFEE, true));
  CHECK(bestiarySummary(1, ps) && ps.daily[HABIT_WATER][29] == 9 && ps.goal[HABIT_WATER][29] == 9);   // its last day too
  CHECK(ps.focusMin == 600 && e1.score[HABIT_WATER] == 100);
  // recorded a frame every 100 ms for the review GIF, with stills along the way (no clicks: it plays itself)
  int frame = 0;
  auto rec = [&](uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 100) {
      run(100);
      if (shots.empty()) continue;
      std::filesystem::create_directories(shots + "/film-farewell");
      char f[64];
      snprintf(f, sizeof f, "/film-farewell/%04d.png", frame++);
      emuSavePng((shots + f).c_str());
    }
  };
  shot("27a-farewell-grown");
  rec(1200 + 700 + 1100 * 4 + 900);
  shot("27b-farewell-overlays");
  rec(500 + 1500);
  shot("27c-farewell-card");
  rec(3500 + 1000);
  shot("27d-farewell-move-out");
  rec(2800 + 1000);
  shot("27e-farewell-walk");
  rec(2600 + 1000);
  shot("27f-farewell-moved");
  for (int i = 0; i < 100 && app_top() == scrFarewell; i++) rec(100);
  rec(1500);                       // and the egg appears
  CHECK(app_top() != scrFarewell && !petFarewell());
  onboard();                       // the new egg
  CHECK(petNamed() && petBornDay() == born + 30);

  // a second pet, the whole way, then a third just started
  livePet(born + 30, 1);
  hal_rtc_write(dtFromDay(born + 60, 12, 0));
  run(1500);
  CHECK(bestiaryCount() == 2 && petFarewell() == 2);
  onboard();
  run(500);
  BestiaryEntry e2;
  CHECK(bestiaryAt(1, e2) && e2.overlay[0] == overlayId(HABIT_FOCUS, false) && e2.overlay[1] == overlayId(HABIT_TIDY, false));
  CHECK(e2.mood == MOOD_CALM);
  CHECK(bestiarySummary(1, ps) && !ps.live && ps.e.id == 1 && ps.moodDay[20] == MOOD_CALM && ps.symptomDays[0] == 3);

  // Library > Bestiary
  openScreen(scrLibrary);
  turn(3);                         // the paw print
  shot("27g-library-bestiary");
  press(BTN_PUSH);
  CHECK(app_top() == scrBestiary);
  run(400);
  shot("27h-bestiary-pets");
  CHECK(scrBestiary->tourSel() == -1);                     // the parade, by itself
  std::vector<uint16_t> pic(hal_canvas().getFramebuffer(), hal_canvas().getFramebuffer() + SCREEN_W * SCREEN_H);
  run(3000);
  shot("27h2-parade");
  CHECK(memcmp(pic.data(), hal_canvas().getFramebuffer(), pic.size() * 2));   // it walks on
  press(BTN_PUSH);                                          // a click stops the nearest
  CHECK(app_top() == scrBestiary && scrBestiary->tourSel() >= 0);
  int first = scrBestiary->tourSel();
  run(1500); shot("27i-bestiary-past");
  for (int k = 1; k <= 3; k++) {                            // round all three, either way
    turn(1); run(200); if (k == 1) shot("27i2-spinning");
    run(1500);
    CHECK(scrBestiary->tourSel() == (first + k) % 3);
    char nm[24]; snprintf(nm, sizeof nm, "27i%d-spotlight", 2 + k); shot(nm);
  }
  turn(-1); run(1500);
  CHECK(scrBestiary->tourSel() == (first + 2) % 3);
  run(9000);
  CHECK(scrBestiary->tourSel() >= 0);
  run(3500);                                                // left alone, they walk on
  CHECK(scrBestiary->tourSel() == -1);
  press(BTN_B);
  run(400);
  shot("27j-bestiary-species");
  int dex = e1.species;            // turn to the first pet's creature
  for (int i = 0; i < dex - 1; i++) emu.clicks += 1;
  run(400);
  shot("27k-bestiary-species-raised");
  press(BTN_B);                    // back to My Pets, the parade
  turn(1);
  for (int k = 0; k < 3 && scrBestiary->tourSel() != 2; k++) turn(1);
  CHECK(scrBestiary->tourSel() == 2);   // the first pet, the last in line
  run(1500);
  press(BTN_PUSH);
  CHECK(app_top() != scrBestiary);
  run(300);
  shot("27l-overview-top");
  turn(5);
  shot("27m-overview-habits");
  turn(5);
  shot("27n-overview-moods");
  press(BTN_B);
  shot("27o-overview-checkins");
  turn(8);
  shot("27p-overview-moments");
  turn(20);
  shot("27q-overview-end");
  press(BTN_PUSH);                 // compare with the next pet
  run(200);
  shot("27r-compare");
  turn(1);
  shot("27s-compare-live");
  backHome();
  CHECK(app_top() == scrHome);

  // every overlay on the first pet's adult, for the art review
  Sprite sp;
  if (sp.load((int16_t)e1.species, 2)) {
    Canvas &g = hal_canvas();
    for (int page = 0; page < 2; page++) {
      g.fillScreen(0xEF5F);
      int k = 0;
      for (int h = 0; h < HABIT_COUNT; h++) {
        if (h == HABIT_ENTERTAIN || (h < 4) != (page == 0)) continue;
        for (int bad = 0; bad < 2; bad++, k++) {
          int cx = 60 + (k % 2) * 120, gy = 72 + (k / 2) * 80;
          uint8_t a = ACT_IDLE;
          bool fl = spriteFacesLeft(sp, a);
          OverlayPlace pl = {&sp, a, 0, cx, gy, fl ? -0.55f : 0.55f};
          uint8_t id = overlayId((HabitID)h, bad);
          g.fillRect(cx - 60, gy + 1, 120, 14, 0xC5B1);
          overlayBehind(g, pl, id, 400);
          spriteDrawScaled(g, sp, a, 0, cx, gy, pl.scale, 0, 0, SCREEN_W, SCREEN_H);
          overlayFront(g, pl, id, 400);
          textMid(g, cx, gy + 7, 1, 0x3007, overlayName(id));
        }
      }
      emuSavePng((shots + (page ? "/27u-overlays-2.png" : "/27t-overlays-1.png")).c_str());
    }
    sp.unload();
  }
  bestiaryClearAll();
  checkinClearAll();
}


// Wi-Fi, the clock and the weather (spec 20.1, 20.2), with the emulator's pretend networks.
static int typeSet = 0, typeCur = 0;   // where the password screen's wheel is (it opens on "a")
static void typeWifi(const char *text) {
  static const char *const SETS[4] = {"abcdefghijklmnopqrstuvwxyz", "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "0123456789 ",
                                      "!@#$%^&*()-_=+.,:;?/\\|'\"<>[]{}~`"};
  int &set = typeSet, &cur = typeCur;
  for (const char *p = text; *p; p++) {
    int k = 0, idx = -1;
    for (; k < 4; k++) { const char *f = strchr(SETS[k], *p); if (f) { idx = (int)(f - SETS[k]); break; } }
    if (idx < 0) continue;
    while (set != k) { press(BTN_B); set = (set + 1) % 4; cur = 0; }
    for (int k = cur; k != idx; k += idx > cur ? 1 : -1) turn(idx > cur ? 1 : -1);   // a click at a time
    cur = idx;
    press(BTN_PUSH);
  }
}

static void testNet() {
  // the JSON reader and the clock's way back from seconds
  const char *doc = "{\"a\":{\"b\":[1,-2.5,\"x\\\"y\"]},\"n\":-3.75,\"s\":\"hi\"}";
  char str[16];
  CHECK(jsonNum(jsonAt(jsonKey(jsonKey(doc, "a"), "b"), 0)) == 1);
  CHECK(jsonFloat(jsonAt(jsonKey(jsonKey(doc, "a"), "b"), 1)) == -2.5 && jsonFloat(jsonKey(doc, "n")) == -3.75);
  CHECK(jsonStr(jsonAt(jsonKey(jsonKey(doc, "a"), "b"), 2), str, sizeof str) && !strcmp(str, "x\"y"));
  CHECK(!jsonKey(doc, "zz") && !jsonAt(jsonKey(doc, "s"), 0) && jsonNum(nullptr, 7) == 7);
  DateTime a = {2028, 2, 29, 23, 59, 58};
  DateTime b = dtFromSecs(dtSecs(a));
  CHECK(b.y == 2028 && b.mo == 2 && b.d == 29 && b.h == 23 && b.mi == 59 && b.s == 58);
  CHECK(weatherKindOf(0) == WX_CLEAR && weatherKindOf(2) == WX_PARTLY && weatherKindOf(45) == WX_FOG);
  CHECK(weatherKindOf(53) == WX_DRIZZLE && weatherKindOf(81) == WX_RAIN && weatherKindOf(75) == WX_SNOW);
  CHECK(weatherKindOf(95) == WX_STORM && weatherKindOf(200) == WX_NONE);

  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emuClearStore();
  netBegin();
  DateTime now = {2026, 12, 10, 11, 55, 0};
  hal_rtc_write(now);
  CHECK(!netHasWifi() && !netDue(now, true, 0));
  bool clockSet = true;
  CHECK(netSync(now, true, clockSet) == SYNC_NOT_SET && !clockSet && emu.wifiConnects == 0);
  // joining: the wrong password, then the right one; Wi-Fi is off afterwards either way
  CHECK(!netTryJoin("Ber's Wi-Fi", "nope") && !emu.wifiOn);
  CHECK(netTryJoin("Ber's Wi-Fi", "tama1234") && !emu.wifiOn);
  netSetWifi("Ber's Wi-Fi", "tama1234");
  CHECK(netHasWifi() && !strcmp(netSsid(), "Ber's Wi-Fi") && netDue(now, true, 0));
  // a sync: Portland (UTC-8), the internet says 20:00:00 UTC, so the clock (5 min slow) is set to noon
  emu.ntpUtc = (long long)dtSecs(DateTime{2026, 12, 10, 20, 0, 0});
  emu.httpLog.clear();
  CHECK(netSync(now, true, clockSet) == SYNC_OK && clockSet && !emu.wifiOn);
  DateTime r;
  CHECK(hal_rtc_read(r) && r.h == 12 && r.mi == 0 && r.d == 10);
  const NetState &ns = netState();
  CHECK(!strcmp(ns.city, "Portland") && ns.tzOffset == -28800 && ns.lat > 45.5f && ns.lat < 45.53f);
  CHECK(ns.tempF10 == 473 && ns.wxKind == WX_RAIN && ns.wxCode == 61 && ns.isDay == 1);
  CHECK(ns.sunriseMin == 7 * 60 + 43 && ns.sunsetMin == 16 * 60 + 28 && ns.lastSync == dtSecs(r));
  CHECK(emu.httpLog.size() == 2 && emu.httpLog[1].find("latitude=45.520") != std::string::npos &&
        emu.httpLog[1].find("temperature_unit=fahrenheit") != std::string::npos);
  CHECK(netWeather(r, true) == WX_RAIN && netWeather(dtFromSecs(dtSecs(r) + 13 * 3600), true) == WX_NONE);
  CHECK(!netDue(r, true, 0) && netDue(dtFromSecs(dtSecs(r) + 3 * 3600), true, 0));
  // kept over a restart
  netBegin();
  CHECK(netHasWifi() && netState().tempF10 == 473 && !strcmp(netState().city, "Portland"));
  // a clock that's right isn't touched
  CHECK(netSync(r, true, clockSet) == SYNC_OK && !clockSet);
  // trouble: no internet; the network gone
  emu.http["http://ip-api.com/json"] = "";
  emu.http["https://api.open-meteo.com/v1/forecast"] = "";
  CHECK(netSync(r, true, clockSet) == SYNC_NO_WEATHER);   // the old location still gives the clock
  emu.wifiAps.clear();
  CHECK(netSync(r, true, clockSet) == SYNC_NO_JOIN && !emu.wifiOn);
  // no clock yet: try at once, then every 30 minutes
  netBegin();
  CHECK(netDue(r, false, 1000));
  netSync(r, false, clockSet);
  CHECK(!netDue(r, false, 2000) && netDue(r, false, 1000 + 30 * 60000));
  netForget();
  CHECK(!netHasWifi() && !netDue(r, true, 0) && netState().haveWeather);

  // Settings > Wi-Fi: pick the network, type the password with the knob, and it syncs
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emuClearStore();
  hal_rtc_write(DateTime{2026, 12, 10, 11, 55, 0});
  emu.ntpUtc = (long long)dtSecs(DateTime{2026, 12, 10, 20, 0, 0});
  app_setup();
  onboard();
  run(500);
  openScreen(scrSettings);
  turn(10);
  run(600);
  shot("28a-settings-wifi");
  press(BTN_PUSH);
  run(300);
  shot("28b-wifi");
  press(BTN_PUSH);                 // Network: look around
  run(300);
  shot("28c-wifi-list");
  press(BTN_PUSH);                 // Ber's Wi-Fi
  CHECK(!strcmp(app_top()->title, "Wi-Fi password"));
  typeSet = typeCur = 0;
  typeWifi("tama12");
  typeWifi("3");
  press(BTN_A);                    // a slip: delete it
  typeWifi("34");
  shot("28d-wifi-password");
  longPress();                     // join
  run(300);
  CHECK(netHasWifi() && !strcmp(netSsid(), "Ber's Wi-Fi") && !strcmp(app_top()->title, "Wi-Fi"));
  run(1200);
  DateTime t;
  CHECK(hal_rtc_read(t) && t.h == 12 && t.mi == 0);
  shot("28e-wifi-synced");
  // a wrong password says so and stays
  press(BTN_PUSH);
  run(300);
  press(BTN_PUSH);
  typeSet = typeCur = 0;
  typeWifi("wrong");
  longPress();
  run(300);
  CHECK(!strcmp(app_top()->title, "Wi-Fi password"));
  shot("28f-wifi-wrong");
  backHome();
  // with the screen off, it syncs by itself every 3 hours
  int before = emu.wifiConnects;
  app_sleep_now();
  run(2000);
  CHECK(emu.wifiConnects == before);
  hal_rtc_write(DateTime{2026, 12, 10, 15, 30, 0});
  run(2500);
  CHECK(emu.wifiConnects == before + 1 && !emu.wifiOn);
  press(BTN_PUSH);                 // wake it again for the tests after
  run(400);
  netForget();

  // how each kind of weather looks: the Living Room window and the cottage (not the street: Ber)
  CHECK(weatherNow() == WX_NONE || weatherNow() == WX_RAIN);
  const WeatherKind SHOW[] = {WX_CLOUDY, WX_RAIN, WX_SNOW, WX_FOG, WX_STORM};
  const char *NAME[] = {"cloudy", "rain", "snow", "fog", "storm"};
  for (int i = 0; i < 5; i++) {
    weatherForce(SHOW[i]);
    CHECK(weatherNow() == SHOW[i]);
    backHome();
    run(700);
    char nm[48];
    snprintf(nm, sizeof nm, "28g-window-%s", NAME[i]);
    shot(nm);
    zoom(-1);
    run(900);
    snprintf(nm, sizeof nm, "28h-house-%s", NAME[i]);
    shot(nm);
  }
  weatherForce(-1);
  backHome();
}


// The music player (spec 20.3): tests/sd/music is a small card made by tests/make_music.py.
// The nightly music sync (spec 20.4), against a pretend server (tests/server) and a copy of the test card
static int syncCalls = 0;
static int32_t cardVersion() {
  size_t n = 0;
  uint8_t *m = hal_file_load("/music/manifest.json", &n, 64 * 1024);
  if (!m) return -1;
  std::string t((const char *)m, n);
  hal_file_free(m);
  return (int32_t)jsonNum(jsonKey(t.c_str(), "version"), -1);
}
static bool cardHas(const char *path, long size = -1) {
  HalFile *f = hal_fopen(path);
  if (!f) return false;
  bool ok = size < 0 || (long)hal_fsize(f) == size;
  hal_fclose(f);
  return ok;
}
static void testMusicSync() {
  CHECK(musicCrc32(0, "123456789", 9) == 0xCBF43926u);   // zlib's CRC-32, as the server writes it
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emuClearStore();
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::remove_all("msync_card", ec);
  fs::copy("tests/sd", "msync_card", fs::copy_options::recursive, ec);
  fs::copy_file("msync_card/music/art/alb1.565", "msync_card/music/art/alb2.565", ec);   // art only the song to go uses
  fs::create_directories("msync_card/animals", ec);   // the emulator calls it a card when it has a sprite
  if (FILE *f = fopen("msync_card/animals/p001.bin", "wb")) fclose(f);
  emu.sdPath = "msync_card";
  emu.serveUrl = "http://192.168.4.64:8484/";
  emu.serveDir = "tests/server";
  netBegin();
  musicSyncBegin();
  DateTime night{2026, 12, 12, 0, 40, 0};
  // off until Ber turns it on; the NAS by default
  CHECK(!musicSyncCfg().nightly && !strcmp(musicSyncCfg().url, "http://192.168.4.64:8484/") && musicSyncCfg().minBattery == 50);
  CHECK(musicSyncLast().result == MS_NEVER && !musicSyncDue(night, true, 0));
  MusicSyncReport r = musicSyncRun(true, night, nullptr);
  CHECK(r.result == MS_NO_WIFI);
  netSetWifi("Ber's Wi-Fi", "tama1234");
  // Check: what a sync would do, changing nothing
  r = musicSyncRun(true, night, nullptr);
  CHECK(r.result == MS_CHECKED && r.serverVersion == 8 && r.cardVersion == 7 && r.toGet == 3 && r.toDelete == 1);
  CHECK(r.bytesToGet == 49138 + 33255 + 49138);
  CHECK(cardHas("/music/tracks/2c/2cToneC0000000000000cc.mp3") && !cardHas("/music/tracks.tsv.new") && !emu.wifiOn);
  // stopped part way through the first song (a button): the old song is gone, the new one half there
  syncCalls = 0;
  r = musicSyncRun(false, night, [](const char *w, uint64_t, uint64_t) { return strcmp(w, "Songs") || ++syncCalls < 2; });
  CHECK(r.result == MS_STOPPED && !emu.wifiOn);
  CHECK(cardHas("/music/tracks/4d/4dNewOne00000000000dd.mp3.part", 32768) && !cardHas("/music/tracks/4d/4dNewOne00000000000dd.mp3"));
  CHECK(!cardHas("/music/tracks/2c/2cToneC0000000000000cc.mp3") && !cardHas("/music/art/alb2.565") && cardHas("/music/art/alb1.565"));
  CHECK(cardVersion() == 7);
  // on again: one song isn't on the server yet (404), one breaks off and carries on from where it was
  emu.http404 = {"5eLate0000000000000ee.mp3"};
  emu.httpCutUrl = "6fBig00000000000000ff.mp3";
  emu.httpCutAfter = 20000;
  emu.httpOpens.clear();
  r = musicSyncRun(false, night, nullptr);
  CHECK(r.result == MS_PARTLY && r.got == 2 && r.failed == 1 && r.art == 1 && r.playlists == 2);
  bool resumed4d = false, resumed6f = false;
  for (auto &o : emu.httpOpens) {
    if (o.first.find("4dNewOne") != std::string::npos && o.second == 32768) resumed4d = true;
    if (o.first.find("6fBig") != std::string::npos && o.second == 20000) resumed6f = true;
  }
  CHECK(resumed4d && resumed6f);
  CHECK(cardHas("/music/tracks/4d/4dNewOne00000000000dd.mp3", 49138) && cardHas("/music/tracks/6f/6fBig00000000000000ff.mp3", 49138));
  CHECK(!cardHas("/music/tracks/6f/6fBig00000000000000ff.mp3.part") && !cardHas("/music/tracks/5e/5eLate0000000000000ee.mp3"));
  CHECK(cardHas("/music/art/alb3.565", 28800) && !cardHas("/music/art/alb4.565"));   // alb4 has no art on the server
  CHECK(!cardHas("/music/playlists/zebra-songs.m3u") && cardHas("/music/playlists/new-list.m3u"));
  {   // Tree Sap's snapshot didn't change: its file wasn't fetched again
    size_t n = 0;
    uint8_t *t = hal_file_load("/music/playlists/tree-sap.m3u", &n, 64 * 1024);
    CHECK(t && std::string((const char *)t, n).find("Should Not Be Fetched") == std::string::npos);
    if (t) hal_file_free(t);
  }
  // the card lists only what it has; the manifest stays old, so the next night tries the missing song again
  CHECK(cardVersion() == 7);
  CHECK(musicLoad() && musicPlaylistCount() == 4 && !strcmp(musicPlaylist(1).name, "All songs") && musicPlaylist(1).count == 4);
  CHECK(!strcmp(musicPlaylist(2).name, "Brand New Things") && !strcmp(musicPlaylist(3).name, "Cafe Mix"));
  CHECK(musicOpen(2) == 2 && musicArtistCount() == 4);
  // the next night it's there: done, and the manifest last
  emu.http404.clear();
  r = musicSyncRun(false, night, nullptr);
  CHECK(r.result == MS_DONE && r.toGet == 1 && r.got == 1 && cardVersion() == 8 && !cardHas("/music/tracks.tsv.new"));
  CHECK(musicLoad() && musicPlaylist(1).count == 5);
  r = musicSyncRun(false, night, nullptr);
  CHECK(r.result == MS_UP_TO_DATE && r.got == 0);
  // a playlist copied before the server had its songs is an empty file, though its snapshot is the same: fetched again
  if (FILE *f = fopen("msync_card/music/playlists/new-list.m3u", "wb")) { fputs("#EXTM3U\n#PLAYLIST:Brand New Things\n", f); fclose(f); }
  CHECK(musicLoad() && musicOpen(2) == 0);
  r = musicSyncRun(false, night, nullptr);
  CHECK(r.result == MS_DONE && r.playlists == 1 && r.got == 0);
  CHECK(musicLoad() && !strcmp(musicPlaylist(2).name, "Brand New Things") && musicOpen(2) == 2);
  r = musicSyncRun(false, night, nullptr);
  CHECK(r.result == MS_UP_TO_DATE && r.playlists == 0);
  CHECK(musicSyncTakeNews() == 3 && musicSyncTakeNews() == 0);   // "+3 new songs", once
  // verify: every song the card lists is there, the right size and CRC
  MusicVerify v = musicSyncVerify(true, nullptr);
  CHECK(!v.noList && v.songs == 5 && !v.missing && !v.wrongSize && !v.badCrc && !v.stopped);
  if (FILE *f = fopen("msync_card/music/tracks/4d/4dNewOne00000000000dd.mp3", "r+b")) { fputc(0x55, f); fclose(f); }   // one byte spoilt
  fs::remove("msync_card/music/tracks/5e/5eLate0000000000000ee.mp3", ec);
  v = musicSyncVerify(false, nullptr);
  CHECK(v.songs == 5 && v.missing == 1 && !v.wrongSize && !v.badCrc);   // sizes only: the spoilt byte isn't seen
  v = musicSyncVerify(true, nullptr);
  CHECK(v.songs == 5 && v.missing == 1 && v.badCrc == 1);
  // the card lists a song it doesn't have: the next sync fetches it (and the spoilt one stays, its size is right)
  r = musicSyncRun(false, night, nullptr);
  CHECK(r.result == MS_DONE && r.toGet == 1 && r.got == 1 && cardHas("/music/tracks/5e/5eLate0000000000000ee.mp3", 33255));
  CHECK(musicSyncTakeNews() == 1);
  // the server can't be reached
  musicSyncSetUrl("http://10.0.0.9:8484");
  CHECK(!strcmp(musicSyncCfg().url, "http://10.0.0.9:8484/"));
  CHECK(musicSyncRun(true, night, nullptr).result == MS_NO_SERVER);
  musicSyncSetUrl("http://192.168.4.64:8484/");
  // nightly: only once switched on, 00:30 to 5 am, once a night, with enough battery (or charging)
  musicSyncSetNightly(true);
  DateTime next{2026, 12, 13, 0, 40, 0}, early{2026, 12, 13, 0, 20, 0}, day{2026, 12, 13, 14, 0, 0};
  uint32_t later = hal_millis() + 3600000;
  CHECK(!musicSyncDue(night, true, later) || musicSyncLast().result == MS_NO_SERVER);
  CHECK(musicSyncDue(next, true, later) && !musicSyncDue(early, true, later) && !musicSyncDue(day, true, later));
  CHECK(!musicSyncDue(next, false, later));   // not with the clock unset
  emu.batteryPct = 30;
  CHECK(!musicSyncDue(next, true, later));
  emu.charging = true;
  CHECK(musicSyncDue(next, true, later));
  emu.charging = false;
  emu.batteryPct = 87;
  musicSyncSetNightly(false);
  CHECK(!musicSyncDue(next, true, later) && musicSyncCfg().nightly == 0);
  musicSyncBegin();   // kept
  CHECK(musicSyncCfg().nightly == 0 && musicSyncLast().result == MS_NO_SERVER);
  emu.sdPath = "";                 // (the copy's stand-in sprite is empty: don't let the app draw with it)
  fs::remove_all("msync_card", ec);
}

// The nightly sync starts with the screen off: left alone 10 minutes when it's due, the screen goes off for it
static void testNightlyScreenOff() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.ntpUtc = 0;                    // no internet clock: it would set the real time
  emu.sdPath = "sdcard";
  emuClearStore();
  app_setup();
  onboard();
  emu.rtcOffset = 0;                   // (setting up set the clock)
  emu.rtcFixedTime = dtSecs(DateTime{2026, 12, 12, 0, 20, 0}) - hal_millis() / 1000;   // 00:20 now
  run(100);
  settings.sleepIdx = SLEEP_COUNT - 1;   // the screen-off timer: never
  netSetWifi("Ber's Wi-Fi", "tama1234");
  musicSyncSetUrl("http://10.0.0.9:8484/");   // nobody there: nothing is fetched
  musicSyncSetNightly(true);
  run(5 * 60 * 1000);                  // 00:25: not yet
  CHECK(!app_asleep() && musicSyncLast().result == MS_NEVER);
  run(4 * 60 * 1000);                  // 00:29
  press(BTN_PUSH);                     // someone's about
  run(8 * 60 * 1000);                  // 00:37, but touched 8 minutes ago
  CHECK(!app_asleep() && musicSyncLast().result == MS_NEVER);
  run(3 * 60 * 1000);                  // 10 minutes alone: off, and it tries
  CHECK(app_asleep() && musicSyncLast().result == MS_NO_SERVER);
  press(BTN_PUSH);
  run(500);
  CHECK(!app_asleep());
  musicSyncSetNightly(false);
  musicSyncSetUrl("http://192.168.4.64:8484/");
  netForget();
}

// UI sounds (spec 25): each jingle, saved as shots/sfx-*.wav to listen to
static int pullSound(std::vector<int16_t> *keep) {   // the whole sound, as the audio thread would take it
  static int16_t buf[1024 * 2];
  int total = 0, n;
  while ((n = emuAudioPull(buf, 1024)) > 0 && total < 44100 * 10) {
    total += n;
    if (keep) keep->insert(keep->end(), buf, buf + n * 2);
  }
  return total;
}
static void saveWav(const char *path, const std::vector<int16_t> &lr) {
  FILE *f = fopen(path, "wb");
  if (!f) return;
  uint32_t data = (uint32_t)lr.size() * 2, rate = 44100, br = rate * 4, sz = 36 + data, fmt = 16;
  uint16_t pcm = 1, ch = 2, align = 4, bits = 16;
  fwrite("RIFF", 1, 4, f); fwrite(&sz, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
  fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f);
  fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
  fwrite(lr.data(), 2, lr.size(), f);
  fclose(f);
}
static void testSounds() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;             // not the PC's clock: from 21 Dec 2026 on, the test pet would grow up mid-test
  emu.rtcFixedTime = dtSecs(DateTime{2026, 12, 11, 20, 1, 0});
  emuClearStore();
  playerStop();                    // (the music test before may have left a song on)
  run(100);
  settingsLoad();
  CHECK(settings.sound == 5);   // on, halfway, to start with
  settings.music = 0;           // (the sounds by themselves)
  settings.sleepIdx = SLEEP_COUNT - 1;   // (the app from the test before is still running: keep it awake)
  for (int k = 0; k < SFX_COUNT; k++) {
    emu.audioPeak = 0;
    soundPlay((Sfx)k);
    CHECK(emu.audioOn);
    std::vector<int16_t> lr;
    int frames = pullSound(&lr);
    int ms = frames * 1000 / 44100;
    CHECK(emu.audioPeak > 1000 && emu.audioPeak < 20000);   // heard, not too loud
    CHECK(ms + 40 >= (int)soundLengthMs((Sfx)k) && ms <= (int)soundLengthMs((Sfx)k) + 40);
    char path[64];
    snprintf(path, sizeof path, "shots/sfx-%d-%s.wav", k, SFX_NAMES[k]);
    for (char *c = path; *c; c++) if (*c == ' ') *c = '-';
    saveWav(path, lr);
    run(5000);
  }
  // a click doesn't cut off a jingle; a jingle does cut off a click
  soundPlay(SFX_NEED_MET);
  pullSound(nullptr);   // (the thread would take it bit by bit; here it's all at once)
  soundPlay(SFX_CLICK);
  CHECK(pullSound(nullptr) == 0);
  run(1000);
  soundPlay(SFX_CLICK);
  soundPlay(SFX_COIN);
  CHECK(pullSound(nullptr) * 1000 / 44100 + 40 >= (int)soundLengthMs(SFX_COIN));
  // a game's sounds take over from each other; the dial's tick gives way to them
  run(1000);
  soundPlay(SFX_G_THROW);
  soundPlay(SFX_G_CLANG);
  CHECK(pullSound(nullptr) * 1000 / 44100 + 40 >= (int)soundLengthMs(SFX_G_CLANG));
  soundPlay(SFX_G_CRASH);
  soundPlay(SFX_TICK);
  CHECK(pullSound(nullptr) * 1000 / 44100 + 40 >= (int)soundLengthMs(SFX_G_CRASH));
  // the zoom's whoosh follows the dial: a quarter a click, run together when the clicks come quickly
  run(1000);
  int whole = (int)soundLengthMs(SFX_ZOOM_IN) * 441 / 10;
  for (int k = 0; k < 4; k++) soundScrub(SFX_ZOOM_IN, k, k + 1, 4);   // a quick turn: all four at once
  std::vector<int16_t> quick;
  int got = pullSound(&quick);
  CHECK(got > whole - 50 && got < whole + 50);
  saveWav("shots/sfx-zoom-quick.wav", quick);
  run(1000);
  std::vector<int16_t> slow;
  int parts = 0;
  for (int k = 0; k < 4; k++) {   // a slow one: a quarter, then it waits for the next click
    soundScrub(SFX_ZOOM_IN, k, k + 1, 4);
    int q = pullSound(&slow);
    if (q > whole / 4 - 50 && q < whole / 4 + 50) parts++;
    run(150);
    if (k < 3) { CHECK(pullSound(nullptr) == 0); slow.insert(slow.end(), 44100 / 5 * 2, 0); }   // (silence while it waits)
  }
  CHECK(parts == 4);
  saveWav("shots/sfx-zoom-stepped.wav", slow);
  run(1000);
  soundScrub(SFX_ZOOM_IN, 0, 1, 4);   // a click in, then back: the way-out whoosh's last quarter
  pullSound(nullptr);
  soundScrub(SFX_ZOOM_OUT, 3, 4, 4);
  got = pullSound(nullptr);
  int out = (int)soundLengthMs(SFX_ZOOM_OUT) * 441 / 10;
  CHECK(got > out / 4 - 50 && got < out / 4 + 50);
  // the headphone output goes off a few seconds after the last sound
  run(1000);
  CHECK(emu.audioOn);
  run(3000);
  CHECK(!emu.audioOn);
  // louder and quieter; off is silent
  settings.sound = 10;
  emu.audioPeak = 0;
  soundPlay(SFX_LOG);
  pullSound(nullptr);
  int loud = emu.audioPeak;
  settings.sound = 1;
  run(2000);
  emu.audioPeak = 0;
  soundPlay(SFX_LOG);
  pullSound(nullptr);
  CHECK(emu.audioPeak * 5 < loud);
  run(5000);
  settings.sound = 0;
  soundPlay(SFX_COIN);
  CHECK(!emu.audioOn);
  settings.sound = 5;
  if (app_asleep()) { press(BTN_PUSH); run(300); }
}

// Background music (decision 113): made-up loops on a card of its own
static void writeBgm(const char *path, int hz, uint32_t loop, uint32_t n) {
  FILE *f = fopen(path, "wb");
  if (!f) return;
  uint32_t h[3] = {22050, loop, n};
  fwrite("TBGM", 1, 4, f);
  fwrite(h, 4, 3, f);
  for (uint32_t i = 0; i < n; i++) {
    int16_t x = (int16_t)(8000 * sin(2 * 3.14159265 * hz * i / 22050.0));
    fwrite(&x, 2, 1, f);
  }
  fclose(f);
}
// A book (docs/ereader.md §4): tests/sd/books/lib/a0b1c2d3e4f5.tbk is made by tests/make_tbk.py.
static void testBook() {
  emu.sdPath = "tests/sd";
  Book b;
  CHECK(!b.open("/books/lib/none.tbk") && !b.ok());
  CHECK(b.open("/books/lib/a0b1c2d3e4f5.tbk", true));
  CHECK(!strcmp(b.id, "a0b1c2d3e4f5") && !strcmp(b.title, "The Test Book") && !strcmp(b.author, "Tama Tests"));
  CHECK(b.textLen == 12516 && b.words > 1500);
  CHECK(b.chapters() == 3 && !strcmp(b.chapter(1).title, "Chapter Two") && b.chapter(0).start == 0);
  CHECK(b.chapter(2).start + b.chapter(2).len == b.textLen);
  CHECK(b.chapterAt(0) == 0 && b.chapterAt(b.chapter(1).start) == 1 && b.chapterAt(b.chapter(1).start - 1) == 0);
  CHECK(b.chapterAt(b.textLen - 1) == 2);
  // the text: the heading code, then the heading
  CHECK(b.byteAt(0) == TBK_HEADING && b.byteAt(b.textLen) == -1);
  int avail = 0;
  const char *t = b.text(1, 11, &avail);
  CHECK(t && !strncmp(t, "Chapter One", 11) && avail >= 11);
  // across a window's edge, and back again
  const char *far = b.text(9000, 100, &avail);
  CHECK(far && avail >= 100);
  char keep[100];
  memcpy(keep, far, 100);
  CHECK(b.text(100, 10) && b.text(9000, 100) && !memcmp(b.text(9000, 100), keep, 100));
  CHECK(b.text(b.textLen - 5, 50, &avail) && avail == 5);
  // anchors and characters: the em dash is 3 bytes; its middle steps back to its start
  t = b.text(0, 2000, &avail);
  const char *dash = strstr(t, "\xE2\x80\x94");
  CHECK(dash != nullptr);
  uint32_t dp = dash - t;
  CHECK(b.charStart(dp + 1) == dp && b.charStart(dp + 2) == dp && b.charStart(dp) == dp);
  char an[33];
  b.anchor(1, an);
  CHECK(strlen(an) == 32 && !strncmp(an, "Chapter One\n", 12));
  b.anchor(dp - 31, an);   // 31 bytes, then the dash would be cut: it's left out
  CHECK(strlen(an) == 31);
  b.anchor(b.textLen - 3, an);
  CHECK(strlen(an) == 3);
  // pictures: a tall one, and a wide one with a sideways copy
  TbkPicture p0, p1;
  CHECK(b.pictures() == 2 && b.picture(0, p0) && b.picture(1, p1) && !b.picture(2, p0 = p0));
  CHECK(p0.w == 200 && p0.h == 300 && p0.sideLen == 0);
  CHECK(p1.w == 240 && p1.h == 135 && p1.sideLen > 0 && p1.sideW == 240 && p1.sideH == 320);
  std::vector<uint8_t> jpg(p1.len);
  CHECK(b.readPicture(p1.off, p1.len, jpg.data()) && jpg[0] == 0xFF && jpg[1] == 0xD8);
  CHECK(b.text(1, 11) && !strncmp(b.text(1, 11), "Chapter One", 11));   // the text still reads after
  // the cover
  CHECK(b.hasCover && b.coverW == 120 && b.coverH == 180);
  std::vector<uint16_t> cov(120 * 180);
  CHECK(b.readCover(cov.data()) && cov[0] != 0);
  b.close();
  CHECK(!b.ok() && !b.text(0, 1));
  // a damaged copy: opens without the check, fails with it
  std::error_code ec;
  std::filesystem::create_directories("book_card/books/lib", ec);
  std::filesystem::copy_file("tests/sd/books/lib/a0b1c2d3e4f5.tbk", "book_card/books/lib/bad.tbk",
                             std::filesystem::copy_options::overwrite_existing, ec);
  FILE *f = fopen("book_card/books/lib/bad.tbk", "r+b");
  fseek(f, 5000, SEEK_SET); fputc('#', f); fclose(f);
  emu.sdPath = "book_card";
  CHECK(b.open("/books/lib/bad.tbk") && !b.open("/books/lib/bad.tbk", true));
  f = fopen("book_card/books/lib/bad.tbk", "r+b");
  fputc('X', f); fclose(f);   // not a TBK2 at all
  CHECK(!b.open("/books/lib/bad.tbk"));
  // Ber's real books, if a copy is on the emulator's own card (never committed)
  emu.sdPath = "sdcard";
  int real = 0, good = 0;
  for (auto &e : std::filesystem::directory_iterator("sdcard/books/lib", ec)) {
    if (e.path().extension() != ".tbk") continue;
    real++;
    std::string path = "/books/lib/" + e.path().filename().string();
    if (!b.open(path.c_str(), true)) { printf("book: %s didn't open\n", path.c_str()); continue; }
    bool ok = b.chapters() >= 1 && b.textLen > 0 && strlen(b.id) == 12;
    for (int i = 1; i < b.chapters(); i++) ok = ok && b.chapter(i).start >= b.chapter(i - 1).start;
    for (int i = 0; i < b.pictures(); i++) { TbkPicture pp; ok = ok && b.picture(i, pp) && pp.len > 0; }
    uint32_t sum = 0;   // read it all, a window at a time (sum: so the reads are used)
    for (uint32_t pos = 0; pos < b.textLen; pos += 4000) { const char *q = b.text(pos, 4000); ok = ok && q; if (q) sum += (uint8_t)q[0]; }
    if (ok && sum != 1) good++; else if (!ok) printf("book: %s looks wrong\n", path.c_str()); else good++;
  }
  if (real) { printf("book: %d of Ber's books read\n", good); CHECK(good == real); }
}

// Pages (docs/ereader.md §6): every page starts where the last one ended, "back" finds each page
// again, chapters and pictures start pages, and nothing runs into the footer.
static int walkBook(Book &b, Layout &lay, int maxPages, int *pictures, const char *name) {
  Page p, q;
  uint32_t at = 0;
  int pages = 0, bad = 0;
  std::vector<uint32_t> starts;
  while (at < b.textLen && pages < maxPages) {
    if (!lay.page(at, p)) { bad++; break; }
    if (p.end <= at) { bad++; break; }
    if (p.picture >= 0 && pictures) (*pictures)++;
    for (int i = 0; i < p.n; i++) {
      const PageLine &L = p.line[i];
      if (L.start < p.start || L.end > p.end || L.start > L.end) bad++;
      if (L.y > lay.bottom() + 2) bad++;
      if (L.x < 0 || L.x >= SCREEN_W) bad++;
    }
    if (lay.pageStart(at) != at) bad++;
    starts.push_back(at);
    at = p.end;
    pages++;
  }
  for (size_t i = 1; i < starts.size(); i++) if (lay.prevStart(starts[i]) != starts[i - 1]) bad++;
  for (int c = 0; c < b.chapters(); c++) if (b.chapter(c).start < at && lay.pageStart(b.chapter(c).start) != b.chapter(c).start) bad++;
  if (bad) printf("reader: %s: %d problems in %d pages\n", name, bad, pages);
  return bad ? -pages : pages;
}

static void testReader() {
  emu.sdPath = "tests/sd";
  Book b;
  TfnSet f;
  CHECK(b.open("/books/lib/a0b1c2d3e4f5.tbk") && f.load("literata", 18));
  Layout lay;
  ReaderLayout cfg;
  lay.setup(&b, &f, cfg);
  Page p;
  CHECK(lay.page(0, p) && p.n > 6 && p.picture < 0 && p.line[0].kind == LN_HEADING);
  CHECK(p.line[0].x > cfg.margin + 30);                       // the heading is centred
  CHECK(p.line[1].kind == LN_TEXT && p.line[1].x == cfg.margin + 18);   // indented first line
  CHECK(p.line[2].x == cfg.margin);
  int pics = 0;
  int pages = walkBook(b, lay, 500, &pics, "test book");
  CHECK(pages > 10 && pics == 3);
  // the scene break and the quote are there, the long word was cut
  bool sawBreak = false, sawQuote = false, cut = false;
  for (uint32_t at = 0; at < b.textLen; at = p.end) {
    lay.page(at, p);
    for (int i = 0; i < p.n; i++) {
      sawBreak |= p.line[i].kind == LN_BREAK;
      sawQuote |= p.line[i].kind == LN_QUOTE && p.line[i].x > cfg.margin + 20;
      int c = b.byteAt(p.line[i].end);
      if (p.line[i].kind == LN_TEXT && c > ' ' && c != '\n' && b.byteAt(p.line[i].end - 1) != '-') cut = true;
    }
  }
  CHECK(sawBreak && sawQuote && cut);
  // any position shows on the page that holds it
  for (uint32_t pos : {0u, 1u, 777u, 4000u, 9999u, b.textLen - 1}) {
    uint32_t s0 = lay.pageStart(pos);
    lay.page(s0, p);
    CHECK(s0 <= pos && pos < p.end);
  }
  // smaller type and no indent: more on a page
  TfnSet small;
  CHECK(small.load("atkinson", 14));   // only Regular at 14: the other styles fall back to it
  Layout lay2;
  ReaderLayout cfg2;
  cfg2.indent = false; cfg2.spacing10 = 10;
  lay2.setup(&b, &small, cfg2);
  int pages2 = walkBook(b, lay2, 500, nullptr, "test book, small");
  CHECK(pages2 > 0 && pages2 < pages);

  // the reader screen
  hal_save("bpa0b1c2d3e4f5", "", 0);
  backHome();
  CHECK(!readerOpen("nope") && readerOpen("a0b1c2d3e4f5"));
  run(50);
  CHECK(app_top() == scrReader && readerPage().start == 0);
  shot("reader-1-chapter");
  press(BTN_B);
  uint32_t second = readerPage().start;
  CHECK(second > 0 && readerSavedPos("a0b1c2d3e4f5") == second);
  shot("reader-2-page");
  press(BTN_A);
  CHECK(readerPage().start == 0 && readerSavedPos("a0b1c2d3e4f5") == 0);
  press(BTN_A);   // the first page: nothing
  CHECK(app_top() == scrReader && readerPage().start == 0);
  // on to the first picture (tall: no sideways copy), then the wide one (shown sideways)
  int guard = 0;
  while (readerPage().picture < 0 && guard++ < 50) press(BTN_B);
  CHECK(readerPage().picture == 0);
  uint16_t *fb = hal_canvas().getFramebuffer();
  CHECK(fb[160 * SCREEN_W + 120] != READER_THEMES[THEME_DAY].pictureBg);
  shot("reader-3-picture");
  while (readerPage().picture != 1 && guard++ < 50) press(BTN_B);
  CHECK(readerPage().picture == 1 && fb[5 * SCREEN_W + 120] != READER_THEMES[THEME_DAY].pictureBg);   // fills the screen
  shot("reader-4-sideways");
  readerPrefs.sideways = false;
  press(BTN_A); press(BTN_B);
  CHECK(readerPage().picture == 1 && fb[5 * SCREEN_W + 120] == READER_THEMES[THEME_DAY].pictureBg);   // a band across
  shot("reader-5-wide");
  readerPrefs.sideways = true;
  press(BTN_B);
  CHECK(readerPage().picture == 0);   // two pictures in a row: two picture pages
  uint32_t left = readerPage().start;
  // closing and opening again: the same page
  zoom(-1);
  CHECK(app_top() != scrReader && readerSavedPos("a0b1c2d3e4f5") == left);
  readerOpen("a0b1c2d3e4f5");
  run(50);
  CHECK(readerPage().start == left);
  // to the end: the end card
  while (readerPage().end < 12516 && guard++ < 200) press(BTN_B);
  shot("reader-6-last");
  press(BTN_B);
  shot("reader-7-end");
  CHECK(app_top() == scrReader);
  readerPrefs.theme = THEME_NIGHT;
  press(BTN_A);
  shot("reader-8-night");
  readerPrefs.theme = THEME_DAY;
  press(BTN_A);
  CHECK(app_top() == scrReader);
  zoom(-1);
  CHECK(app_top() != scrReader);

  // Ber's real books on the emulator's own card (never committed): the first pages of each, and
  // a shot of one page in each
  emu.sdPath = "sdcard";
  std::error_code ec;
  int real = 0, good = 0;
  for (auto &e : std::filesystem::directory_iterator("sdcard/books/lib", ec)) {
    if (e.path().extension() != ".tbk") continue;
    std::string id = e.path().stem().string(), path = "/books/lib/" + id + ".tbk";
    Book rb;
    TfnSet rf;
    if (!rb.open(path.c_str()) || !rf.load("literata", 18)) continue;
    real++;
    Layout rl;
    rl.setup(&rb, &rf, cfg);
    if (walkBook(rb, rl, 400, nullptr, id.c_str()) > 0) good++;
  }
  if (real) { printf("reader: %d of Ber's books laid out\n", good); CHECK(good == real); }
  emu.sdPath = "sdcard";
}

// The reading ruler, the reader menu, bookmarks and settings (docs/ereader.md §6.2a, §6.3)
static void testReaderMenu() {
  emu.sdPath = "tests/sd";
  // JSON strings: escapes both ways
  char esc[64], back[64];
  jsonEscape("a\"b\\c\nd\x01" "e", esc, sizeof esc);
  CHECK(!strcmp(esc, "a\\\"b\\\\c\\nd\\u0001e"));
  std::string doc = std::string("\"") + esc + "\"";
  CHECK(jsonStr(doc.c_str(), back, sizeof back) && !strcmp(back, "a\"b\\c\nd\x01" "e"));
  CHECK(jsonStr("\"caf\\u00e9 \\u2014\"", back, sizeof back) && !strcmp(back, "caf\xC3\xA9 \xE2\x80\x94"));
  // a folder's list
  int n = 0;
  CHECK(hal_list("/books/fonts", [](const char *, bool, uint32_t, void *u) { (*(int *)u)++; }, &n) == 9 && n == 9);
  CHECK(hal_list("/books/nothing", nullptr, nullptr) == -1);

  // sentences: "Ms. Ada" and "Mr. Pell" don't end one
  Book b;
  TfnSet f;
  CHECK(b.open("/books/lib/a0b1c2d3e4f5.tbk") && f.load("literata", 18));
  Layout lay;
  ReaderLayout cfg;
  lay.setup(&b, &f, cfg);
  Page p;
  uint32_t st[80];
  bool sawMs = false, splitMs = false;
  for (uint32_t at = 0; at < b.textLen; at = p.end) {
    lay.page(at, p);
    int ns = lay.sentences(p, st, 80);
    if (p.picture >= 0) { CHECK(ns == 0); continue; }
    CHECK(ns >= 1 && st[0] == p.start && st[ns] == p.end);
    for (int i = 0; i < ns; i++) CHECK(st[i] < st[i + 1]);
    for (int i = 1; i < ns; i++) {
      const char *t = b.text(st[i] - 5, 5);
      if (t && !strncmp(t, " Ms. ", 5)) splitMs = true;
      if (t && (!strncmp(t + 1, "Ms. ", 4) || !strncmp(t + 1, "Mr. ", 4))) splitMs = true;
    }
    const char *t0 = b.text(p.start, (int)(p.end - p.start));
    if (t0 && std::string(t0, p.end - p.start).find("Ms. Ada") != std::string::npos) sawMs = true;
  }
  CHECK(sawMs && !splitMs);

  // the ruler in lines: on, down the page, over to the next, back again
  hal_save("bpa0b1c2d3e4f5", "", 0);
  hal_save("rdprefs", "", 0);
  std::filesystem::remove("tests/sd/books/state.json");
  readerPrefs = ReaderPrefs();
  std::filesystem::remove("tests/sd/books/lib/a0b1c2d3e4f5.notes.json");
  backHome();
  CHECK(readerOpen("a0b1c2d3e4f5"));
  run(50);
  CHECK(readerRuler() == -1 && !strcmp(readerMode(), "read"));
  turn(1);
  CHECK(readerRuler() == 0);
  turn(1); turn(1);
  CHECK(readerRuler() == 2 && readerPage().start == 0);
  shot("reader-ruler-lines");
  int lines = readerPage().n;
  for (int i = 2; i < lines - 1; i++) turn(1);
  CHECK(readerRuler() == lines - 1 && readerPage().start == 0);
  turn(1);   // past the last line: the next page, on its first
  CHECK(readerPage().start > 0 && readerRuler() == 0);
  uint32_t second = readerPage().start;
  turn(-1);  // back before the first: the page before, on its last
  CHECK(readerPage().start == 0 && readerRuler() == lines - 1);
  press(BTN_B);   // a page turn clears it
  CHECK(readerPage().start == second && readerRuler() == -1);
  press(BTN_A);
  // sentences, from the menu
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "menu"));
  turn(3);                          // Reading ruler: Lines
  app_inject(EV_CLICK); run(30);    // -> Sentences
  CHECK(readerPrefs.ruler == RULER_SENTENCES);
  press(BTN_A);
  CHECK(!strcmp(readerMode(), "read"));
  turn(1); turn(1);
  CHECK(readerRuler() == 1);
  shot("reader-ruler-sentences");
  readerPrefs.ruler = RULER_LINES;
  readerPrefsSave();

  // a bookmark: the ribbon, the notes file, the list
  app_inject(EV_CLICK); run(30);
  turn(2);
  app_inject(EV_CLICK); run(30);   // Bookmark this page
  CHECK(!strcmp(readerMode(), "read"));
  shot("reader-bookmarked");
  BookNotes nt;
  CHECK(nt.load("a0b1c2d3e4f5") && nt.marks.size() == 1 && nt.marks[0].pos == readerPage().start);
  CHECK(!strncmp(nt.marks[0].anchor, "\x03" "Chapter One", 12));   // the heading code kept in the anchor
  press(BTN_B); press(BTN_B);
  app_inject(EV_CLICK); run(30);
  turn(4);                         // Bookmarks (1)
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "list"));
  shot("reader-bookmarks");
  app_inject(EV_CLICK); run(30);   // jump to it
  CHECK(!strcmp(readerMode(), "read") && readerPage().start == 0);
  // chapters
  app_inject(EV_CLICK); run(30);
  turn(5);
  app_inject(EV_CLICK); run(30);
  shot("reader-chapters");
  turn(2);
  app_inject(EV_CLICK); run(30);
  CHECK(readerPage().start == b.chapter(2).start);
  // Go to %
  app_inject(EV_CLICK); run(30);
  turn(6);
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "percent"));
  int was = readerPage().start * 100 / b.textLen;
  for (int i = 0; i < 50 - was; i++) turn(1);
  for (int i = 0; i < was - 50; i++) turn(-1);
  shot("reader-goto");
  app_inject(EV_CLICK); run(30);
  if (!(readerPage().start <= b.textLen / 2 && readerPage().end > b.textLen / 2)) printf("reader: goto was %d, now %u..%u of %u\n", was, (unsigned)readerPage().start, (unsigned)readerPage().end, (unsigned)b.textLen);
  CHECK(readerPage().start <= b.textLen / 2 && readerPage().end > b.textLen / 2);
  // the font: Atkinson (the card here has it at 14 and 18), then its size
  app_inject(EV_CLICK); run(30);
  turn(7);
  app_inject(EV_CLICK); run(30);
  turn(1);
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerPrefs.face, "atkinson") && readerPrefs.size == 18 && !strcmp(readerMode(), "menu"));
  uint32_t at18 = readerPage().start;
  turn(1);                          // Size
  app_inject(EV_CLICK); run(30);
  turn(-1);                         // 14 px
  app_inject(EV_CLICK); run(30);
  CHECK(readerPrefs.size == 14 && readerPage().start <= at18);
  shot("reader-size14");
  press(BTN_A);                     // back to the menu
  turn(-1);                         // Font
  app_inject(EV_CLICK); run(30);
  turn(-1);
  app_inject(EV_CLICK); run(30);    // Literata again (18, the nearest it has)
  CHECK(!strcmp(readerPrefs.face, "literata") && readerPrefs.size == 18);
  // layout: wider margins, no indent
  turn(2);                          // Layout
  app_inject(EV_CLICK); run(30);
  app_inject(EV_CLICK); run(30);    // margins 10 -> 12
  turn(2);
  app_inject(EV_CLICK); run(30);    // indent off
  CHECK(readerPrefs.layout.margin == 12 && !readerPrefs.layout.indent);
  shot("reader-layout");
  readerPrefs.layout = ReaderLayout();
  press(BTN_A);
  // colours: Sepia, then a custom background
  turn(1);                          // Colours
  app_inject(EV_CLICK); run(30);
  turn(1);
  app_inject(EV_CLICK); run(30);
  CHECK(readerPrefs.theme == THEME_SEPIA && readerTheme().bg == READER_THEMES[THEME_SEPIA].bg);
  turn(4);                          // Edit custom colours
  app_inject(EV_CLICK); run(30);
  CHECK(readerPrefs.theme == THEME_CUSTOM && readerPrefs.customSet && readerTheme().bg == READER_THEMES[THEME_SEPIA].bg);
  turn(1);                          // Background
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "colour"));
  turn(7);                          // swatch 7, a pale green
  app_inject(EV_CLICK); run(30);    // to red
  turn(-2);
  shot("reader-colour-edit");
  app_inject(EV_LONG_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "list") && readerTheme().bg != READER_THEMES[THEME_SEPIA].bg);
  uint16_t mine = readerTheme().bg;
  // A undoes an edit
  app_inject(EV_CLICK); run(30);
  turn(3);
  press(BTN_A);
  CHECK(readerTheme().bg == mine);
  // the settings outlive the reader
  press(BTN_A); press(BTN_A);
  CHECK(!strcmp(readerMode(), "menu"));
  turn(2);                          // Book info
  app_inject(EV_CLICK); run(30);
  shot("reader-info");
  press(BTN_A); press(BTN_A);
  zoom(-1);
  CHECK(app_top() != scrReader);
  readerPrefs = ReaderPrefs();
  readerPrefsLoad();
  CHECK(readerPrefs.theme == THEME_CUSTOM && readerTheme().bg == mine && readerPrefs.ruler == RULER_LINES);
  // deleting the bookmark (long click, then yes)
  readerOpen("a0b1c2d3e4f5");
  run(50);
  app_inject(EV_CLICK); run(30);
  turn(4);
  app_inject(EV_CLICK); run(30);
  app_inject(EV_LONG_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "confirm"));
  app_inject(EV_CLICK); run(30);
  CHECK(nt.load("a0b1c2d3e4f5") && nt.marks.empty());
  press(BTN_A);
  zoom(-1);
  hal_save("rdprefs", "", 0);
  std::filesystem::remove("tests/sd/books/state.json");
  readerPrefs = ReaderPrefs();
  std::filesystem::remove("tests/sd/books/lib/a0b1c2d3e4f5.notes.json");
  emu.sdPath = "sdcard";
}

// The dictionary and the highlighter (docs/ereader.md §6.4, §6.5); tests/sd/books/dict/en.tdx is
// make_tdx.py's little dictionary
static void testReaderWords() {
  emu.sdPath = "tests/sd";
  // looking words up
  char k[48];
  CHECK(Dict::normalize("\xE2\x80\x9CStones,\xE2\x80\x9D", 13, k, sizeof k) == 6 && !strcmp(k, "stones"));
  CHECK(Dict::normalize("Cat\xE2\x80\x99s", 8, k, sizeof k) == 3 && !strcmp(k, "cat"));
  CHECK(Dict::normalize("\x01" "CAF\xC3\x89" "\x01", 7, k, sizeof k) == 5 && !strcmp(k, "caf\xC3\xA9"));
  Dict d;
  CHECK(!d.open("/books/dict/none.tdx"));
  CHECK(d.open() && d.keys() == 9);
  std::string e;
  CHECK(d.lookup("Stones.", 7, e, k, sizeof k) && !strcmp(k, "stones") && e.rfind("\x03stone\n", 0) == 0);
  CHECK(d.lookup("Rain", 4, e) && e.find("\x01the rain kept on all night\x01") != std::string::npos);
  CHECK(d.lookup("CAF\xC3\x89", 5, e) && e.rfind("\x03" "cat", 0) == 0);
  CHECK(!d.lookup("zebra", 5, e) && e.empty());
  CHECK(!d.lookup("aardvark", 8, e) && !d.lookup("zzz", 3, e) && !d.lookup("...", 3, e, k, sizeof k) && !k[0]);
  CHECK(d.lookup("rain-cat", 8, e) && e.find("\x03rain") == 0 && e.find("\x03" "cat") != std::string::npos);   // a part at a time
  d.close();

  // the page's words
  Book b;
  TfnSet f;
  CHECK(b.open("/books/lib/a0b1c2d3e4f5.tbk") && f.load("literata", 18));
  Layout lay;
  lay.setup(&b, &f, ReaderLayout());
  Page p;
  uint32_t ws[400], we[400];
  int total = 0;
  bool sawMr = false;
  for (uint32_t at = 0; at < b.textLen; at = p.end) {
    lay.page(at, p);
    int n = lay.words(p, ws, we, 400);
    if (p.picture >= 0) { CHECK(n == 0); continue; }
    for (int i = 0; i < n; i++) {
      CHECK(ws[i] < we[i] && we[i] <= p.end && (!i || ws[i] >= we[i - 1]));
      const char *t = b.text(ws[i], we[i] - ws[i]);
      int c0 = (uint8_t)t[0], cl = (uint8_t)t[we[i] - ws[i] - 1];
      CHECK(c0 != ' ' && c0 != '.' && c0 != ',' && cl != '.' && cl != ',' && cl != '-' && cl != '\'');
      if (we[i] - ws[i] == 2 && !strncmp(t, "Mr", 2)) sawMr = true;   // "Mr." without its point
    }
    total += n;
  }
  CHECK(total > 1500 && sawMr);
  // and a made-up page: hyphens and apostrophes inside, codes and a dash between
  const char *txt = "well-being, don\xE2\x80\x99t \x01it\x01" "al\xE2\x80\x94ics 'quoted' -x- caf\xC3\xA9.\n";
  Book m;
  m.openText(txt, strlen(txt));
  Layout ml;
  ml.setup(&m, &f, ReaderLayout());
  ml.page(0, p);
  int n = ml.words(p, ws, we, 400);
  const char *want[] = {"well-being", "don\xE2\x80\x99t", "it\x01" "al", "ics", "quoted", "x", "caf\xC3\xA9"};
  if (n != 7) for (int i = 0; i < n; i++) printf("word %d: [%.*s]\n", i, (int)(we[i] - ws[i]), txt + ws[i]);
  CHECK(n == 7);
  for (int i = 0; i < n && i < 7; i++) CHECK(std::string(txt + ws[i], we[i] - ws[i]) == want[i]);

  // in the reader: Dictionary, the word cursor, an entry
  hal_save("bpa0b1c2d3e4f5", "", 0);
  hal_save("rdprefs", "", 0);
  std::filesystem::remove("tests/sd/books/state.json");
  readerPrefs = ReaderPrefs();
  std::filesystem::remove("tests/sd/books/lib/a0b1c2d3e4f5.notes.json");
  backHome();
  CHECK(readerOpen("a0b1c2d3e4f5"));
  run(50);
  app_inject(EV_CLICK); run(30);
  app_inject(EV_CLICK); run(30);    // Dictionary
  CHECK(!strcmp(readerMode(), "pick"));
  lay.page(0, p);
  n = lay.words(p, ws, we, 400);
  CHECK(!strncmp(b.text(ws[0], 7), "Chapter", 7));
  turn(3);                          // Chapter One On stones
  shot("reader-dict-pick");
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "entry"));
  shot("reader-dict-entry");
  press(BTN_A);                     // another word
  CHECK(!strcmp(readerMode(), "pick"));
  turn(1);                          // rain
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "entry"));
  app_inject(EV_CLICK); run(30);    // straight back to reading
  CHECK(!strcmp(readerMode(), "read") && readerPage().start == 0);
  // no entry: stays picking
  app_inject(EV_CLICK); run(30);
  app_inject(EV_CLICK); run(30);
  app_inject(EV_CLICK); run(30);    // "Chapter"
  CHECK(!strcmp(readerMode(), "pick"));
  shot("reader-dict-none");
  // past the last word: the next page
  for (int i = 0; i < n; i++) turn(1);
  CHECK(readerPage().start == p.end);
  turn(-1);
  CHECK(readerPage().start == 0);
  press(BTN_A);
  CHECK(!strcmp(readerMode(), "read"));

  // the highlighter: across a page
  app_inject(EV_CLICK); run(30);
  turn(1);
  app_inject(EV_CLICK); run(30);    // Highlighter
  CHECK(!strcmp(readerMode(), "pick"));
  turn(3);                          // stones
  app_inject(EV_CLICK); run(30);    // the start
  turn(-2);                         // not before it
  for (int i = 0; i < n - 4 + 2; i++) turn(1);   // onto the next page, its second word
  CHECK(readerPage().start == p.end);
  shot("reader-highlighting");
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "read"));
  BookNotes nt;
  CHECK(nt.load("a0b1c2d3e4f5") && nt.highlights.size() == 1);
  if (nt.highlights.size()) {
    const Highlight &h = nt.highlights[0];
    CHECK(h.start == ws[3] && h.end > p.end && h.text.rfind("stones rain on", 0) == 0 && h.text.find('\n') == std::string::npos);
    CHECK(h.text.size() < h.end - h.start + 2);
  }
  press(BTN_A);
  shot("reader-highlighted");
  // in the list, after the bookmarks' place; then removing it from the highlighter
  app_inject(EV_CLICK); run(30);
  turn(4);
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "list"));
  shot("reader-marks-highlights");
  press(BTN_A);
  turn(-3);                         // Highlighter
  app_inject(EV_CLICK); run(30);
  turn(4);                          // "rain", inside it
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "confirm"));
  app_inject(EV_CLICK); run(30);
  CHECK(nt.load("a0b1c2d3e4f5") && nt.highlights.empty());

  // no dictionary on the card: a message, no picking
  zoom(-1);
  std::filesystem::rename("tests/sd/books/dict/en.tdx", "tests/sd/books/dict/en.tdx.away");
  readerOpen("a0b1c2d3e4f5");
  run(50);
  app_inject(EV_CLICK); run(30);
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(readerMode(), "menu"));
  shot("reader-dict-missing");
  std::filesystem::rename("tests/sd/books/dict/en.tdx.away", "tests/sd/books/dict/en.tdx");
  press(BTN_A);
  zoom(-1);
  hal_save("rdprefs", "", 0);
  std::filesystem::remove("tests/sd/books/state.json");
  readerPrefs = ReaderPrefs();
  std::filesystem::remove("tests/sd/books/lib/a0b1c2d3e4f5.notes.json");
  emu.sdPath = "sdcard";
}

// My Books and /books/state.json (docs/ereader.md §7, §11)
static void testMyBooks() {
  emu.sdPath = "tests/sd";
  const char *A = "a0b1c2d3e4f5", *B = "b1c2d3e4f5a6";
  std::filesystem::copy_file("tests/sd/books/lib/a0b1c2d3e4f5.tbk", "tests/sd/books/lib/b1c2d3e4f5a6.tbk",
                             std::filesystem::copy_options::overwrite_existing);
  hal_save("bpa0b1c2d3e4f5", "", 0);
  hal_save("bpb1c2d3e4f5a6", "", 0);
  hal_save("rdprefs", "", 0);
  std::filesystem::remove("tests/sd/books/state.json");
  readerPrefs = ReaderPrefs();
  readerPrefsLoad();
  readerBooks().clear();
  backHome();
  myBooksOpen();
  run(50);
  CHECK(app_top() == scrMyBooks && myBooksCount() == 2);
  CHECK(myBooksPercent(0) == -1 && myBooksPercent(1) == -1);
  shot("mybooks-new");
  // the look with the dark reading colours (decision 135)
  for (int th : {THEME_NIGHT, THEME_LOW}) {
    readerPrefs.theme = th;
    app_inject(EV_B); run(20); shot(th == THEME_NIGHT ? "mybooks-night" : "mybooks-low");
  }
  readerPrefs.theme = THEME_DAY;
  turn(2); run(200); shot("mybooks-borrow-tile");
  turn(-2); run(200);
  // read the second a little: it comes first after
  turn(1);
  app_inject(EV_CLICK); run(50);
  CHECK(app_top() == scrReader);
  press(BTN_B); press(BTN_B); press(BTN_B);
  uint32_t at = readerPage().start;
  zoom(-1);                         // close: back to My Books
  CHECK(app_top() == scrMyBooks);
  CHECK(!strcmp(myBooksId(0), B) && myBooksPercent(0) > 0 && myBooksPercent(1) == -1);
  shot("mybooks");
  // state.json has it all
  CHECK(hal_file_exists("/books/state.json"));
  readerBooks().clear();
  readerPrefs = ReaderPrefs();
  readerPrefsLoad();
  BookState *st = readerBook(B, false);
  CHECK(st && st->position == at && st->percent == myBooksPercent(0) && !st->finished && st->lastRead[0] == '2');
  CHECK(st && !strncmp(st->anchor, "\x03" "Chapter", 8) == false && st->anchor[0]);
  CHECK(!readerBook(A, false));
  // without the board's own copy (a fresh board, the same card), the file says where
  hal_save("bpb1c2d3e4f5a6", "", 0);
  CHECK(readerSavedPos(B) == at);
  // settings round trip through the file
  readerPrefs.theme = THEME_CUSTOM;
  readerPrefs.customSet = true;
  readerPrefs.custom[1] = 0x1234;
  readerPrefs.ruler = RULER_SENTENCES;
  readerPrefs.layout.spacing10 = 15;
  readerPrefs.layout.indent = false;
  snprintf(readerPrefs.face, sizeof readerPrefs.face, "atkinson");
  readerMaxBooks = 5;
  readerPrefsSave();
  readerPrefs = ReaderPrefs();
  readerMaxBooks = 3;
  readerPrefsLoad();
  CHECK(readerPrefs.theme == THEME_CUSTOM && readerTheme().bg == 0x1234 && readerPrefs.ruler == RULER_SENTENCES);
  CHECK(readerPrefs.layout.spacing10 == 15 && !readerPrefs.layout.indent && !strcmp(readerPrefs.face, "atkinson"));
  CHECK(readerMaxBooks == 5 && readerBook(B, false) && readerBook(B, false)->position == at);
  readerPrefs = ReaderPrefs();
  readerMaxBooks = 3;
  readerPrefsSave();
  // finishing a book
  backHome();
  CHECK(readerOpen(A));
  run(50);
  for (int i = 0; i < 300 && app_top() == scrReader; i++) press(BTN_B);   // to the end card, then out
  CHECK(app_top() != scrReader);
  readerPrefsLoad();
  CHECK(readerBook(A, false) && readerBook(A, false)->finished && readerBook(A, false)->percent == 100);
  myBooksOpen();
  run(50);
  CHECK(!strcmp(myBooksId(0), A));
  shot("mybooks-finished");
  // the Borrow row is last: it opens Browse
  turn(5);
  app_inject(EV_CLICK); run(30);
  CHECK(app_top() == scrBrowse);
  press(BTN_A);
  CHECK(app_top() == scrMyBooks);
  press(BTN_A);
  CHECK(app_top() != scrMyBooks);
  std::filesystem::remove("tests/sd/books/lib/b1c2d3e4f5a6.tbk");
  std::filesystem::remove("tests/sd/books/state.json");
  hal_save("bpa0b1c2d3e4f5", "", 0);
  hal_save("bpb1c2d3e4f5a6", "", 0);
  readerBooks().clear();
  emu.sdPath = "sdcard";
}

// The library's catalog and Browse (docs/ereader.md §3, §7.1); tests/sd/books/catalog.tsv is make_catalog.py's
static void slowTurn(int n) { for (int i = 0; i < (n < 0 ? -n : n); i++) { turn(n < 0 ? -1 : 1); run(100); } }

static void testBrowse() {
  emu.sdPath = "tests/sd";
  Catalog c;
  CHECK(!c.load("/books/none.tsv") && c.count() == 0);
  CHECK(c.load() && c.count() == 14);
  auto id = [&](const std::vector<int> &l, int i) { return std::string(c.book(l[i]).id); };
  const std::vector<int> &t = c.list(CAT_TITLE);
  CHECK(id(t, 0) == "c0ffee000001" && id(t, 1) == "c0ffee000002" && id(t, 12) == "c0ffee00000d");   // 1999, Apple, ..., Zebra
  CHECK(!strcmp(c.book(t[1]).titleKey, "Apple a Day"));
  std::vector<int> a = c.list(CAT_AUTHOR);
  CHECK(id(a, 0) == "c0ffee000005" && id(a, 1) == "c0ffee00000a" && id(a, 3) == "c0ffee000002");    // Albers, Diver, .., Lee
  CHECK(!strcmp(c.book(a[0]).authorKey, "albers") && !strcmp(c.book(a[3]).authorKey, "lee"));
  CHECK(id(a, 8) == "c0ffee000003" && id(a, 9) == "c0ffee000004");                                 // Quill, by title
  std::vector<int> nw = c.list(CAT_NEWEST);
  CHECK(id(nw, 0) == "c0ffee000004" && id(nw, 1) == "a0b1c2d3e4f5" && id(nw, 13) == "c0ffee000005");
  std::vector<int> f = c.list(CAT_TITLE, "lOvE");
  CHECK(f.size() == 2 && id(f, 0) == "c0ffee000008" && id(f, 1) == "c0ffee00000a");   // a title, and an author
  CHECK(c.list(CAT_TITLE, "zzz").empty() && c.list(CAT_TITLE, "").size() == 14);
  CHECK(c.letterAt(t, CAT_TITLE, 'B') == 2 && c.letterAt(t, CAT_TITLE, '#') == 0 && c.letterAt(t, CAT_TITLE, 'Y') == 12);
  CHECK(c.letterAt(a, CAT_AUTHOR, 'L') == 3);
  CHECK(c.find("c0ffee000007") >= 0 && c.find("ffffffffffff") == -1);
  char tm[16];
  catReadingTime(2414, tm, sizeof tm);
  CHECK(!strcmp(tm, "~10 min"));
  catReadingTime(120000, tm, sizeof tm);
  CHECK(!strcmp(tm, "~8 h"));
  c.clear();

  // the screen, from My Books' last row
  backHome();
  myBooksOpen();
  run(50);
  slowTurn(1);                      // + Borrow a book (one book on the card)
  app_inject(EV_CLICK); run(50);
  CHECK(app_top() == scrBrowse && !strcmp(browseMode(), "list") && browseShown() == 14 && browseSelected() == -1);
  slowTurn(1);
  CHECK(browseSelected() == 0);
  shot("browse");
  readerPrefs.theme = THEME_NIGHT; turn(1); run(700); turn(-1); run(50); shot("browse-night");
  readerPrefs.theme = THEME_DAY; turn(1); run(700); turn(-1); run(700);
  CHECK(browseSelected() == 0);
  // sorting
  press(BTN_B);
  CHECK(browseOrder() == CAT_AUTHOR && !strcmp(browseShownId(0), "c0ffee000005"));
  shot("browse-author");
  press(BTN_B);
  CHECK(browseOrder() == CAT_NEWEST && !strcmp(browseShownId(0), "c0ffee000004"));
  app_inject(EV_LONG_CLICK); run(30);
  CHECK(!strcmp(browseMode(), "list"));   // no letters in Newest
  press(BTN_B);
  CHECK(browseOrder() == CAT_TITLE);
  // a letter: H
  app_inject(EV_LONG_CLICK); run(30);
  CHECK(!strcmp(browseMode(), "letter"));
  slowTurn(8);
  shot("browse-letter");
  app_inject(EV_CLICK); run(30);
  CHECK(browseSelected() == 7 && !strcmp(browseShownId(7), "c0ffee000009"));   // Harbour Lights
  // fast turns go faster
  turn(1); run(10); turn(1); run(10); turn(1); run(10); turn(1); run(10);
  CHECK(browseSelected() > 11);
  // search: L O V E
  slowTurn(-30);
  CHECK(browseSelected() == -1);
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(browseMode(), "search"));
  slowTurn(11); app_inject(EV_CLICK); run(30);
  slowTurn(3); app_inject(EV_CLICK); run(30);
  slowTurn(7); app_inject(EV_CLICK); run(30);
  slowTurn(-17); app_inject(EV_CLICK); run(30);
  CHECK(browseShown() == 2);
  shot("browse-search");
  press(BTN_A);                     // takes the E back
  CHECK(browseShown() == 2 && !strcmp(browseMode(), "search"));
  slowTurn(0); app_inject(EV_CLICK); run(30);
  app_inject(EV_LONG_CLICK); run(30);
  CHECK(!strcmp(browseMode(), "list") && browseSelected() == 0 && !strcmp(browseShownId(0), "c0ffee000008"));
  // its details, then the next
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(browseMode(), "detail"));
  shot("browse-detail");
  slowTurn(1);
  CHECK(browseSelected() == 1);
  press(BTN_A);
  press(BTN_A);                     // clears the search
  CHECK(browseShown() == 14 && app_top() == scrBrowse);
  // a book on the Tama: Read opens it
  slowTurn(11);
  CHECK(!strcmp(browseShownId(browseSelected()), "a0b1c2d3e4f5"));
  shot("browse-ontama");
  app_inject(EV_CLICK); run(30);
  shot("browse-detail-ontama");
  app_inject(EV_CLICK); run(50);
  CHECK(app_top() == scrReader);
  zoom(-1);
  CHECK(app_top() == scrBrowse);
  press(BTN_A); press(BTN_A);
  CHECK(app_top() == scrMyBooks);
  press(BTN_A);
  // a subtitle and a series on the details page
  browseOpen();
  run(30);
  slowTurn(3);                      // Bramble Hollow
  app_inject(EV_CLICK); run(30);
  shot("browse-detail-series");
  slowTurn(-1);                     // An Apple a Day
  shot("browse-detail-subtitle");
  press(BTN_A); press(BTN_A);
  // no catalog
  std::filesystem::rename("tests/sd/books/catalog.tsv", "tests/sd/books/catalog.tsv.away");
  browseOpen();
  run(30);
  shot("browse-none");
  CHECK(app_top() == scrBrowse);
  press(BTN_A);
  CHECK(app_top() != scrBrowse);
  std::filesystem::rename("tests/sd/books/catalog.tsv.away", "tests/sd/books/catalog.tsv");
  std::filesystem::remove("tests/sd/books/state.json");
  hal_save("bpa0b1c2d3e4f5", "", 0);
  backHome();
  emu.sdPath = "sdcard";
}

// Borrowing, trading and returning (docs/ereader.md §7.2, §9), against a pretend library: its API answers
// through emu.httpPost and its book files come from tests/srv/ (the pretend music server's way)
static std::string fileText(const char *p) {
  FILE *f = fopen(p, "rb");
  if (!f) return "";
  std::string s;
  char b[4096];
  for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
  fclose(f);
  return s;
}
static uint32_t fileCrc(const char *p) {
  std::string s = fileText(p);
  return musicCrc32(0, s.data(), s.size());
}
static void waitTask() { for (int i = 0; i < 200 && libTaskShowing() && !strcmp(libTaskOutcome(), "working"); i++) run(50); }

static void testBorrow() {
  emu.sdPath = "tests/sd";
  namespace fs = std::filesystem;
  const char *SRV = "http://10.0.0.2:8484/";
  fs::copy_file("tests/sd/books/lib/a0b1c2d3e4f5.tbk", "tests/a0b1c2d3e4f5.tbk.keep", fs::copy_options::overwrite_existing);   // in case
  fs::create_directories("tests/srv/books/tbk");
  for (const char *id : {"c0ffee000003", "c0ffee000009", "c0ffee00000b"})
    fs::copy_file("tests/sd/books/lib/a0b1c2d3e4f5.tbk", std::string("tests/srv/books/tbk/") + id + ".tbk", fs::copy_options::overwrite_existing);
  uint32_t crc = fileCrc("tests/srv/books/tbk/c0ffee000003.tbk");
  uint32_t size = fs::file_size("tests/srv/books/tbk/c0ffee000003.tbk");
  emu.serveUrl = SRV;
  emu.serveDir = "tests/srv";
  musicSyncSetUrl(SRV);
  netSetWifi("Ber's Wi-Fi", "tama1234");
  std::vector<std::string> returns;
  emu.httpPost = [&](const std::string &url, const std::string &body, std::string &reply) {
    if (url.find("/api/tama/books/return") != std::string::npos) { returns.push_back(body); reply = "{\"ok\": true}"; return 200; }
    if (url.find("/api/tama/books/checkout") == std::string::npos) return 404;
    for (const char *id : {"c0ffee000003", "c0ffee000009"})
      if (body.find(std::string("\"id\":\"") + id + "\"") != std::string::npos) {
        char r[700];
        snprintf(r, sizeof r, "{\"ok\": true, \"url\": \"books/tbk/%s.tbk\", \"size\": %u, \"crc32\": \"%08x\", \"position\": %d, "
                 "\"title\": \"%s\", \"author\": \"Ada Quill\", \"highlights\": [{\"start\": 700, \"end\": 720, \"text\": \"a \\\"quoted\\\" bit\", "
                 "\"created\": \"2026-12-01 10:00:00\"}], \"bookmarks\": [{\"pos\": 900, \"anchor\": \"x\", \"label\": \"\", \"created\": \"2026-12-02 09:00:00\"}]}",
                 id, (unsigned)size, (unsigned)crc, id[11] == '3' ? 5000 : 0, id[11] == '3' ? "Bramble Hollow" : "Harbour Lights");
        reply = r;
        return 200;
      }
    if (body.find("c0ffee00000b") != std::string::npos) {   // the file the library has is damaged
      char r[300];
      snprintf(r, sizeof r, "{\"ok\": true, \"url\": \"books/tbk/c0ffee00000b.tbk\", \"size\": %u, \"crc32\": \"deadbeef\", \"position\": 0}", (unsigned)size);
      reply = r;
      return 200;
    }
    reply = "{\"error\": \"That book isn't in the library anymore\"}";
    return 400;
  };
  hal_save("rdprefs", "", 0);
  fs::remove("tests/sd/books/state.json");
  readerPrefs = ReaderPrefs();
  readerPrefsLoad();
  emu.postLog.clear();

  // borrowing Bramble Hollow (room for it)
  backHome();
  myBooksOpen();
  run(30);
  browseOpen();
  run(30);
  slowTurn(3);
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(browseShownId(browseSelected()), "c0ffee000003") && !strcmp(browseMode(), "detail"));
  app_inject(EV_CLICK); run(30);
  CHECK(libTaskShowing());
  waitTask();
  CHECK(!strcmp(libTaskOutcome(), "done"));
  shot("borrow-done");
  CHECK(emu.wifiJoined.empty() && !emu.wifiOn);   // Wi-Fi off again
  CHECK(emu.postLog.size() == 1 && emu.postLog[0].find("checkout {\"device\":\"tama\",\"id\":\"c0ffee000003\",\"have\":[\"a0b1c2d3e4f5\"]}") != std::string::npos);
  CHECK(fs::file_size("tests/sd/books/lib/c0ffee000003.tbk") == size && !fs::exists("tests/sd/books/lib/c0ffee000003.tbk.part"));
  BookNotes nt;
  CHECK(nt.load("c0ffee000003") && nt.highlights.size() == 1 && nt.highlights[0].text == "a \"quoted\" bit" && nt.marks.size() == 1);
  run(1600);                        // then it opens where Ber left off
  CHECK(app_top() == scrReader && readerPage().start <= 5000 && readerPage().end > 5000);
  shot("borrow-opened");
  zoom(-1);
  CHECK(app_top() == scrBrowse);
  run(50);
  CHECK(!strcmp(browseMode(), "detail"));
  shot("borrow-ontama");            // the button says Read now

  // refused, and damaged
  press(BTN_A);
  slowTurn(7);                      // Quiet Rooms
  CHECK(!strcmp(browseShownId(browseSelected()), "c0ffee00000b"));
  app_inject(EV_CLICK); run(30);
  app_inject(EV_CLICK); run(30);
  waitTask();
  CHECK(!strcmp(libTaskOutcome(), "failed") && strstr(libTaskMessage(), "damaged"));
  CHECK(!fs::exists("tests/sd/books/lib/c0ffee00000b.tbk") && !fs::exists("tests/sd/books/lib/c0ffee00000b.tbk.part"));
  shot("borrow-damaged");
  app_inject(EV_CLICK); run(30);
  CHECK(app_top() == scrBrowse);
  slowTurn(1);                      // The Test Book: on the Tama
  slowTurn(1);                      // Under the Willow: not in the pretend library
  app_inject(EV_CLICK); run(30);
  waitTask();
  CHECK(!strcmp(libTaskOutcome(), "failed") && !strcmp(libTaskMessage(), "That book isn't in the library anymore"));
  app_inject(EV_CLICK); run(30);
  // no Wi-Fi
  netSetWifi("Ber's Wi-Fi", "wrong");
  app_inject(EV_CLICK); run(30);
  waitTask();
  CHECK(!strcmp(libTaskOutcome(), "failed") && strstr(libTaskMessage(), "Wi-Fi"));
  app_inject(EV_CLICK); run(30);
  netSetWifi("Ber's Wi-Fi", "tama1234");
  // a low battery
  emu.batteryPct = 9;
  app_inject(EV_CLICK); run(30);
  waitTask();
  CHECK(!strcmp(libTaskOutcome(), "failed") && strstr(libTaskMessage(), "battery"));
  shot("borrow-battery");
  app_inject(EV_CLICK); run(30);
  emu.batteryPct = 87;

  // full (2 of 2): trading Bramble Hollow in for Harbour Lights
  readerMaxBooks = 2;
  readerPrefsSave();
  slowTurn(-4);                     // Harbour Lights
  CHECK(!strcmp(browseShownId(browseSelected()), "c0ffee000009"));
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(browseMode(), "trade") && browseTradeChoices() == 2);
  slowTurn(1);
  shot("borrow-trade");
  app_inject(EV_CLICK); run(30);
  CHECK(!strcmp(browseMode(), "confirm"));   // it's started: ask
  shot("borrow-trade-ask");
  press(BTN_A);
  CHECK(!strcmp(browseMode(), "trade"));
  app_inject(EV_CLICK); run(30);
  app_inject(EV_CLICK); run(30);
  waitTask();
  CHECK(!strcmp(libTaskOutcome(), "done"));
  CHECK(returns.size() == 1 && returns[0].find("\"id\":\"c0ffee000003\",\"position\":") != std::string::npos);
  CHECK(returns.size() == 1 && returns[0].find("a \\\"quoted\\\" bit") != std::string::npos && returns[0].find("\"pos\": 900") != std::string::npos);
  CHECK(!fs::exists("tests/sd/books/lib/c0ffee000003.tbk") && !fs::exists("tests/sd/books/lib/c0ffee000003.notes.json"));
  CHECK(fs::exists("tests/sd/books/lib/c0ffee000009.tbk") && readerSavedPos("c0ffee000003") == 0);
  readerPrefsLoad();
  CHECK(!readerBook("c0ffee000003", false) && readerBook("c0ffee000009", false));
  run(1600);
  CHECK(app_top() == scrReader);
  zoom(-1);
  // over the max (it was lowered): no trade
  readerMaxBooks = 1;
  readerPrefsSave();
  press(BTN_A);
  slowTurn(1);
  app_inject(EV_CLICK); run(30);
  app_inject(EV_CLICK); run(30);
  CHECK(!libTaskShowing() && !strcmp(browseMode(), "detail"));
  readerMaxBooks = 3;
  readerPrefsSave();
  press(BTN_A); press(BTN_A);

  // returning from My Books: long click, then yes
  CHECK(app_top() == scrMyBooks);
  run(50);
  CHECK(myBooksCount() == 2 && !strcmp(myBooksId(0), "c0ffee000009"));
  app_inject(EV_LONG_CLICK); run(30);
  shot("mybooks-return-ask");
  press(BTN_A);                     // no
  CHECK(app_top() == scrMyBooks && myBooksCount() == 2);
  app_inject(EV_LONG_CLICK); run(30);
  app_inject(EV_CLICK); run(30);
  waitTask();
  CHECK(!strcmp(libTaskOutcome(), "done") && returns.size() == 2);
  shot("mybooks-returned");
  app_inject(EV_CLICK); run(30);
  run(50);
  CHECK(app_top() == scrMyBooks && myBooksCount() == 1 && !fs::exists("tests/sd/books/lib/c0ffee000009.tbk"));
  // the server can't be reached: nothing changes
  emu.httpPost = nullptr;
  app_inject(EV_LONG_CLICK); run(30);
  app_inject(EV_CLICK); run(30);
  waitTask();
  CHECK(!strcmp(libTaskOutcome(), "failed") && strstr(libTaskMessage(), "Couldn't reach the library"));
  CHECK(fs::exists("tests/sd/books/lib/a0b1c2d3e4f5.tbk"));
  app_inject(EV_CLICK); run(30);
  press(BTN_A);

  // cleaning up
  fs::copy_file("tests/a0b1c2d3e4f5.tbk.keep", "tests/sd/books/lib/a0b1c2d3e4f5.tbk", fs::copy_options::overwrite_existing);
  fs::remove("tests/a0b1c2d3e4f5.tbk.keep");
  emu.serveUrl.clear();
  fs::remove_all("tests/srv");
  for (const char *id : {"c0ffee000003", "c0ffee000009", "c0ffee00000b"}) {
    for (const char *ext : {".tbk", ".tbk.part", ".notes.json"}) fs::remove(std::string("tests/sd/books/lib/") + id + ext);
    hal_save((std::string("bp") + id).c_str(), "", 0);
  }
  fs::remove("tests/sd/books/state.json");
  hal_save("bpa0b1c2d3e4f5", "", 0);
  netForget();
  backHome();
  emu.sdPath = "sdcard";
}

// Reading time (docs/ereader.md §8): Focus minutes, sessions for the server, the finish reward
// time passes for the app (hal_millis) but the wall clock stays put, so the pet sleeps on for later tests
static void stillRun(uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 1000) { run(1000); emu.rtcFixedTime -= 1; }
}
static void testReading() {
  namespace fs = std::filesystem;
  emu.sdPath = "tests/sd";
  const char *A = "a0b1c2d3e4f5";   // 2414 words: coins after 241 s of reading
  fs::copy_file("tests/sd/books/lib/a0b1c2d3e4f5.tbk", "tests/a0b1c2d3e4f5.tbk.keep", fs::copy_options::overwrite_existing);
  for (const char *f : {"state.json", "sessions.json", "rewarded.txt"}) fs::remove(std::string("tests/sd/books/") + f);
  hal_save("rdprefs", "", 0);
  hal_save("bpa0b1c2d3e4f5", "", 0);
  readerPrefs = ReaderPrefs();
  readerPrefsLoad();
  readingReset();
  backHome();
  uint16_t focus0 = habitToday(HABIT_FOCUS);
  uint32_t coins0 = walletCoins();

  // 4 page turns 20 s apart: 80 s, a minute of Focus, 20 s carried
  CHECK(readerOpen(A));
  run(50);
  for (int i = 0; i < 4; i++) { stillRun(20000); press(BTN_B); }
  CHECK(habitToday(HABIT_FOCUS) == focus0 + 1 && readingMinutesToday() == 1);
  CHECK(readerBook(A, false) && readerBook(A, false)->secondsRead >= 80 && readerBook(A, false)->secondsRead <= 82);
  // 7 minutes away: counts as 3, and starts a new session
  stillRun(420000);
  press(BTN_B);
  CHECK(readerBook(A, false)->secondsRead >= 260 && readerBook(A, false)->secondsRead <= 262);
  CHECK(habitToday(HABIT_FOCUS) == focus0 + 4 && readingMinutesToday() == 4);
  std::string ses = fileText("tests/sd/books/sessions.json");
  CHECK(ses.find("\"id\":\"a0b1c2d3e4f5\"") != std::string::npos && ses.find("\"seconds\":26") != std::string::npos);
  CHECK(ses.find("\"start_percent\":0") != std::string::npos && std::count(ses.begin(), ses.end(), '{') == 1);
  stillRun(40000);
  press(BTN_B);
  zoom(-1);                         // closing ends the second session (40 s: kept)
  CHECK(app_top() != scrReader);
  ses = fileText("tests/sd/books/sessions.json");
  CHECK(std::count(ses.begin(), ses.end(), '{') == 2 && ses.front() == '[' && ses.find("\"seconds\":40") != std::string::npos);
  CHECK(readerBook(A, false)->secondsRead >= 300 && readerBook(A, false)->secondsRead <= 304);
  // the Focus Timer says how much was reading
  app_push(scrFocus);
  run(50);
  shot("focus-reading");
  press(BTN_A);

  // a short read: no session, but its seconds carry (20 + 40 + 15 = 75: one more minute)
  CHECK(readerOpen(A));
  stillRun(15000);
  press(BTN_B);
  zoom(-1);
  CHECK(std::count(ses.begin(), ses.end(), '{') == 2 && fileText("tests/sd/books/sessions.json") == ses);
  CHECK(habitToday(HABIT_FOCUS) == focus0 + 5);

  // Focus off: the book's time still counts, Focus doesn't
  readerPrefs.focus = false;
  readerPrefsSave();
  readerPrefsLoad();
  CHECK(!readerPrefs.focus);
  CHECK(readerOpen(A));
  stillRun(90000);
  press(BTN_B);
  zoom(-1);
  CHECK(habitToday(HABIT_FOCUS) == focus0 + 5);
  readerPrefs.focus = true;
  readerPrefsSave();

  // racing to the end with too little time: finished, no coins
  readerBook(A, true)->secondsRead = 0;
  readerPrefsSave();
  CHECK(readerOpen(A));
  run(50);
  for (int i = 0; i < 300 && app_top() == scrReader; i++) press(BTN_B);   // to the end card, then out
  CHECK(walletCoins() == coins0 && !fs::exists("tests/sd/books/rewarded.txt"));
  readerPrefsLoad();
  CHECK(readerBook(A, false)->finished);

  // read properly (time enough): 30 coins, once
  readerBook(A, true)->secondsRead = 300;
  readerPrefsSave();
  CHECK(readerOpen(A));
  run(50);
  press(BTN_B);                     // it opened on the last page: the end card
  run(50);
  shot("reader-end-coins");
  CHECK(walletCoins() == coins0 + READING_REWARD && fileText("tests/sd/books/rewarded.txt") == "a0b1c2d3e4f5\n");
  press(BTN_B);
  CHECK(app_top() != scrReader);
  CHECK(readerOpen(A));
  run(50);
  for (int i = 0; i < 5 && app_top() == scrReader; i++) press(BTN_B);
  CHECK(walletCoins() == coins0 + READING_REWARD);   // not twice
  if (app_top() == scrReader) zoom(-1);
  walletSpend(READING_REWARD, "test");

  // cleaning up
  fs::copy_file("tests/a0b1c2d3e4f5.tbk.keep", "tests/sd/books/lib/a0b1c2d3e4f5.tbk", fs::copy_options::overwrite_existing);
  fs::remove("tests/a0b1c2d3e4f5.tbk.keep");
  for (const char *f : {"state.json", "sessions.json", "rewarded.txt"}) fs::remove(std::string("tests/sd/books/") + f);
  hal_save("bpa0b1c2d3e4f5", "", 0);
  readingReset();
  backHome();
  emu.sdPath = "sdcard";
}

// The nightly books sync and Browse's Refresh catalog (docs/ereader.md §9.1), against a pretend Tama Helper
static void writeText(const std::string &p, const std::string &t) {
  FILE *f = fopen(p.c_str(), "wb");
  fwrite(t.data(), 1, t.size(), f);
  fclose(f);
}
static void testBookSync() {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::remove_all("booksync_card", ec);
  fs::remove_all("tests/srv", ec);
  fs::copy("tests/sd", "booksync_card", fs::copy_options::recursive, ec);
  fs::create_directories("booksync_card/animals");
  writeText("booksync_card/animals/p001.bin", "");   // how the emulator knows a card is in
  emu.sdPath = "booksync_card";
  hal_save("rdprefs", "", 0);
  readerPrefs = ReaderPrefs();
  readerPrefsLoad();
  libSyncTakeNews();
  // the server: catalog v2 (Bramble Hollow gone, New Arrival came), a dictionary
  fs::create_directories("tests/srv/books/thumbs");
  fs::create_directories("tests/srv/books/dict");
  std::string tsv = fileText("tests/sd/books/catalog.tsv"), out;
  for (size_t a = 0, b; a < tsv.size(); a = b + 1) {
    b = tsv.find('\n', a);
    if (b == std::string::npos) b = tsv.size();
    std::string line = tsv.substr(a, b - a);
    if (line.rfind("c0ffee000003", 0) == 0) continue;
    out += line + "\n";
  }
  out += "d00d00000001\tNew Arrival\tSam Wells\t\t\t50000\t320000\t2026-12-20\t\n";
  writeText("tests/srv/books/catalog.tsv", out);
  writeText("tests/srv/books/catalog.json", "{\"schema\": 1, \"version\": 2, \"count\": 14, \"file\": \"catalog.tsv\"}");
  writeText("tests/srv/books/thumbs/d00d00000001.565", std::string(60 * 90 * 2, '\x11'));
  fs::copy_file("tests/sd/books/dict/en.tdx", "tests/srv/books/dict/en.tdx", fs::copy_options::overwrite_existing);
  char dj[200];
  snprintf(dj, sizeof dj, "{\"file\": \"en.tdx\", \"size\": %u, \"crc32\": \"%08x\", \"edition\": \"2025\"}",
           (unsigned)fs::file_size("tests/sd/books/dict/en.tdx"), (unsigned)fileCrc("tests/sd/books/dict/en.tdx"));
  writeText("tests/srv/books/dict/dict.json", dj);
  const char *SRV = "http://10.0.0.2:8484/";
  emu.serveUrl = SRV;
  emu.serveDir = "tests/srv";
  musicSyncSetUrl(SRV);
  netSetWifi("Ber's Wi-Fi", "tama1234");
  std::vector<std::string> calls;
  emu.httpPost = [&](const std::string &url, const std::string &body, std::string &reply) {
    calls.push_back(url.substr(url.rfind('/') + 1) + " " + body);
    reply = "{\"ok\": true, \"finished\": [], \"catalog_version\": 2, \"loans\": []}";
    return 200;
  };
  // a book read, a session to send
  readerBook("a0b1c2d3e4f5", true)->position = 1234;
  snprintf(readerBook("a0b1c2d3e4f5", true)->lastRead, 20, "2026-12-20 21:00:00");
  readerPrefsSave();
  writeText("booksync_card/books/sessions.json", "[\n{\"id\":\"a0b1c2d3e4f5\",\"start\":\"2026-12-20 20:30:00\",\"end\":\"2026-12-20 21:00:00\",\"seconds\":1500}\n]\n");

  LibSyncReport r = libSync(false, nullptr);
  CHECK(r.result == LIB_OK && r.books == 1 && r.sessions == 1);
  CHECK(calls.size() == 2 && calls[0].rfind("progress {\"device\":\"tama\",\"books\":[{\"id\":\"a0b1c2d3e4f5\",\"position\":", 0) == 0);
  CHECK(calls[0].find("\"last_read\":\"2026-12-20 21:00:00\"") != std::string::npos && calls[0].find("\"highlights\":[]") != std::string::npos);
  CHECK(calls[0].find("\"reading_sessions\":[\n{\"id\":\"a0b1c2d3e4f5\",\"start\":\"2026-12-20 20:30:00\"") != std::string::npos);
  CHECK(calls[1] == "status {\"device\":\"tama\",\"have\":[\"a0b1c2d3e4f5\"]}");
  CHECK(!fs::exists("booksync_card/books/sessions.json"));
  CHECK(r.catalogChanged && r.catalogVersion == 2 && r.newBooks == 1 && r.thumbsGot == 1 && r.thumbsGone == 1);
  CHECK(fileText("booksync_card/books/catalog.tsv") == out && fs::exists("booksync_card/books/thumbs/d00d00000001.565"));
  CHECK(!fs::exists("booksync_card/books/thumbs/c0ffee000003.565") && fs::exists("booksync_card/books/thumbs/a0b1c2d3e4f5.565"));
  CHECK(fileText("booksync_card/books/catalog.json").find("\"version\": 2") != std::string::npos);
  CHECK(r.dict == DICT_SAME && fs::exists("booksync_card/books/dict/dict.json"));   // the card's copy is the server's
  fs::remove("booksync_card/books/dict/dict.json");
  writeText("booksync_card/books/dict/en.tdx", "old");   // an older dictionary
  r = libSync(false, nullptr);
  CHECK(r.dict == DICT_WAITING && !fs::exists("booksync_card/books/dict/dict.json"));   // not charging: it waits
  CHECK(emu.wifiJoined.empty());
  // Browse says what came
  backHome();
  myBooksOpen();
  run(30);
  browseOpen();
  run(30);
  shot("browse-newbooks");
  CHECK(browseShown() == 14 && libSyncTakeNews() == 0);
  press(BTN_A);
  press(BTN_A);

  // the next night, charging: the catalog is the same; the dictionary comes
  calls.clear();
  r = libSync(true, nullptr);
  CHECK(r.result == LIB_OK && r.sessions == 0 && !r.catalogChanged && r.newBooks == 0 && r.dict == DICT_GOT);
  CHECK(calls[0].find("\"reading_sessions\":[]") != std::string::npos);
  CHECK(fs::exists("booksync_card/books/dict/dict.json") && fileCrc("booksync_card/books/dict/en.tdx") == fileCrc("tests/sd/books/dict/en.tdx"));
  r = libSync(true, nullptr);
  CHECK(r.dict == DICT_SAME);

  // the library can't be reached: the sessions stay for next time
  writeText("booksync_card/books/sessions.json", "[\n{\"id\":\"a0b1c2d3e4f5\",\"seconds\":60}\n]\n");
  emu.httpPost = nullptr;
  r = libSync(false, nullptr);
  CHECK(r.result == LIB_NO_SERVER && fs::exists("booksync_card/books/sessions.json"));
  emu.httpPost = [&](const std::string &, const std::string &, std::string &reply) { reply = "{\"ok\": true}"; return 200; };

  // Refresh catalog in Browse: a turn back from Search, click
  out += "d00d00000002\tSecond Arrival\tAda Quill\t\t\t30000\t200000\t2026-12-21\t\n";
  writeText("tests/srv/books/catalog.tsv", out);
  writeText("tests/srv/books/catalog.json", "{\"schema\": 1, \"version\": 3, \"file\": \"catalog.tsv\"}");
  myBooksOpen();
  run(30);
  browseOpen();
  run(700);
  CHECK(browseShown() == 14 && browseSelected() == -1);
  turn(-1);
  CHECK(browseSelected() == 14);    // the Refresh row
  shot("browse-refresh");
  app_inject(EV_CLICK); run(30);
  run(100);
  CHECK(browseShown() == 15 && !fs::exists("booksync_card/books/sessions.json"));
  shot("browse-refreshed");
  press(BTN_A);
  press(BTN_A);

  // cleaning up
  emu.httpPost = nullptr;
  emu.serveUrl.clear();
  fs::remove_all("tests/srv", ec);
  fs::remove_all("booksync_card", ec);
  hal_save("rdprefs", "", 0);
  netForget();
  backHome();
  emu.sdPath = "sdcard";
}

// Attic > Settings > Books (docs/ereader.md §11): the reader's settings for every book
static void testBooksSettings() {
  emu.sdPath = "tests/sd";
  hal_save("rdprefs", "", 0);
  std::filesystem::remove("tests/sd/books/state.json");
  readerPrefs = ReaderPrefs();
  readerPrefsLoad();
  openSettings();
  turn(12);                         // "Books"
  press(BTN_PUSH);
  run(400);
  CHECK(!strcmp(app_top()->title, "Books settings"));
  shot("6h-books-settings");
  press(BTN_PUSH); turn(2); press(BTN_PUSH);   // Max books: 3 -> 5
  CHECK(readerMaxBooks == 5);
  turn(1); press(BTN_PUSH); turn(1); press(BTN_PUSH);   // Font: Atkinson
  CHECK(!strcmp(readerPrefs.face, "atkinson"));
  turn(1); press(BTN_PUSH); turn(1); press(BTN_PUSH);   // Size: up one
  CHECK(readerPrefs.size > 18 || !readerHasSize("atkinson", readerPrefs.size + 1));
  turn(1); press(BTN_PUSH); turn(2); press(BTN_PUSH);   // Colours: Night
  CHECK(readerPrefs.theme == THEME_NIGHT);
  turn(1); press(BTN_PUSH);         // Ruler: sentences
  turn(1); press(BTN_PUSH);         // Wide pictures: as they are
  turn(1); press(BTN_PUSH);         // Counts as Focus: off
  CHECK(readerPrefs.ruler == RULER_SENTENCES && !readerPrefs.sideways && !readerPrefs.focus);
  shot("6i-books-settings-changed");
  press(BTN_A);
  // kept in state.json
  readerPrefs = ReaderPrefs();
  readerMaxBooks = 3;
  readerPrefsLoad();
  CHECK(readerMaxBooks == 5 && !strcmp(readerPrefs.face, "atkinson") && readerPrefs.theme == THEME_NIGHT);
  CHECK(readerPrefs.ruler == RULER_SENTENCES && !readerPrefs.sideways && !readerPrefs.focus);
  std::filesystem::remove("tests/sd/books/state.json");
  hal_save("rdprefs", "", 0);
  readerPrefs = ReaderPrefs();
  readerMaxBooks = 3;
  backHome();
  emu.sdPath = "sdcard";
}

// In the reader the screen stays on 3 minutes, whatever the Screen off setting (unless it's "never")
static void testReaderTimeout() {
  emu.sdPath = "tests/sd";
  uint8_t keep = settings.sleepIdx;
  settings.sleepIdx = 1;            // 30 s
  backHome();
  CHECK(readerOpen("a0b1c2d3e4f5"));
  run(50);
  stillRun(90000);
  CHECK(!app_asleep() && app_top() == scrReader);
  stillRun(95000);
  CHECK(app_asleep());
  press(BTN_PUSH);                  // wakes the screen
  run(300);
  backHome();
  stillRun(35000);                  // elsewhere, the setting's 30 s
  CHECK(app_asleep());
  press(BTN_PUSH);
  run(300);
  settings.sleepIdx = SLEEP_COUNT - 1;   // never: the reader doesn't change that
  CHECK(readerOpen("a0b1c2d3e4f5"));
  stillRun(200000);
  CHECK(!app_asleep());
  zoom(-1);
  settings.sleepIdx = keep;
  hal_save("bpa0b1c2d3e4f5", "", 0);
  std::filesystem::remove("tests/sd/books/state.json");
  std::filesystem::remove("tests/sd/books/sessions.json");
  readingReset();
  backHome();
  emu.sdPath = "sdcard";
}

// The e-reader's fonts (docs/ereader.md §5): tests/sd/books/fonts holds tools/fontgen's 18 px sets
// (and Atkinson Regular at 14 px).
static void testFonts() {
  emu.sdPath = "tests/sd";
  Tfn f;
  CHECK(!f.load("/books/fonts/none-r-18.tfn") && !f.ok());
  CHECK(f.load("/books/fonts/literata-r-18.tfn") && f.px == 18 && f.style == TFN_R);
  CHECK(f.ascent > 12 && f.descent > 2 && f.line == f.ascent + f.descent);
  TfnGlyph g;
  CHECK(f.glyph('A', g) && g.cp == 'A' && g.w > 5 && g.h > 8 && g.y < 0 && g.bits);
  CHECK(f.glyph(' ', g) && g.cp == ' ' && g.adv16 > 0 && !g.bits);
  CHECK(f.glyph(0xA0, g) && g.cp == ' ');                         // a no-break space draws as a space
  CHECK(f.glyph(0x2014, g) && g.cp == 0x2014);                    // the em dash
  CHECK(f.glyph(0x2010, g) && g.cp == 0x2010);                    // a hyphen it lacks: a stand-in
  CHECK(f.glyph(0x4E2D, g) && g.cp == '?');                       // not in the set: ?
  CHECK(f.kern16('A', 'V') < 0 && f.kern16('A', 0x4E2D) == 0);
  CHECK(f.width16("AV", 2) < f.width16("A", 1) + f.width16("V", 1));
  // UTF-8: two, three bytes, and a broken one
  const char *u = "\xC3\xA9\xE2\x80\x9C\xC3x", *p = u, *end = u + strlen(u);
  CHECK(utf8Next(p, end) == 0xE9 && utf8Next(p, end) == 0x201C && utf8Next(p, end) == '?');
  CHECK(rgb565Mix(0x0000, 0xFFFF, 0) == 0x0000 && rgb565Mix(0x0000, 0xFFFF, 15) == 0xFFFF);
  // a set: four styles; bold is wider than regular
  TfnSet set;
  CHECK(set.load("atkinson", 18) && set.f[TFN_BI].ok() && set.style(TFN_B).style == TFN_B);
  CHECK(set.style(TFN_B).width16("Hello", 5) > set.style(TFN_R).width16("Hello", 5));
  CHECK(!set.load("atkinson", 99) && !set.ok());
  CHECK(set.load("literata", 18));
  // drawing: ink where the text is, paper elsewhere
  Canvas &c = hal_canvas();
  c.fillScreen(READER_THEMES[THEME_DAY].bg);
  int end16 = tfnDraw(c, set.style(TFN_R), 10 * 16, 40, "Hello", 5, READER_THEMES[THEME_DAY].text);
  CHECK(end16 > 40 * 16 && end16 < 80 * 16);
  int ink = 0;
  uint16_t *fb = c.getFramebuffer();
  for (int y = 20; y < 46; y++) for (int x = 8; x < 80; x++) if (fb[y * SCREEN_W + x] != READER_THEMES[THEME_DAY].bg) ink++;
  CHECK(ink > 60);
  CHECK(fb[100 * SCREEN_W + 120] == READER_THEMES[THEME_DAY].bg);
  // the font test screen: each theme, then the sizes and the second face
  backHome();
  app_push(scrFontTest);
  run(50);
  CHECK(app_top() == scrFontTest);
  shot("reader-fonts-literata-day");
  for (int t = 1; t < THEME_PRESETS; t++) {
    press(BTN_B);
    char n[64];
    snprintf(n, sizeof n, "reader-fonts-literata-%d", t);
    shot(n);
  }
  CHECK(hal_canvas().getFramebuffer()[5 * SCREEN_W + 5] == READER_THEMES[THEME_LOW].bg);
  press(BTN_B);   // back to Day
  turn(1);
  shot("reader-fonts-chars");
  turn(-1);
  app_inject(EV_LONG_CLICK); run(50);   // Atkinson
  shot("reader-fonts-atkinson-18");
  app_inject(EV_CLICK); run(50);        // its next size round: 14 px
  shot("reader-fonts-atkinson-14");
  press(BTN_A);
  CHECK(app_top() != scrFontTest);
  emu.sdPath = "sdcard";
}

static void testBgm() {
  std::error_code ec;
  std::filesystem::create_directories("bgm_card/bgm", ec);
  writeBgm("bgm_card/bgm/home.bgm", 330, 2000, 20000);    // under a second: it loops a lot
  writeBgm("bgm_card/bgm/attic.bgm", 523, 0, 30000);
  emu.sdPath = "bgm_card";
  soundMusicRetry();
  settings.music = 10;
  backHome();
  run(500);
  CHECK(!strcmp(soundMusicNow(), "home") && emu.audioOn);
  emu.audioPeak = 0;
  run(3000);                                // round the loop three times, without a gap
  CHECK(!strcmp(soundMusicNow(), "home") && emu.audioPeak > 1500);
  std::vector<int16_t> a(4410 * 2);
  run(100);
  emuAudioPull(a.data(), 4410);
  int quiet = 0;
  for (int i = 0; i < 4410; i++) if (a[2 * i] == 0) quiet++;
  CHECK(quiet < 100);
  // the Attic: the home loop fades, then the Attic's plays
  openScreen(scrSettings);
  run(800);
  CHECK(!strcmp(soundMusicNow(), "attic"));
  // the music level: louder and quieter, off is none
  settings.music = 2;
  run(50);
  emu.audioPeak = 0;
  run(500);
  int soft = emu.audioPeak;
  settings.music = 10;
  run(50);
  emu.audioPeak = 0;
  run(500);
  CHECK(soft * 3 < emu.audioPeak);
  settings.music = 0;
  run(800);
  CHECK(!soundMusicNow()[0]);
  settings.music = 10;
  run(800);
  CHECK(!strcmp(soundMusicNow(), "attic"));
  // a screen with no loop on the card is quiet; asleep is quiet; back home picks up where it was
  backHome();
  run(800);
  CHECK(!strcmp(soundMusicNow(), "home"));
  app_sleep_now();
  run(800);
  CHECK(!soundMusicNow()[0]);
  press(BTN_PUSH);
  run(800);
  CHECK(!strcmp(soundMusicNow(), "home"));
  run(4000);
  CHECK(emu.audioOn);                       // the output stays on for the music
  settings.music = 0;
  run(5000);
  CHECK(!soundMusicNow()[0] && !emu.audioOn);   // and goes off a little after it stops
  emu.sdPath = "";
}

// Decision 144: the jukebox's lists and the rooms' pictures are given back when something needs a big
// buffer, never from under the jukebox or the song playing, and are read again when next wanted.
// The Living Room's lamps glow, and everything in it can be moved, sized and tilted (decision 145)
static int roomBright(int x, int y) {   // a room pixel as it is on the canvas (the room drawn from row 0)
  uint16_t c = hal_canvas().getFramebuffer()[y * SCREEN_W + x];
  return ((c >> 11) << 3) + (((c >> 5) & 63) << 2) + ((c & 31) << 3);
}
static void testRoomFit() {
  Canvas &g = hal_canvas();
  itemsReset();
  walletEarn(9000, "test");
  // each lamp lights the wall or floor beside it at dusk and night, not by day
  static const struct { int id; DecorSpot spot; int x, y; } LAMP[] = {
    {68, SPOT_LAMP, 60, 150}, {134, SPOT_FLOOR_R, 196, 226}, {137, SPOT_FLOOR_L, 52, 246}, {134, SPOT_FLOOR_L, 52, 226}};
  for (auto &l : LAMP) {
    itemBuy(l.id);
    for (int k = 0; k < LIGHT_COUNT; k++) {
      CHECK(itemPlace(l.spot, 0));
      roomDraw(g, 0, (Light)k, RK_LIVING);
      int off = roomBright(l.x, l.y);
      CHECK(itemPlace(l.spot, l.id));
      roomDraw(g, 0, (Light)k, RK_LIVING);
      int on = roomBright(l.x, l.y);
      CHECK(k == LIGHT_DAY ? on == off : on > off + (k == LIGHT_NIGHT ? 40 : 10));
    }
    itemPlace(l.spot, 0);
  }
  // the light goes with its lamp
  itemPlace(SPOT_FLOOR_L, 134);
  roomDraw(g, 0, LIGHT_NIGHT, RK_LIVING);
  int before = roomBright(150, 226);
  itemSetRoomFit(SPOT_FLOOR_L, FIT_X, 50);
  roomDraw(g, 0, LIGHT_NIGHT, RK_LIVING);
  CHECK(roomBright(150, 226) > before + 40);
  itemPlace(SPOT_FLOOR_L, 0);
  // every kind of thing: size, tilt and place, seen in the box it fills
  static const struct { int id; DecorSpot spot; } ALL[] = {{66, SPOT_SOFA}, {67, SPOT_TV}, {68, SPOT_LAMP}, {69, SPOT_PLANT},
    {40, SPOT_WALL}, {48, SPOT_WALL_R}, {142, SPOT_FLOOR_L}, {44, SPOT_FLOOR_R}, {51, SPOT_RUG}};
  for (auto &a : ALL) {
    itemBuy(a.id);
    CHECK(itemPlace(a.spot, a.id));
    Rect16 r, q;
    CHECK(roomSpotBox(a.spot, r) && !itemRoomFit(a.spot, FIT_SIZE));
    itemSetRoomFit(a.spot, FIT_SIZE, 5);
    CHECK(roomSpotBox(a.spot, q) && abs(q.w - r.w * 3 / 2) <= 2 && abs(q.h - r.h * 3 / 2) <= 2);
    bool stands = a.spot != SPOT_WALL && a.spot != SPOT_WALL_R && a.spot != SPOT_RUG;
    if (stands) CHECK(abs(q.y + q.h - r.y - r.h) <= 1);      // it grows up from the floor
    itemSetRoomFit(a.spot, FIT_SIZE, 99);
    CHECK(itemRoomFit(a.spot, FIT_SIZE) == itemFitLimit(FIT_SIZE));
    itemSetRoomFit(a.spot, FIT_SIZE, 0);
    itemSetRoomFit(a.spot, FIT_ROT, 18);                       // on its side
    CHECK(roomSpotBox(a.spot, q) && abs(q.w - r.h) <= 2 && abs(q.h - r.w) <= 2);
    itemSetRoomFit(a.spot, FIT_ROT, 0);
    for (int d = -1; d <= 1; d += 2) {                          // never lost off the edge
      itemSetRoomFit(a.spot, FIT_X, 120 * d); itemSetRoomFit(a.spot, FIT_Y, 120 * d);
      CHECK(roomSpotBox(a.spot, q) && q.x + q.w > 8 && q.x < SCREEN_W - 8 && q.y + q.h > 8 && q.y < roomHeight() - 8);
      roomDraw(g, 0, LIGHT_DAY, RK_LIVING);
    }
    itemRoomFitReset(a.spot);
    CHECK(roomSpotBox(a.spot, q) && !memcmp(&q, &r, sizeof q));
  }
  // adjusting redraws only the rows that changed: the same picture as composing it all afresh
  itemPlace(SPOT_FLOOR_L, 134);
  std::vector<uint16_t> quick(SCREEN_W * roomHeight());
  for (int k = 0; k < LIGHT_COUNT; k++)
    for (int n = 0; n < 24; n++) {
      DecorSpot s = (DecorSpot)(n % SPOT_COUNT);
      itemSetRoomFit(s, (FitAxis)(n % 4), n * 7 % 23 - 11);
      if (n % 3 == 1) continue;   // two changes at once
      roomDraw(g, 0, (Light)k, RK_LIVING);
      memcpy(quick.data(), g.getFramebuffer(), quick.size() * 2);
      roomsRest();
      roomDraw(g, 0, (Light)k, RK_LIVING);
      CHECK(!memcmp(quick.data(), g.getFramebuffer(), quick.size() * 2));
      if (n == 12) housePrepare((Light)((k + 1) % LIGHT_COUNT));   // part-way into another light
    }
  for (int s = 0; s < SPOT_COUNT; s++) itemRoomFitReset((DecorSpot)s);
  itemPlace(SPOT_FLOOR_L, 142);
  // kept for each thing: over a restart, put away and back; a new spot keeps the size, not the place
  itemSetRoomFit(SPOT_FLOOR_L, FIT_SIZE, 2);
  itemSetRoomFit(SPOT_FLOOR_L, FIT_X, 7);
  itemsBegin();
  CHECK(itemRoomFit(SPOT_FLOOR_L, FIT_SIZE) == 2 && itemRoomFit(SPOT_FLOOR_L, FIT_X) == 7);
  itemPlace(SPOT_FLOOR_L, 0);
  CHECK(!itemRoomFit(SPOT_FLOOR_L, FIT_SIZE));
  itemPlace(SPOT_FLOOR_L, 142);
  CHECK(itemRoomFit(SPOT_FLOOR_L, FIT_SIZE) == 2 && itemRoomFit(SPOT_FLOOR_L, FIT_X) == 7);
  itemPlace(SPOT_FLOOR_R, 142);
  CHECK(itemRoomFit(SPOT_FLOOR_R, FIT_SIZE) == 2 && !itemRoomFit(SPOT_FLOOR_R, FIT_X));
  // by hand, from Decorate
  itemsReset();
  walletEarn(3000, "test");
  itemBuy(134); itemPlace(SPOT_FLOOR_L, 134);
  itemBuy(137); itemPlace(SPOT_FLOOR_R, 137);
  itemBuy(68); itemPlace(SPOT_LAMP, 68);
  itemBuy(66); itemPlace(SPOT_SOFA, 66);
  itemBuy(48); itemPlace(SPOT_WALL_R, 48);
  app_home(); run(300);
  app_push(scrDecorate); run(100);
  press(BTN_B);
  CHECK(app_top() == scrDecorate);                             // nothing on the wall's middle to adjust
  turn(4); run(100); shot("26m-decorate-sofa");
  press(BTN_B);
  CHECK(app_top() == scrRoomFit);
  turn(-10); press(BTN_PUSH); turn(3); press(BTN_PUSH); turn(3); press(BTN_PUSH); turn(1);
  CHECK(itemRoomFit(SPOT_SOFA, FIT_X) == -10 && itemRoomFit(SPOT_SOFA, FIT_Y) == -3);
  CHECK(itemRoomFit(SPOT_SOFA, FIT_SIZE) == 3 && itemRoomFit(SPOT_SOFA, FIT_ROT) == 1);
  run(100); shot("26m2-adjust-sofa");
  longPress();
  CHECK(!itemRoomFit(SPOT_SOFA, FIT_X) && !itemRoomFit(SPOT_SOFA, FIT_SIZE) && !itemRoomFit(SPOT_SOFA, FIT_ROT));
  press(BTN_B);                                                // the next thing: the plant corner is empty
  press(BTN_PUSH); press(BTN_PUSH); turn(4);
  CHECK(itemRoomFit(SPOT_FLOOR_L, FIT_SIZE) == 4);
  press(BTN_B); press(BTN_B);                                  // the Lava Lamp, then round to the wall
  run(100); shot("26m3-adjust-wall");
  press(BTN_A);
  CHECK(app_top() == scrDecorate);
  press(BTN_A);
  static const char *const NAME[LIGHT_COUNT] = {"26n-lamps-day", "26n2-lamps-dusk", "26n3-lamps-night"};
  if (!shots.empty())
    for (int k = 0; k < LIGHT_COUNT; k++) { roomDrawFull(g, (Light)k, RK_LIVING); shot(NAME[k]); }
  itemsReset();
  app_home(); run(300);
}

// The Bestiary's parade: loading part of a creature a little at a time gives the same pictures as loading it
// whole, and a long parade keeps everyone moving.
static void testParade() {
  emu.sdPath = "sdcard";
  for (int d : {1, 2, 41, 100, 171, 385})
    for (int st = 0; st < 3; st++) {
      Sprite a, b;
      SpriteLoader ld;
      bool have = a.load((int16_t)d, (uint8_t)st);
      CHECK(ld.begin((int16_t)d, (uint8_t)st, 1u << ACT_IDLE | 1u << ACT_WALKR) == have);
      if (!have) continue;
      int r, n = 0;
      while (!(r = ld.step(b))) { CHECK(!b.loaded); n++; }
      CHECK(r == 1 && n > 10 && b.loaded && b.dex == d && b.stage == st && !ld.busy());
      CHECK(!b.has(ACT_SLEEP));
      for (int act : {ACT_IDLE, ACT_WALKR}) {
        const SpriteAct &p = a.acts[act], &q = b.acts[act];
        CHECK(p.w == q.w && p.h == q.h && p.frames == q.frames && p.base == q.base && !memcmp(p.ms, q.ms, p.frames * 2));
        CHECK(!p.frames || !memcmp(p.data, q.data, (size_t)p.w * p.h * p.frames));
      }
      a.unload(); b.unload();
    }
  Sprite x;
  SpriteLoader half;                                           // left half-way: nothing kept
  if (half.begin(1, 2, 1u << ACT_IDLE)) { half.step(x); half.stop(); CHECK(!half.busy() && !x.loaded); }
  CHECK(!half.begin(998, 2, 1u << ACT_IDLE));
  // fourteen pets moved out, one being raised
  bestiaryClearAll();
  static const char *const NAMES[] = {"Mochi", "Biscuit", "Pip", "Luna", "WWWWWWWW", "Bo", "Ziggy"};
  for (int i = 0; i < 14; i++) {
    BestiaryPet p = {NAMES[i % 7], 1 + i * 23, petBornDay() - 30 * (14 - i), 30};
    CHECK(bestiaryFile(p) > 0);
  }
  app_home(); run(300);
  app_push(scrBestiary); run(9000);
  shot("27v-long-parade");
  for (int k = 0; k < 40; k++) {
    int was = scrBestiary->tourSel();
    turn(k < 20 ? 1 : -1); run(60);
    CHECK(was < 0 || scrBestiary->tourSel() == (was + (k < 20 ? 1 : 14)) % 15);
  }
  run(2500); shot("27w-long-spotlight");
  // a spun spotlight with no creatures on the card still works
  std::string sd = emu.sdPath;
  app_pop();
  emu.sdPath = "no-such-card";
  app_push(scrBestiary); run(2000); shot("27x-parade-no-card");
  turn(2); run(1500); press(BTN_PUSH);
  CHECK(app_top() != scrBestiary);
  emu.sdPath = sd;
  app_home(); run(300);
  bestiaryClearAll();
}

static void testMakeRoom() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emuClearStore();
  hal_rtc_write(DateTime{2026, 12, 11, 20, 0, 0});
  app_setup();
  onboard();
  run(300);
  emu.sdPath = "tests/sd";
  musicHold(false);   // (an earlier test may have started over with the jukebox open)
  CHECK(musicLoad() && musicOpen(1) == 3);
  CHECK(app_make_room(1 << 20) && musicPlaylistCount() == 4);   // there's room: nothing goes
  emu.bigLargest = 300 * 1024;
  CHECK(!app_make_room(1 << 20) && musicPlaylistCount() == 0 && musicSongCount() == 0 && musicArtistCount() == 0);
  CHECK(!musicRest());                                          // nothing left to give
  CHECK(musicOpen(1) == 0 && musicOpenArtist(0) == 0 && musicSearch("to", nullptr, 0) == 0);
  emu.bigLargest = 8u << 20;
  run(500);                                                     // the rooms are composed again
  CHECK(musicLoad() && musicOpen(1) == 3 && musicArtistCount() == 2 && !strcmp(musicSong(2).title, "Low Tone"));
  // out of memory in the middle of loading a file: it frees the lists and tries again
  emu.lowMemory = true;
  size_t n = 0;
  uint8_t *f = hal_file_load("/music/tracks.tsv", &n, 1 << 20);
  CHECK(f && n > 0 && musicPlaylistCount() == 0);
  hal_file_free(f);
  emu.lowMemory = true;                                         // nothing to free now: it fails, as before
  CHECK(!hal_file_load("/music/tracks.tsv", &n, 1 << 20));
  emu.lowMemory = false;
  // a song playing outside the jukebox keeps playing while the lists go
  CHECK(musicLoad());
  playerStart(1, 0, false);
  CHECK(playerActive() && musicRest() && playerActive() && !strcmp(playerSong()->artist, "Beyonce") && playerLaterCount() == 2);
  playerNext();
  CHECK(playerActive() && !strcmp(playerSong()->artist, "Test Band"));
  playerStop();
  CHECK(musicRest() && !playerActive());
  // the jukebox open: its lists are safe; once left they can go
  app_push(scrNowPlaying);
  run(200);
  CHECK(musicPlaylistCount() == 4 && playerActive() && !musicRest() && musicPlaylistCount() == 4);
  app_home();
  run(200);
  CHECK(!playerActive() && musicRest() && musicPlaylistCount() == 0);
  app_push(scrNowPlaying);                                      // and back: the last song again
  run(200);
  CHECK(musicPlaylistCount() == 4 && playerActive());
  app_home();
  run(200);
}

static void testMusic() {
  char a[64];
  musicAscii(a, sizeof a, "Beyonc\xC3\xA9 \xE2\x80\x9CHalo\xE2\x80\x9D \xE2\x80\x93 Mot\xC3\xB6rhead \xE6\x97\xA5");
  CHECK(!strcmp(a, "Beyonce \"Halo\" - Motorhead ?"));
  musicAscii(a, sizeof a, "Crow king \xF0\x9F\x90\xA6\xE2\x80\x8D\xE2\xAC\x9B  x \xF0\x9F\x91\x91");
  CHECK(!strcmp(a, "Crow king \xF0\x9F\x90\xA6\xE2\x80\x8D\xE2\xAC\x9B x \xF0\x9F\x91\x91"));   // emoji kept (decision 126)
  musicAscii(a, 8, "abcde\xF0\x9F\x91\x91");
  CHECK(!strcmp(a, "abcde"));   // an emoji that doesn't fit is left out whole
  musicAscii(a, 6, "abcdefgh");
  CHECK(!strcmp(a, "abcde"));

  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emuClearStore();
  hal_rtc_write(DateTime{2026, 12, 11, 20, 0, 0});
  CHECK(!musicLoad() && musicPlaylistCount() == 0);   // no card
  emu.sdPath = "tests/sd";
  CHECK(musicLoad() && musicPlaylistCount() == 4);    // the empty one is left out; "All songs" is added
  CHECK(!strcmp(musicPlaylist(0).name, "Tree Sap") && !strcmp(musicPlaylist(1).name, "All songs") &&
        !strcmp(musicPlaylist(2).name, "Cafe Mix") && !strcmp(musicPlaylist(3).name, "Zebra Songs"));
  // All songs: every song in tracks.tsv, by artist then title
  CHECK(musicOpen(1) == 3 && !strcmp(musicSong(0).artist, "Beyonce") && !strcmp(musicSong(1).title, "High Tone \"Live\"") &&
        !strcmp(musicSong(2).title, "Low Tone") && musicSong(2).secs == 3);
  CHECK(musicOpen(0) == 4 && musicSongCount() == 4 && musicOpenIndex() == 0);
  CHECK(!strcmp(musicSong(0).title, "Low Tone") && !strcmp(musicSong(0).artist, "Test Band") && musicSong(0).secs == 3);
  CHECK(!strcmp(musicSong(1).artist, "Beyonce") && !strcmp(musicSong(2).title, "High Tone \"Live\""));
  CHECK(!strcmp(musicSong(3).id, "3dNotYet000000000000dd"));
  static uint16_t art[120 * 120];
  CHECK(musicArt("0aToneA0000000000000aa", art) && art[0] == (uint16_t)(((250 & 0xF8) << 8) | ((120 & 0xFC) << 3) | (170 >> 3)));
  CHECK(musicArt("1bToneB0000000000000bb", art));            // the same album
  CHECK(!musicArt("2cToneC0000000000000cc", art));           // its album has no art
  CHECK(!musicArt("3dNotYet000000000000dd", art) && !musicArt("zzz", art) && !musicArt("0", art));
  // the index (decision 101): artists and albums (two called Tones, told apart by their ids)
  CHECK(musicArtistCount() == 2 && !strcmp(musicArtistName(0), "Beyonce") && musicArtistSongs(1) == 2);
  CHECK(musicAlbumCount() == 2 && !strcmp(musicAlbumName(0), "Tones") && musicAlbumSongs(0) == 2 && musicAlbumSongs(1) == 1);
  CHECK(!strcmp(musicAlbumArtist(1), "Test Band"));
  CHECK(musicOpenArtist(1) == 2 && !strcmp(musicSong(0).title, "High Tone \"Live\"") && !strcmp(musicSongAlbum(0), "Tones"));
  CHECK(musicOpenAlbum(0) == 2 && !strcmp(musicSong(0).title, "Low Tone") && !strcmp(musicSong(1).title, "Middle Tone"));
  CHECK(musicOpenArtist(5) == 0 && musicOpenAlbum(-1) == 0);
  // search: case ignored, anywhere in the name; the songs found become the browsed list
  static MusicHit hits[150];
  CHECK(musicSearch("to", hits, 150) == 5 && hits[0].kind == HIT_ALBUM && hits[1].kind == HIT_ALBUM);
  CHECK(hits[2].kind == HIT_SONG && musicSongCount() == 3 && !strcmp(musicSong(hits[2].idx).title, "Middle Tone"));
  CHECK(musicSearch("BEY", hits, 150) == 1 && hits[0].kind == HIT_ARTIST && hits[0].idx == 0);
  CHECK(musicSearch("cafe", hits, 150) == 1 && hits[0].kind == HIT_LIST && !strcmp(musicPlaylist(hits[0].idx).name, "Cafe Mix"));
  CHECK(musicSearch("zzz", hits, 150) == 0 && musicSearch("", hits, 150) == 0);
  CHECK(musicSearch("o", hits, 2) == 2);   // no more than it has room for

  // playing: the samples come out, about in real time, and it moves on by itself
  app_setup();
  onboard();
  run(300);
  emu.sdPath = "tests/sd";
  musicLoad();
  emu.audioPeak = 0;
  playerStart(0, 0, false);
  CHECK(playerActive() && playerPlaying() && emu.audioOn && playerIndex() == 0 && !strcmp(playerPlaylistName(), "Tree Sap"));
  run(1500);
  uint32_t pos = playerPosMs();
  CHECK(pos > 1350 && pos < 1600);
  CHECK(emu.audioPeak > 2500 && emu.audioPeak < 12001);
  run(2000);                                   // past the 3 s song
  CHECK(playerIndex() == 1 && playerPosMs() < 1000);
  // pause: nothing comes out
  playerToggle();
  CHECK(!playerPlaying() && playerActive());
  uint64_t f = emu.audioFrames;
  run(500);
  CHECK(emu.audioFrames == f);
  playerToggle();
  run(300);
  CHECK(emu.audioFrames > f);
  // next past the song that isn't downloaded yet: round to the first
  playerNext();
  CHECK(playerIndex() == 2);
  playerNext();
  CHECK(playerIndex() == 0);
  playerPrev();                                // at the start: back, past the missing one
  CHECK(playerIndex() == 2);
  run(3500);
  playerPrev();                                // well in: back to its start
  CHECK(playerPosMs() < 100);
  // volume
  playerSetVolume(0);
  emu.audioPeak = 0;
  run(400);
  CHECK(emu.audioPeak == 0 && playerVolume() == 0);
  playerSetVolume(VOLUME_MAX + 5);
  CHECK(playerVolume() == VOLUME_MAX);
  emu.audioPeak = 0;
  run(400);
  CHECK(emu.audioPeak > 11000);
  playerSetVolume(12);
  // the queue (decision 104): Up next plays first, in order, then the list carries on
  playerStart(0, 0, false);                    // Tree Sap: Low Tone, Middle, High, (not on the card)
  musicOpenArtist(0);                          // Beyonce: Middle Tone, added to the end
  CHECK(playerQueueBrowse(0, 1, false) == 1);
  musicOpenAlbum(1);                           // High Tone, to play next
  CHECK(playerQueueBrowse(0, 1, true) == 1 && playerUpCount() == 2 && !strcmp(playerUpSong(0).title, "High Tone \"Live\""));
  CHECK(playerLaterCount() == 3);
  playerNext();
  CHECK(!strcmp(playerSong()->title, "High Tone \"Live\"") && playerUpCount() == 1);
  playerPrev();                                // back from Up next: the list's song before it
  CHECK(!strcmp(playerSong()->title, "Low Tone"));
  playerNext();
  CHECK(!strcmp(playerSong()->title, "Middle Tone") && playerUpCount() == 0 && playerIndex() == 0);
  playerNext();                                // and on with the list
  CHECK(!strcmp(playerSong()->title, "Middle Tone") && playerIndex() == 1);
  // editing it: places count Up next first, then Later
  musicOpen(0);
  CHECK(playerQueueBrowse(0, 2, false) == 2 && playerUpCount() == 2 && playerLaterCount() == 2);
  CHECK(playerQueueMove(0, 1) && !strcmp(playerUpSong(0).title, "Middle Tone"));
  CHECK(!playerQueueMove(1, 1) && !playerQueueMove(0, -1));   // not over into Later, nor off the top
  CHECK(playerQueueMove(2, 1) && !strcmp(playerLaterSong(0).id, "3dNotYet000000000000dd"));
  playerQueueRemove(3);
  CHECK(playerLaterCount() == 1 && !strcmp(playerLaterSong(0).id, "3dNotYet000000000000dd"));
  playerQueueJump(1);                          // Low Tone, from Up next, now
  CHECK(!strcmp(playerSong()->title, "Low Tone") && playerUpCount() == 1);
  playerQueueRemove(0);
  CHECK(playerUpCount() == 0);
  // repeat one: the same song again; off: it stops after the last; all: round again
  playerSetRepeat(REPEAT_ONE);
  run(3500);
  CHECK(!strcmp(playerSong()->title, "Low Tone") && playerPosMs() < 1000);
  playerSetRepeat(REPEAT_OFF);
  musicOpenAlbum(1);
  playerStartBrowse(0, false);
  run(2600);
  CHECK(!playerActive());
  playerSetRepeat(REPEAT_ALL);
  playerStartBrowse(0, false);
  run(2600);
  CHECK(playerActive() && playerRepeat() == REPEAT_ALL);
  // shuffle on and off part way: the songs still to come, mixed or back in order
  musicOpen(1);
  playerStartBrowse(0, false);
  playerSetShuffle(true);
  CHECK(playerShuffle() && playerLaterCount() == 2);
  playerSetShuffle(false);
  CHECK(!playerShuffle() && !strcmp(playerLaterSong(0).id, musicSong(1).id) && !strcmp(playerLaterSong(1).id, musicSong(2).id));
  // shuffle: every song once before any comes round again
  playerStart(3, -1, true);
  CHECK(playerShuffle() && playerCount() == 3);
  bool seen[3] = {false, false, false};
  for (int i = 0; i < 3; i++) {
    const Song *s = playerSong();
    for (int k = 0; k < 3; k++) if (!strcmp(s->id, musicSong(k).id)) seen[k] = true;
    playerNext();
  }
  CHECK(seen[0] && seen[1] && seen[2]);
  // a playlist starting with a missing song starts on the next
  playerStart(2, 0, false);
  CHECK(!strcmp(playerSong()->title, "Middle Tone"));
  playerStop();
  CHECK(!playerActive() && !emu.audioOn);

  // the screens: Library > Music > a playlist > Now playing
  { uint8_t none = 0; hal_save("mresume", &none, 1); }   // the first time in: nothing to pick up again
  backHome();
  openScreen(scrLibrary);
  run(800);
  turn(-1);
  run(300);
  shot("29a-library-music");
  press(BTN_PUSH);
  run(800);
  CHECK(app_top() == scrMusic);
  shot("29b-picker");              // nothing playing: the cards (Playlists, Artists, Albums, All songs, Search, Exit)
  press(BTN_PUSH);                 // Playlists
  run(500);
  shot("29c-playlists");
  press(BTN_PUSH);                 // Tree Sap
  run(500);
  turn(3);                         // Play all, Shuffle, Low Tone, Middle Tone
  run(500);
  shot("29c2-songs");
  press(BTN_PUSH);                 // Middle Tone: plays, and the camera goes up to the record
  for (int f = 0; f < 8; f++) { run(70); char fn[32]; snprintf(fn, sizeof fn, "mock-up-%02d", f); shot(fn); }
  run(600);
  CHECK(app_top() == scrMusic && playerPlaying() && !strcmp(playerSong()->title, "Middle Tone"));
  shot("29d-record");
  press(BTN_PUSH);                 // click: pause
  run(300);
  CHECK(!playerPlaying());
  shot("29e-paused");
  press(BTN_PUSH);
  turn(2);                         // turn: volume
  run(200);
  CHECK(playerVolume() == 14);
  shot("29f-volume");
  press(BTN_PUSH);                 // (paused: the test's songs are only 2-3 seconds long)
  holdB();                         // hold B: the next song
  CHECK(!strcmp(playerSong()->title, "High Tone \"Live\""));
  for (int f = 0; f < 10; f++) { run(110); char fn[32]; snprintf(fn, sizeof fn, "mock-slide-%02d", f); shot(fn); }   // MOCK: GIF frames
  run(150);
  shot("29g-no-art");
  holdA();                         // hold A: back a song (it's not 3 seconds in), and still on the record
  run(300);
  press(BTN_PUSH);
  CHECK(!strcmp(playerSong()->title, "Middle Tone") && app_top() == scrMusic);
  run(1000);
  longPress();                     // hold: down to the cards, where we left them
  run(800);
  shot("29h-picker-playing");
  CHECK(playerPlaying());
  press(BTN_A);                    // A: back a level (the playlists), then the top
  run(300);
  press(BTN_A);
  run(400);
  // Artists (stage 2): Test Band's songs show their album
  turn(1);
  run(200);
  press(BTN_PUSH);
  run(400);
  shot("29n-artists");
  aTurn(1);                        // hold A + turn: on to the next letter (B to T), and letting go of A isn't "back"
  run(100);
  shot("29o-letter");
  press(BTN_PUSH);                 // Test Band
  run(400);
  shot("29p-artist-songs");
  press(BTN_A);
  run(300);
  press(BTN_A);
  run(300);
  CHECK(app_top() == scrMusic && playerPlaying());
  turn(1);                         // Albums
  run(200);
  press(BTN_PUSH);
  run(400);
  shot("29q-albums");
  press(BTN_A);
  run(300);
  // Search: spell T, O on the wheel (it starts on A); the results fill in as it's spelt
  turn(2);
  run(200);
  press(BTN_PUSH);
  run(400);
  turnBy(19);
  run(100);
  press(BTN_PUSH);
  run(200);
  turnBy(-5);
  run(100);
  press(BTN_PUSH);
  run(400);
  shot("29r-search-typing");
  press(BTN_B);                    // B: over to the results
  run(300);
  shot("29s-search-results");
  turn(4);                         // two albums, then the songs: the last is Low Tone
  run(200);
  press(BTN_PUSH);                 // music's on: a pop-up asks how
  run(200);
  shot("29w-popup");
  press(BTN_PUSH);                 // Play now: the songs found, from it; up to the record
  run(900);
  CHECK(!strcmp(playerSong()->title, "Low Tone") && !strcmp(playerPlaylistName(), "Search"));
  press(BTN_PUSH);                 // paused, so the test's 3-second songs don't run the queue down
  run(200);
  CHECK(!playerPlaying());
  longPress();
  run(800);
  turn(-2);                        // Middle Tone: B for its choices, then Add to the queue
  run(200);
  press(BTN_B);
  run(200);
  turn(2);
  run(100);
  press(BTN_PUSH);
  run(200);
  shot("29y-added");
  CHECK(playerUpCount() == 1 && !strcmp(playerUpSong(0).title, "Middle Tone"));
  longPress();                     // up to the record; B: shuffle, repeat, the queue, go to...
  run(800);
  press(BTN_B);
  run(200);
  shot("29x-record-menu");
  turn(1);
  turn(-1);
  press(BTN_PUSH);                 // Shuffle on, and on to Repeat: all, to one song
  turn(1);
  press(BTN_PUSH);
  run(200);
  CHECK(playerRepeat() == REPEAT_ONE && playerShuffle());
  press(BTN_A);                    // close it to see them on the record
  run(200);
  shot("29x2-shuffle-repeat");
  press(BTN_B);
  run(200);
  press(BTN_PUSH);                 // shuffle off again
  turn(1);
  press(BTN_PUSH);
  press(BTN_PUSH);                 // off, then all again
  CHECK(playerRepeat() == REPEAT_ALL);
  turn(1);
  press(BTN_PUSH);                 // The queue: down to it
  run(900);
  shot("29z-queue");
  turn(1);                         // Middle Tone, up next: play it now
  press(BTN_PUSH);
  run(200);
  press(BTN_PUSH);
  run(900);
  CHECK(!strcmp(playerSong()->title, "Middle Tone") && playerUpCount() == 0);
  press(BTN_B);                    // the menu: Go to the artist (Beyonce), down in the cards
  run(200);
  turn(3);
  press(BTN_PUSH);
  run(900);
  shot("29za-go-artist");
  press(BTN_A);                    // A: the Artists list, at Beyonce, then the top
  run(300);
  shot("29zb-back-to-artists");
  press(BTN_A);
  run(300);
  turn(4);                         // Artists, to Queue
  run(300);
  turn(1);                         // Exit: the music stops (decision 102)
  run(300);
  press(BTN_PUSH);
  run(500);
  CHECK(app_top() == scrLibrary && !playerActive() && !emu.audioOn);
  // the screen going off doesn't stop it, and waking comes back to the jukebox, still playing
  press(BTN_PUSH);                 // Music: the last song again, on the record (decision 112)
  run(800);
  CHECK(app_top() == scrMusic);
  CHECK(playerPlaying() && !strcmp(playerSong()->title, "Middle Tone"));
  longPress();                     // to the cards, then Playlists > Tree Sap > Play all
  run(800);
  press(BTN_PUSH);
  run(400);
  press(BTN_PUSH);
  run(400);
  press(BTN_PUSH);
  run(800);
  CHECK(playerPlaying() && !strcmp(playerSong()->title, "Low Tone"));
  f = emu.audioFrames;
  app_sleep_now();
  run(2000);
  CHECK(emu.audioFrames > f + 44100 && playerPlaying());
  press(BTN_A); press(BTN_B); turn(3); run(400);   // music in a pocket: knocks do nothing
  CHECK(app_asleep() && playerPlaying());
  press(BTN_PUSH);                 // wakes it (the click does nothing else)
  run(400);
  CHECK(!app_asleep() && app_top() == scrMusic && playerPlaying());
  app_home();                      // leaving, any way at all, stops it
  run(400);
  CHECK(app_top() == scrHome && !playerActive());
  // Jukebox everywhere (decision 114): Settings > Jukebox plays; then the song carries on out of it,
  // over the rooms' music, with the sounds on top; turning it off stops it
  openScreen(scrSettings);
  turn(5);
  press(BTN_PUSH);
  turn(1);
  press(BTN_PUSH);
  CHECK(settings.jukeAll == 1);
  shot("31b-jukebox-everywhere");
  backHome();
  openScreen(scrLibrary);
  run(400);
  turn(-1);
  run(300);
  press(BTN_PUSH);                 // Music: the last song again
  run(800);
  CHECK(app_top() == scrMusic && playerPlaying());
  app_home();
  run(400);
  CHECK(app_top() == scrHome && playerPlaying() && !soundMusicNow()[0]);
  emu.audioPeak = 0;
  int quietPeak = 0;
  {
    std::vector<int16_t> a(4410 * 2);
    settings.sound = 10;
    soundPlay(SFX_NEED_MET);       // the sounds play over the song
    int got = emuAudioPull(a.data(), 4410);
    CHECK(got > 0);
    for (int i = 0; i < got * 2; i++) quietPeak = a[i] > quietPeak ? a[i] : quietPeak;
    settings.sound = 5;
  }
  CHECK(quietPeak > 3000);
  openScreen(scrSettings);
  turn(5);
  press(BTN_PUSH);
  turn(1);
  press(BTN_PUSH);
  CHECK(settings.jukeAll == 0 && !playerActive());
  backHome();
  app_push(scrMusicSync);          // Settings > Wi-Fi > Music sync (spec 20.4): off, never run
  run(400);
  shot("31a-music-sync");
  app_pop();
  run(200);
  // Ber's real music, if a copy is in the emulator's own card (sdcard/music, never committed):
  // every playlist reads, and the first song of Tree Sap plays with its art
  emu.sdPath = "sdcard";
  if (musicLoad()) {
    int songs = 0, lists = musicPlaylistCount(), short_ = 0;
    for (int i = 0; i < lists; i++) {
      int n = musicOpen(i);
      songs += n;
      if (n != musicPlaylist(i).count) short_++;
    }
    printf("  real card: %d playlists, %d songs listed, %d with a different count\n", lists, songs, short_);
    CHECK(lists > 1 && songs > 1 && short_ == 0);
    CHECK(!strcmp(musicPlaylist(0).name, "Tree Sap"));
    if (!strcmp(musicPlaylist(1).name, "All songs")) {
      uint32_t t0 = clock();
      int n = musicOpen(1);
      printf("  real card: All songs has %d, read in %ld ms on the PC\n", n, (long)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
      CHECK(n > 1000);
    }
    musicOpen(0);
    CHECK(musicArt(musicSong(0).id, art));
    emu.audioPeak = 0;
    playerStart(0, 0, false);
    run(3000);
    printf("  real song: %s - %s, %u ms in, peak %d\n", playerSong()->artist, playerSong()->title,
           (unsigned)playerPosMs(), emu.audioPeak);
    CHECK(playerPosMs() > 2800 && emu.audioPeak > 1000);
    openScreen(scrLibrary);
    run(400);
    app_push(scrNowPlaying);         // it's playing: the jukebox opens on the record
    run(1200);
    shot("29k-real-song");
  for (int f = 0; f < 14; f++) { run(85); char fn[32]; snprintf(fn, sizeof fn, "mock-np-%02d", f); shot(fn); }   // MOCK: frames for a GIF
    longPress();
    run(800);
    press(BTN_PUSH);   // Playlists
    run(600);
    shot("29l-real-playlists");
    turn(9);
    run(600);
    press(BTN_PUSH);
    run(600);
    turn(5);
    run(600);
    shot("29m-real-songs");
    printf("  real card: %d artists, %d albums\n", musicArtistCount(), musicAlbumCount());
    CHECK(musicArtistCount() > 10 && musicAlbumCount() > 10);
    press(BTN_A);                    // the playlists, the top, then Artists
    run(300);
    press(BTN_A);
    run(300);
    turn(1);
    run(200);
    press(BTN_PUSH);
    run(400);
    aTurn(3);                        // three letters on
    run(100);
    shot("29t-real-artists");
    press(BTN_A);
    run(300);
    turn(3);                         // Search: spell L, O, V, E
    run(200);
    press(BTN_PUSH);
    run(300);
    const int steps[4] = {11, 3, 7, -17};
    for (int k = 0; k < 4; k++) {
      turnBy(steps[k]);
      run(60);
      uint32_t t0 = clock();
      press(BTN_PUSH);
      printf("  real search, letter %d: %ld ms on the PC\n", k + 1, (long)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
    }
    run(300);
    shot("29u-real-search");
    press(BTN_B);
    run(300);
    turn(3);
    run(300);
    shot("29v-real-results");
    app_home();
    run(400);
  }
  // no music on the card
  emu.sdPath = "";
  openScreen(scrLibrary);
  run(800);
  turn(-1);
  press(BTN_PUSH);
  run(500);
  shot("29j-music-none");
  backHome();
}


// The Library is the painted music den: its bubbles, and its light by the hour (the neon stays lit).
static void testLibraryDen() {
  std::string saved = emu.sdPath;
  emu.sdPath = "sdcard";   // the real sprites, if they are there
  DateTime now;
  hal_rtc_read(now);
  int32_t day = dayNumber(now.y, now.mo, now.d);
  const int hours[3] = {12, 19, 21};
  const char *names[3] = {"30a-library-day", "30b-library-dusk", "30c-library-night"};
  for (int k = 0; k < 3; k++) {
    hal_rtc_write(dtFromDay(day, hours[k], 0));
    run(1100);
    openScreen(scrLibrary);
    run(900);
    CHECK(app_top() == scrLibrary);
    shot(names[k]);
    backHome();
  }
  openScreen(scrLibrary);
  run(900);
  turn(-1);
  run(400);
  shot("30d-library-music");
  backHome();
  hal_rtc_write(now);
  run(1100);
  emu.sdPath = saved;
}

static void testCheckinLogic() {
  testCheckinLabels();
  emu = EmuState();
  emuClearStore();
  checkinLoad();
  checkinClearAll();
  int32_t today = dayNumber(2026, 12, 7);
  CheckIn c, got;
  CHECK(!checkinGet(today, got) && !got.logged);
  CHECK(!cycleInfo(today).known);
  // a save survives a reload, and its strongest feeling wins (ties: sad before happy)
  c = {};
  c.flow = 2;
  ckSet(c, CK_HAPPY, true);
  ckSet(c, CK_LOW, true);
  ckSet(c, CK_TEARY, true);
  ckSet(c, CK_CALM, true);
  checkinPut(today, c);
  checkinLoad();
  CHECK(checkinGet(today, got) && got.flow == 2 && ckHas(got, CK_TEARY) && !ckHas(got, CK_CRAMPS));
  CHECK(checkinFeeling(got) == MOOD_SAD);
  CheckIn tie = {};
  ckSet(tie, CK_HAPPY, true);
  ckSet(tie, CK_LOW, true);
  CHECK(checkinFeeling(tie) == MOOD_SAD);
  CHECK(checkinFeeling(CheckIn{}) == MOOD_NONE);
  // one period only: the defaults, menstrual today
  CycleInfo i = cycleInfo(today);
  CHECK(i.known && i.cycleDay == 1 && i.phase == PH_MENSTRUAL && i.cycleLen == 28 && i.cycles == 0);

  // five 28-day cycles; the last started 19 days ago, so today is cycle day 20
  checkinClearAll();
  seedCycles(today - 19, 4, 28, today);
  i = cycleInfo(today);
  CHECK(i.known && i.cycles == 4 && i.cycleLen == 28 && i.periodLen == 5 && i.luteal == 14);
  CHECK(i.cycleDay == 20 && i.ovDay == 14 && i.ovSeen);
  CHECK(i.phase == PH_LUTEAL && i.phaseDay == 5 && i.nextPhase == PH_MENSTRUAL);
  CHECK(i.periodIn == 9 && i.periodLo == 8 && i.periodHi == 10 && i.lateBy == 0);
  CHECK(i.ring[0] == 6 && i.ring[1] == 13 && i.ring[2] == 16 && i.ring[3] == 28);
  printf("cycle: day %d %s %d/%d, period in %d (%d-%d), spread %d\n", i.cycleDay, PHASE_NAMES[i.phase], i.phaseDay,
         i.phaseLen, i.periodIn, i.periodLo, i.periodHi, i.spread);
  // the phases through a cycle
  CHECK(cycleInfo(today - 17).phase == PH_MENSTRUAL);   // cycle day 3
  CHECK(cycleInfo(today - 12).phase == PH_FOLLICULAR);  // day 8
  CHECK(cycleInfo(today - 6).phase == PH_OVULATORY);    // day 14
  // late: no period by day 32
  i = cycleInfo(today + 12);
  CHECK(i.lateBy == 3 && i.phase == PH_LUTEAL);   // due on cycle day 29
  // patterns: the headache and the low feeling, 1-3 days before a period, in 4 of 4 cycles
  const Pattern *p;
  int n = cyclePatterns(today, p);
  bool head = false, low = false;
  for (int k = 0; k < n; k++) {
    char t[64];
    patternText(p[k], t, sizeof t);
    printf("pattern: %s: %s\n", patternName(p[k]), t);
    if (p[k].item == CK_HEADACHE) head = p[k].fromEnd && p[k].lo <= 2 && p[k].hi >= 2 && p[k].hits == 4 && p[k].of == 4;
    if (p[k].item == PAT_FEELING + MOOD_SAD) low = true;
  }
  CHECK(head && low);
  Pattern up[4];
  CHECK(cycleComingUp(today, up, 4) == 0);        // the period is 9 days off
  CHECK(cycleComingUp(today + 6, up, 4) >= 1);     // 3 days off: the headache is coming
  // a short cycle pulls the average down, newest weighing most
  checkinClearAll();
  seedCycles(today - 19, 4, 26, today);
  i = cycleInfo(today);
  CHECK(i.cycleLen == 26 && i.luteal == 12 && i.ovDay == 14);   // ovulation still shows on day 14
  testSymptomModel(today);
  checkinClearAll();
}

static void testCheckinScreens() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.sdPath = "sdcard";
  emuClearStore();
  DateTime start = {2026, 12, 7, 15, 20, 0};
  hal_rtc_write(start);
  app_setup();
  onboard();
  run(500);
  CHECK(app_top() == scrHome);
  settings.sleepIdx = SLEEP_COUNT - 1;   // never: the waits below are long
  int32_t today = tamaDay(app_now());
  seedCycles(today - 19, 4, 28, today);
  petLogMood(MOOD_HAPPY);
  app_dirty(); run(100);
  shot("23a-home-ring");
  // the dashboard is the zoomed-in level
  zoom(+1);
  CHECK(app_top() == scrCycle);
  run(200);
  shot("23b-cycle-dash");
  turn(5);
  run(200);
  shot("23c-cycle-dash-tips");
  turn(3);
  run(200);
  shot("23d-cycle-dash-patterns");
  turn(-8);
  seedPms(today);                       // the symptoms say the period is nearer than the dates do
  app_dirty(); run(200);
  shot("23e-cycle-dash-symptoms");
  checkinClearAll();
  seedCycles(today - 19, 4, 28, today);
  app_dirty(); run(200);
  // check in: bleeding light, ...
  press(BTN_PUSH);
  CHECK(app_top() != scrCycle);
  shot("24a-ck-bleed");
  turn(2); press(BTN_PUSH);           // Light: the extras pop up
  shot("24b-ck-bleed-light");
  turn(4); press(BTN_PUSH);           // clots (after the six flow tiles)
  turn(5); press(BTN_PUSH);           // Next
  shot("24c-ck-discharge");
  turn(6); press(BTN_PUSH);           // Next
  press(BTN_PUSH);                    // Body: Pain
  turn(1); press(BTN_PUSH);           // Head
  shot("24d-ck-body");
  turn(13); press(BTN_PUSH);          // Next
  press(BTN_PUSH);                    // Mind: Mood
  turn(9); press(BTN_PUSH);           // Next
  press(BTN_PUSH);                    // Pain: cramps, and its card pops up
  shot("24e-ck-pain-card");
  turn(5); press(BTN_PUSH);           // 6 out of 10: on to "what kind?"
  press(BTN_PUSH);                    // Cramping
  turn(3); press(BTN_PUSH);           // Throbbing
  shot("24e2-ck-pain-card-picked");
  press(BTN_A);                       // done
  shot("24e3-ck-pain");
  turn(12); press(BTN_PUSH);          // Next
  press(BTN_PUSH);                    // Head: headache
  press(BTN_A);                       // nothing more to say
  turn(8); press(BTN_PUSH);           // Next
  turn(3); press(BTN_PUSH);           // Mood: low
  turn(2); press(BTN_PUSH);           // strong
  shot("24f0-ck-mood-card");
  press(BTN_A);
  turn(4); press(BTN_PUSH);           // teary
  press(BTN_A);
  shot("24f-ck-mood");
  turn(5); press(BTN_PUSH);           // Save
  shot("24g-ck-done");
  run(1800);
  CHECK(app_top() == scrCycle);
  CheckIn c;
  CHECK(checkinGet(today, c) && c.flow == 2 && ckHas(c, CK_CLOTS) && ckHas(c, CK_CRAMPS) && ckHas(c, CK_HEADACHE));
  CHECK(ckHas(c, CK_LOW) && ckHas(c, CK_TEARY) && ckCat(c, CK_CAT_PAIN) && !ckCat(c, CK_CAT_GUT));
  {   // the follow-up answers: cramps 6/10, cramping and throbbing; low, strong
    CheckInMore m;
    CHECK(checkinGetMore(today, m));
    const CkDetail *cr = ckDetail(m, CK_CRAMPS), *lo = ckDetail(m, CK_LOW);
    CHECK(cr && cr->sev == 6 && cr->bits == (1u << 0 | 1u << 3));
    CHECK(lo && lo->sev == 3 && !ckDetail(m, CK_HEADACHE));
    checkinLoad();   // and from the file
    CHECK(checkinGetMore(today, m) && ckDetail(m, CK_CRAMPS) && ckDetail(m, CK_CRAMPS)->sev == 6);
  }
  CHECK(petMood() == MOOD_SAD);
  shot("24h-cycle-dash-done");
  // change today's: A on the first screen leaves without saving
  press(BTN_PUSH);
  turn(-2); press(BTN_PUSH);          // None
  press(BTN_A);
  CHECK(app_top() == scrCycle && checkinGet(today, c) && c.flow == 2);
  // past days
  turn(1); press(BTN_PUSH);
  shot("24i-past-days");
  turn(1); press(BTN_PUSH);           // yesterday: B saves straight away
  press(BTN_B);
  run(1800);
  press(BTN_A);
  CHECK(app_top() == scrCycle);
  press(BTN_A);
  CHECK(app_top() == scrHome);
  // Home: the feeling cloud now and then
  for (int h = 0; h < HABIT_COUNT; h++) {   // the feeling shows when no need does
    HabitConfig hc = habitConfig((HabitID)h);
    hc.enabled = false;
    habitSetConfig((HabitID)h, hc);
  }
  while ((hal_millis() / 1000) % 45 != 1) run(200);
  shot("24j-home-feeling");
  // the next evening, not checked in yet: the nudge
  DateTime eve = {2026, 12, 8, 19, 0, 0};
  emu.rtcFixedTime = 0;
  hal_rtc_write(eve);
  app_time_changed();
  run(600);
  CHECK(checkinNudgeDue());
  printf("after the date change: %s\n", app_top()->title);
  shot("24k-home-nudge");
  // the Attic: Cycle settings and the history calendar
  openSettings();
  turn(11); press(BTN_PUSH);
  shot("24l-attic-cycle");
  press(BTN_PUSH);                    // fertility info on
  CHECK(cycleCfg().fertility == 1);
  turn(1); press(BTN_PUSH); turn(-4); press(BTN_PUSH);   // reminder 18:30 -> 16:30 = off
  CHECK(cycleCfg().remindMin == 0xFFFF && !checkinNudgeDue());
  turn(1); press(BTN_PUSH);
  turn(-8);
  shot("24m-history");
  press(BTN_A); press(BTN_A);
  cycleCfg().remindMin = 18 * 60 + 30;
  cycleCfgSave();
  backHome();
}

static void testFilms() {
  if (shots.empty()) return;
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.sdPath = "sdcard";
  if (!hal_sd_ok()) return;
  emuClearStore();
  DateTime start = {2026, 12, 7, 15, 20, 0};
  hal_rtc_write(start);
  app_setup();
  run(20);
  CHECK(app_top() == scrSetup);
  film("setup-welcome", 1500);
  skipSetup();
  CHECK(app_top() == scrHatch);
  film("hatch", 7000);
  press(BTN_PUSH);                 // to naming: type "BER" and confirm with B
  turn(1); press(BTN_PUSH); turn(3); press(BTN_PUSH); turn(13); press(BTN_PUSH);
  film("name", 800);
  press(BTN_B);
  CHECK(app_top() == scrHome && !strcmp(petName(), "BER"));
  film("home-baby", 4000, 100);
  petJumpToDay(11, app_now()); app_time_changed(); run(20);
  CHECK(app_top() == scrEvolve);
  film("evolve-little", 4600);
  press(BTN_PUSH);
  petJumpToDay(21, app_now()); app_time_changed(); run(20);
  CHECK(app_top() == scrEvolve);
  film("evolve-adult", 4600);
  press(BTN_PUSH);
  film("home-adult", 6000, 100);
  {  // the room through the day, then its sample colourways
    DateTime d = {2026, 12, 7, 13, 0, 0}, k = {2026, 12, 7, 18, 30, 0}, nt = {2026, 12, 7, 22, 0, 0};
    uint32_t n = 0;
    hal_rtc_write(d); app_time_changed(); n = film("home-light", 2400, 100, n);
    shot("19a-home-day");
    hal_rtc_write(k); app_time_changed(); n = film("home-light", 2400, 100, n);
    shot("19b-home-dusk");
    hal_rtc_write(nt); app_time_changed(); n = film("home-light", 2400, 100, n);
    shot("19c-home-night");
    hal_rtc_write(d); app_time_changed();
    n = 0;
    for (int w = 0; w < roomWallpaperCount(); w++) {
      roomStyle(w, w % roomFloorCount());
      n = film("home-colours", 1500, 100, n);
    }
    roomStyle(0, 0);
    hal_rtc_write(start); app_time_changed();
    // the Living Room, where evolutions happen, in each light
    static const char *const names[] = {"20a-living-day", "20b-living-dusk", "20c-living-night"};
    for (int l = 0; l < LIGHT_COUNT; l++) { roomDrawFull(hal_canvas(), (Light)l, RK_LIVING); shot(names[l]); }
    app_dirty(); run(20);
    // the dollhouse floor plan in each light, then turning through the rooms
    static const char *const fp[] = {"21a-house-day", "21b-house-dusk", "21c-house-night"};
    DateTime when[3] = {{2026, 12, 7, 13, 0, 0}, {2026, 12, 7, 18, 30, 0}, {2026, 12, 7, 22, 0, 0}};
    app_inject(EV_ZOOM_OUT);
    film("zoom-out", 800, 50);
    CHECK(app_top() == scrFloorPlan);
    for (int l = 0; l < 3; l++) { hal_rtc_write(when[l]); app_time_changed(); run(50); shot(fp[l]); }
    hal_rtc_write(start); app_time_changed(); run(50);
    n = 0;
    for (int k = 0; k < 7; k++) { n = film("house", 700, 100, n); turn(1); }
    app_inject(EV_ZOOM_IN);
    film("zoom-in", 800, 50);
    CHECK(app_top() == scrHome);
    // a click at a time: out four steps, back two, let go (it slides home), then out all the way
    emu.buttons |= BTN_PUSH; run(60);
    n = 0;
    for (int k = 0; k < 3; k++) { emu.clicks -= 1; n = film("zoom-steps", 400, 50, n); }
    for (int k = 0; k < 2; k++) { emu.clicks += 1; n = film("zoom-steps", 400, 50, n); }
    emu.buttons &= ~BTN_PUSH; n = film("zoom-steps", 500, 50, n);
    CHECK(app_top() == scrHome);
    // into the Kitchen and back out
    openRoom("Kitchen"); press(BTN_A);
    CHECK(app_top() == scrFloorPlan);
    emu.buttons |= BTN_PUSH; run(60); emu.buttons &= ~BTN_PUSH;
    n = film("room-zoom", 1100, 50);
    emu.buttons |= BTN_A; run(60); emu.buttons &= ~BTN_A;
    n = film("room-zoom", 1000, 50, n);
    app_home(); run(20);
    // the Attic's wooden sign, scrolling as the choice moves down and back up
    openScreen(scrSettings);
    run(300);
    n = film("attic", 400, 50);
    for (int k = 0; k < 6; k++) { turn(1); n = film("attic", 250, 50, n); }
    for (int k = 0; k < 6; k++) { turn(-1); n = film("attic", 150, 50, n); }
    app_home(); run(20);
  }
  openRoom("Kitchen");             // log a glass of water, then three coffees to the goal
  press(BTN_PUSH);
  film("kitchen", 1600);
  turn(2); press(BTN_PUSH); press(BTN_PUSH); press(BTN_PUSH);
  film("kitchen-goal", 3200);
  press(BTN_A);
  openRoom("Bathroom");
  press(BTN_PUSH);
  film("bathroom", 3400);
  openRoom("Bedroom");
  press(BTN_PUSH); press(BTN_PUSH);
  film("goodnight", 3000);
  press(BTN_A);
  // the Market: walk out the front door, buy and wear, decorate, then the grown-up wearing it all
  {
    itemsReset();
    walletEarn(1500, "test");
    run(3000);
    if (petAsleep()) press(BTN_PUSH);   // wake it from the goodnight above
    run(400);
    app_home(); run(20);
    uint32_t n = 0;
    auto step = [&](const char *name, uint8_t btn, int t, uint32_t ms) {
      if (t) turn(t);
      if (btn) press(btn);
      n = film(name, ms, 80, n);
    };
    openScreen(scrOutdoor);
    n = film("market-shop", 1000);
    step("market-shop", 0, 1, 600);             // to the Market
    step("market-shop", BTN_PUSH, 0, 1000);     // in: the shop
    for (int k = 0; k < 5; k++) step("market-shop", 0, 1, 700);   // walk round it
    step("market-shop", 0, 1, 700);             // back to the shelves
    step("market-shop", BTN_PUSH, 0, 1200);     // the accessories shelf
    step("market-shop", 0, 1, 600);             // the Top Hat
    step("market-shop", BTN_PUSH, 0, 1600);     // trying it on
    step("market-shop", BTN_PUSH, 0, 1200);     // in the basket
    for (int k = 0; k < 3; k++) step("market-shop", 0, 1, 350);
    step("market-shop", BTN_PUSH, 0, 1400);     // the Sunglasses
    step("market-shop", BTN_PUSH, 0, 1000);
    for (int k = 0; k < 3; k++) step("market-shop", 0, 1, 350);
    step("market-shop", BTN_PUSH, 0, 1400);     // the Bow Tie
    step("market-shop", BTN_PUSH, 0, 1000);
    step("market-shop", BTN_B, 0, 1800);        // to the till
    step("market-shop", BTN_PUSH, 0, 1800);     // pay
    step("market-shop", BTN_PUSH, 0, 1200);     // wear them now
    CHECK(itemWorn(IK_HEAD) == 3 && itemWorn(IK_EYES) == 2 && itemWorn(IK_NECK) == 8);
    n = 0;
    step("market-decor", BTN_A, 0, 800);        // back in the shop
    step("market-decor", BTN_PUSH, 1, 1200);    // Decor & toys
    step("market-decor", 0, 1, 500);            // the Wall Clock
    step("market-decor", BTN_PUSH, 0, 1200);
    step("market-decor", BTN_PUSH, 0, 800);
    for (int k = 0; k < 3; k++) step("market-decor", 0, 1, 350);
    step("market-decor", BTN_PUSH, 0, 1200);    // the Toy Box
    step("market-decor", BTN_PUSH, 0, 800);
    step("market-decor", BTN_A, 0, 600);
    step("market-decor", BTN_PUSH, 1, 1000);    // Wallpaper
    step("market-decor", 0, 2, 500);            // Dusty Rose
    step("market-decor", BTN_PUSH, 0, 1400);
    step("market-decor", BTN_PUSH, 0, 800);
    step("market-decor", BTN_A, 0, 600);
    for (int k = 0; k < 3; k++) step("market-decor", 0, 1, 600);   // past the paint pot, over to the cat
    step("market-decor", BTN_PUSH, 0, 1600);    // the till
    for (int k = 0; k < 3; k++) step("market-decor", 0, 1, 500);   // down the receipt
    step("market-decor", 0, 1, 500);            // back to Pay
    step("market-decor", BTN_PUSH, 0, 1800);    // pay
    step("market-decor", BTN_PUSH, 0, 1200);    // put them out now
    CHECK(inventory().spot[SPOT_WALL] == 48 && inventory().wallpaper == 24);
    press(BTN_A); press(BTN_A); press(BTN_A);
    app_home(); run(20);
    n = 0;
    openRoom("Bedroom");
    n = film("wardrobe", 800);
    step("wardrobe", 0, 1, 1000);               // the wardrobe
    step("wardrobe", BTN_PUSH, 0, 1500);
    step("wardrobe", 0, 2, 600);                // Neck
    step("wardrobe", BTN_PUSH, 0, 1000);
    step("wardrobe", 0, 1, 1200);               // take the bow tie off
    step("wardrobe", BTN_PUSH, 0, 1500);
    step("wardrobe", BTN_PUSH, 0, 1000);
    step("wardrobe", 0, 1, 1200);               // back on
    step("wardrobe", BTN_PUSH, 0, 1500);
    CHECK(itemWorn(IK_NECK) == 8);
    step("wardrobe", BTN_B, 0, 1500);           // adjust the fit of the bow tie
    for (int k = 0; k < 4; k++) step("wardrobe", 0, 1, 250);
    step("wardrobe", BTN_PUSH, 0, 600);         // up/down
    for (int k = 0; k < 3; k++) step("wardrobe", 0, 1, 250);
    step("wardrobe", BTN_PUSH, 0, 600);         // size
    for (int k = 0; k < 2; k++) step("wardrobe", 0, 1, 400);
    step("wardrobe", BTN_PUSH, 0, 600);         // tilt
    for (int k = 0; k < 3; k++) step("wardrobe", 0, 1, 400);
    step("wardrobe", BTN_B, 0, 1200);           // on to the top hat
    for (int k = 0; k < 3; k++) step("wardrobe", 0, -1, 250);
    step("wardrobe", 0, 0, 800);
    longPress(); n = film("wardrobe", 1200, 80, n);   // and back to automatic
    step("wardrobe", BTN_A, 0, 800);
    itemFitReset(IK_NECK);
    press(BTN_A); press(BTN_A);
    app_home(); run(20);
    n = 0;
    n = film("decorate", 800);
    step("decorate", 0, -1, 1400);              // the Decorate bubble
    step("decorate", BTN_PUSH, 0, 1400);
    step("decorate", 0, 1, 900);                // wall, right: the landscape
    step("decorate", 0, 1, 900);                // floor, left
    step("decorate", 0, 1, 900);                // floor, right
    step("decorate", BTN_PUSH, 0, 1000);
    step("decorate", 0, 1, 600);
    step("decorate", BTN_PUSH, 0, 1400);        // the Toy Box moves across
    step("decorate", 0, 1, 900);                // the rug
    step("decorate", 0, 1, 900);                // wallpaper
    step("decorate", 0, 1, 900);                // flooring
    step("decorate", 0, 1, 900);                // back to the wall
    step("decorate", BTN_A, 0, 800);
    step("decorate", BTN_A, 0, 400);
    app_home(); run(20);
    film("home-wearing", 6000, 100);
    walletReset();
    itemsReset();
  }
  {  // transitions (spec 5.5): into the pet's head and out, the front door, the Carnival and Market, a game
    uint32_t n;
    auto tap = [](uint8_t bit) { emu.buttons |= bit; run(40); emu.buttons &= ~bit; };
    app_home(); run(300);
    app_inject(EV_ZOOM_IN); n = film("tr-head", 1100, 50);
    CHECK(app_top() == scrCycle);
    n = film("tr-head", 400, 50, n);
    tap(BTN_A); n = film("tr-head", 1100, 50, n);
    CHECK(app_top() == scrHome);
    openScreen(scrOutdoor); press(BTN_A); run(600);
    CHECK(app_top() == scrFloorPlan);
    tap(BTN_PUSH); n = film("tr-door", 600, 50);
    CHECK(app_top() == scrOutdoor);
    n = film("tr-door", 300, 50, n);
    tap(BTN_A); film("tr-door", 600, 50, n);
    tap(BTN_PUSH); run(600); turn(-1); run(200);
    tap(BTN_PUSH); n = film("tr-outdoor", 600, 50);     // into the Carnival
    CHECK(app_top() == scrCarnival);
    n = film("tr-outdoor", 300, 50, n);
    tap(BTN_A); n = film("tr-outdoor", 600, 50, n);      // back out (the wheel was still spinning)
    turn(1); n = film("tr-outdoor", 200, 50, n);
    tap(BTN_PUSH); n = film("tr-outdoor", 600, 50, n);   // into the Market
    CHECK(app_top() == scrMarket);
    n = film("tr-outdoor", 300, 50, n);
    tap(BTN_A); film("tr-outdoor", 600, 50, n);
    carnivalPlay(G_CUBES); run(300);
    tap(BTN_PUSH); n = film("tr-game", 700, 50);         // start: through black
    n = film("tr-game", 400, 50, n);
    tap(BTN_A); n = film("tr-game", 200, 50, n);          // pause, then stop: fade to the results
    tap(BTN_A); film("tr-game", 700, 50, n);
    app_home(); run(300);
  }
  {  // the seven newer carnival games, played a little
    uint32_t n;
    carnivalPlay(G_SWORD); n = film("game-sword", 600); press(BTN_PUSH);
    for (int k = 0; k < 10 && !gameGet(G_SWORD)->over; k++) { press(BTN_PUSH); n = film("game-sword", 380, 80, n); }
    n = film("game-sword", 1800, 80, n); press(BTN_A);
    carnivalPlay(G_FLIP); press(BTN_PUSH); n = 0;
    for (int k = 0; k < 4 && !gameGet(G_FLIP)->over; k++) {
      n = film("game-flip", 300, 80, n);
      emu.buttons |= BTN_PUSH; n = film("game-flip", 220 * (1 + k % 3), 80, n); emu.buttons &= ~BTN_PUSH;
      n = film("game-flip", 600, 80, n);
    }
    n = film("game-flip", 1500, 80, n); press(BTN_A);
    carnivalPlay(G_FROG); press(BTN_PUSH); n = 0;
    for (int k = 0; k < 3; k++) {
      emu.clicks += k == 1 ? 3 : -2; n = film("game-frog", 300, 80, n);
      emu.buttons |= BTN_A; n = film("game-frog", 600, 80, n);
      emu.buttons &= ~BTN_A; n = film("game-frog", 1600, 80, n);
    }
    press(BTN_B); press(BTN_A); press(BTN_A);
    carnivalPlay(G_TRAIN); press(BTN_PUSH); n = film("game-train", 900);
    turn(1); n = film("game-train", 500, 80, n); press(BTN_PUSH); n = film("game-train", 2500, 80, n);
    n = film("game-train", 4000, 80, n); press(BTN_A); press(BTN_A);
    app_push(scrCarnival); n = film("carnival-wheel", 3000); app_pop();   // a spin of the wheel
    carnivalPlay(G_DINO); press(BTN_PUSH); n = film("game-dino", 1400);
    for (int k = 0; k < 6; k++) { press(BTN_PUSH); n = film("game-dino", 700, 80, n); }
    press(BTN_A); press(BTN_A); press(BTN_A);
    carnivalPlay(G_MATHS); press(BTN_PUSH); n = film("game-maths", 600);
    for (int k = 0; k < 4; k++) { turn(1); n = film("game-maths", 300, 80, n); press(BTN_PUSH); n = film("game-maths", 600, 80, n); }
    press(BTN_A); press(BTN_A); press(BTN_A);
    carnivalPlay(G_CLOCK); press(BTN_PUSH); n = film("game-clock", 500);
    for (int k = 0; k < 14; k++) { turn(1); n = film("game-clock", 60, 60, n); }
    press(BTN_PUSH); n = film("game-clock", 900, 80, n);
    press(BTN_A); press(BTN_A); press(BTN_A);
    carnivalPlay(G_SHADOW); press(BTN_PUSH); n = 0;
    for (int k = 0; k < 4; k++) { n = film("game-shadow", 600, 80, n); turn(k % 2 ? 1 : 2); n = film("game-shadow", 300, 80, n); press(BTN_PUSH); n = film("game-shadow", 700, 80, n); }
    press(BTN_A); press(BTN_A); press(BTN_A);
    carnivalPlay(G_SHAPE); press(BTN_PUSH); n = 0;
    for (int k = 0; k < 8; k++) { n = film("game-shape", 300, 80, n); turn(1); n = film("game-shape", 200, 80, n); press(BTN_PUSH); }
    n = film("game-shape", 800, 80, n);
    press(BTN_A); press(BTN_A); press(BTN_A);
    carnivalPlay(G_CUBES); press(BTN_PUSH); n = 0;
    for (int k = 0; k < 3; k++) {
      n = film("game-cubes", 800, 80, n);
      for (int c = 0; c < 6 + k; c++) { turn(1); n = film("game-cubes", 80, 80, n); }
      press(BTN_PUSH); n = film("game-cubes", 900, 80, n);
    }
    press(BTN_A); press(BTN_A); press(BTN_A);
    app_home(); run(20);
  }
}

// The Market's inventory, and accessories placed on very different creatures.
static void testItems() {
  walletReset();
  itemsReset();
  CHECK(itemOwned(21) && itemOwned(29) && !itemOwned(1));     // the default wallpaper and floor
  for (int s = 0; s < SPOT_COUNT; s++) CHECK(!inventory().spot[s]);   // and nothing else
  CHECK(!itemBuy(1));                                         // no coins
  walletEarn(3000, "test");
  CHECK(itemBuy(1) && itemOwned(1) && walletCoins() == 2925);
  CHECK(!itemBuy(1) && walletCoins() == 2925);                 // no duplicates
  CHECK(itemUse(1) && itemWorn(IK_HEAD) == 1);
  CHECK(itemBuy(42) && itemUse(42) && inventory().spot[SPOT_FLOOR_L] == 42);
  CHECK(itemBuy(44) && itemUse(44) && inventory().spot[SPOT_FLOOR_R] == 44);
  CHECK(itemPlace(SPOT_FLOOR_R, 42) && inventory().spot[SPOT_FLOOR_R] == 42 && !inventory().spot[SPOT_FLOOR_L]);
  CHECK(!itemPlace(SPOT_WALL, 42));                           // floor decor doesn't hang on the wall
  CHECK(itemBuy(22) && itemUse(22) && inventory().wallpaper == 22);
  itemSetFit(IK_HEAD, FIT_X, 99);
  CHECK(itemFit(IK_HEAD, FIT_X) == itemFitLimit(FIT_X));       // clamped
  itemsNewPet();
  CHECK(!itemOwned(1) && !itemWorn(IK_HEAD) && itemOwned(42) && itemOwned(22));  // accessories go with the pet
  CHECK(!itemFit(IK_HEAD, FIT_X));                              // and so does their fit
  // a fresh room is empty: no picture and no furniture (decision 128). The landscape is for sale,
  // and hangs on either wall spot.
  CHECK(!inventory().spot[SPOT_WALL] && !inventory().spot[SPOT_WALL_R]);
  CHECK(!itemOwned(49) && !itemOwned(66) && itemById(49)->price > 0);
  CHECK(itemBuy(49) && itemUse(49) && inventory().spot[SPOT_WALL] == 49 && itemFits(49, SPOT_WALL_R));
  CHECK(itemPlace(SPOT_WALL_R, 49) && inventory().spot[SPOT_WALL_R] == 49 && !inventory().spot[SPOT_WALL]);
  CHECK(itemPlace(SPOT_WALL, 49) && inventory().spot[SPOT_WALL] == 49 && !inventory().spot[SPOT_WALL_R]);
  CHECK(itemPlace(SPOT_WALL_R, 49));
  {  // a version-1 save (three spots, no fit) keeps what was bought and gains the landscape
    struct V1 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[3]; } o = {};
    o.version = 1; o.room = (1ULL << 21) | (1ULL << 29) | (1ULL << 42); o.pet = 1ULL << 3;
    o.wear[IK_HEAD] = 3; o.wallpaper = 21; o.floor = 29; o.spot[SPOT_FLOOR_L] = 42;
    hal_save("items", &o, sizeof o);
    itemsBegin();
    CHECK(itemOwned(42) && itemOwned(3) && itemWorn(IK_HEAD) == 3 && inventory().spot[SPOT_FLOOR_L] == 42);
    CHECK(itemOwned(49) && inventory().spot[SPOT_WALL_R] == 49 && inventory().version == 7);
    CHECK(inventory().spot[SPOT_SOFA] == 66 && inventory().spot[SPOT_LAMP] == 68 && itemOwned(67) && itemOwned(69));   // its furniture stays
    CHECK(!itemOwned(50) && !inventory().spot[SPOT_RUG]);
  }
  {  // a version-2 save (four spots, no tilt, no rug) keeps its fit and gains the rug
    struct V2 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[4]; int8_t fit[3][3]; } o = {};
    o.version = 2; o.room = (1ULL << 21) | (1ULL << 29) | (1ULL << 49) | (1ULL << 48); o.pet = 1ULL << 2;
    o.wear[IK_EYES] = 2; o.wallpaper = 21; o.floor = 29; o.spot[SPOT_WALL] = 48; o.spot[SPOT_WALL_R] = 49;
    o.fit[IK_EYES][FIT_X] = 5; o.fit[IK_EYES][FIT_SIZE] = -2;
    hal_save("items", &o, sizeof o);
    itemsBegin();
    CHECK(itemWorn(IK_EYES) == 2 && inventory().spot[SPOT_WALL] == 48 && inventory().spot[SPOT_WALL_R] == 49);
    CHECK(itemFit(IK_EYES, FIT_X) == 5 && itemFit(IK_EYES, FIT_SIZE) == -2 && !itemFit(IK_EYES, FIT_ROT));
    CHECK(!itemOwned(50) && !inventory().spot[SPOT_RUG] && inventory().version == 7);
  }
  // versions 3 and 4: the layout before house paint
  struct V4 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[5]; int8_t fit[3][4]; };
  {  // a version-3 save gave back the free pink rug; one bought since stays
    V4 o = {};
    o.version = 3; o.room = (1ULL << 21) | (1ULL << 29) | (1ULL << 49) | 1ULL << 50 | 1ULL << 52; o.spot[SPOT_RUG] = 50;
    o.wallpaper = 21; o.floor = 29;
    hal_save("items", &o, sizeof o);
    itemsBegin();
    CHECK(!itemOwned(50) && !inventory().spot[SPOT_RUG] && itemOwned(52) && inventory().version == 7);
  }
  {  // a version-4 save keeps everything and gains the house's own paint
    V4 o = {};
    o.version = 4; o.room = (1ULL << 21) | (1ULL << 29) | (1ULL << 22); o.pet = 1ULL << 8;
    o.wear[IK_NECK] = 8; o.wallpaper = 22; o.floor = 29; o.fit[IK_NECK][FIT_ROT] = -30;
    hal_save("items", &o, sizeof o);
    itemsBegin();
    CHECK(inventory().version == 7 && itemWorn(IK_NECK) == 8 && inventory().wallpaper == 22 && itemFit(IK_NECK, FIT_ROT) == -30);
    CHECK(itemOwned(57) && itemOwned(60) && itemOwned(63) && itemInUse(57) && itemInUse(60) && itemInUse(63));
  }
  {  // a version-5 save (Ber's board before decision 128) keeps everything, and the furniture it was built with
    struct V5 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[5]; int8_t fit[3][4];
                uint64_t room2; uint8_t paint[3]; } o = {};
    o.version = 5; o.room = (1ULL << 21) | (1ULL << 29) | (1ULL << 49) | (1ULL << 44) | (1ULL << 60) | (1ULL << 57);
    o.room2 = 1ULL << 0;   // the Mint Gate, id 64
    o.pet = 1ULL << 5; o.wear[IK_HEAD] = 5; o.wallpaper = 21; o.floor = 29;
    o.spot[SPOT_WALL_R] = 49; o.spot[SPOT_FLOOR_R] = 44; o.fit[IK_HEAD][FIT_Y] = 3;
    o.paint[0] = 57; o.paint[1] = 60; o.paint[2] = 64;
    hal_save("items", &o, sizeof o);
    itemsBegin();
    CHECK(inventory().version == 7 && itemWorn(IK_HEAD) == 5 && itemFit(IK_HEAD, FIT_Y) == 3);
    CHECK(inventory().spot[SPOT_WALL_R] == 49 && inventory().spot[SPOT_FLOOR_R] == 44 && inventory().paint[2] == 64 && itemOwned(64));
    CHECK(inventory().spot[SPOT_LAMP] == 68 && inventory().spot[SPOT_TV] == 67 && inventory().spot[SPOT_SOFA] == 66 && inventory().spot[SPOT_PLANT] == 69);
    // and a piece can be put away and set out again
    CHECK(itemPlace(SPOT_SOFA, 0) && !itemInUse(66) && itemUse(66) && inventory().spot[SPOT_SOFA] == 66);
  }
  {  // a version-6 save (Ber's board now, decision 128) keeps everything, ids past 63 too
    struct V6 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[SPOT_COUNT]; int8_t fit[3][4];
                uint64_t room2; uint8_t paint[3]; } o = {};
    o.version = 6; o.room = (1ULL << 21) | (1ULL << 29) | (1ULL << 22) | (1ULL << 49) | (1ULL << 57) | (1ULL << 60) | (1ULL << 63);
    o.room2 = (1ULL << 0) | (1ULL << 2);   // the Mint Gate (64) and the sofa (66)
    o.pet = (1ULL << 3) | (1ULL << 8); o.wear[IK_HEAD] = 3; o.wear[IK_NECK] = 8; o.fit[IK_NECK][FIT_ROT] = 4;
    o.wallpaper = 22; o.floor = 29; o.spot[SPOT_WALL] = 49; o.spot[SPOT_SOFA] = 66;
    o.paint[0] = 57; o.paint[1] = 60; o.paint[2] = 64;
    hal_save("items", &o, sizeof o);
    itemsBegin();
    CHECK(inventory().version == 7 && itemWorn(IK_HEAD) == 3 && itemWorn(IK_NECK) == 8 && !itemWorn(IK_HELD));
    CHECK(itemFit(IK_NECK, FIT_ROT) == 4 && itemOwned(3) && itemOwned(8) && itemOwned(22) && itemOwned(64) && itemOwned(66));
    CHECK(inventory().wallpaper == 22 && inventory().spot[SPOT_WALL] == 49 && inventory().spot[SPOT_SOFA] == 66 && inventory().paint[2] == 64);
    CHECK(!itemOwned(67) && !inventory().spot[SPOT_TV]);   // no furniture added: it was bought by then
  }
  {  // the shop expansion (decision 129): ids past 127, the held slot, patterns and new paint
    itemsReset();
    walletEarn(5000, "test");
    CHECK(itemCount() > 150);
    const Item *duck = itemById(117), *rug = itemById(149);
    CHECK(duck && duck->kind == IK_HELD && !strcmp(duck->name, "Rubber Duck") && itemCat(*duck) == SC_HELD);
    CHECK(rug && rug->kind == IK_RUG && rug->art >= 0 && rug->art < marketArtCount());
    int dupes = 0, noArt = 0;
    for (int i = 0; i < itemCount(); i++) {
      const Item &a = itemAt(i);
      for (int j = i + 1; j < itemCount(); j++) dupes += a.id == itemAt(j).id;
      if (a.kind != IK_WALLPAPER && a.kind != IK_FLOOR && a.kind != IK_SIDING && a.kind != IK_ROOF && a.kind != IK_GATE)
        noArt += a.art < 0 || a.art >= marketArtCount();
    }
    CHECK(!dupes && !noArt);
    CHECK(itemBuy(117) && itemUse(117) && itemWorn(IK_HELD) == 117 && itemInUse(117));
    itemSetFit(IK_HELD, FIT_Y, 3);
    CHECK(itemFit(IK_HELD, FIT_Y) == 3);
    CHECK(itemBuy(181) && itemOwned(181) && itemUse(181) && inventory().paint[2] == 181);   // Teal Gate: id 181
    CHECK(roomPaintColour(PAINT_GATE, itemById(181)->style) != roomPaintColour(PAINT_GATE, 0));
    CHECK(itemBuy(159) && itemUse(159) && inventory().wallpaper == 159);   // Ocean Waves, a pattern
    CHECK(!strcmp(roomWallpaperName(itemById(159)->style), "Ocean Waves") && !strcmp(roomFloorName(itemById(170)->style), "Honey Tile"));
    CHECK(itemBuy(170) && itemUse(170) && inventory().floor == 170);
    { Canvas &g = hal_canvas(); g.fillScreen(0); roomDraw(g, 20, LIGHT_DAY); shot("26p-patterns"); }
    CHECK(itemBuy(152) && itemUse(152) && itemBuy(167) && itemUse(167));   // Starry Night, Parquet
    { Canvas &g = hal_canvas(); g.fillScreen(0); roomDraw(g, 20, LIGHT_NIGHT); shot("26p2-patterns-night"); }
    itemsBegin();   // and it all comes back
    CHECK(itemWorn(IK_HELD) == 117 && itemOwned(181) && inventory().wallpaper == 152 && inventory().floor == 167 && itemFit(IK_HELD, FIT_Y) == 3);
    itemsNewPet();   // held things go with the pet, like the rest
    CHECK(!itemOwned(117) && !itemWorn(IK_HELD) && itemOwned(181));
    // daily specials: the same four all day, others tomorrow, 30% off (to the nearest 5)
    int a[SPECIALS], b[SPECIALS], c[SPECIALS];
    itemSpecials(9800, a); itemSpecials(9800, b); itemSpecials(9801, c);
    bool same = true, differ = false;
    for (int k = 0; k < SPECIALS; k++) {
      same &= a[k] == b[k];
      differ |= a[k] != c[k];
      CHECK(a[k] && itemById(a[k])->price > 0);
      for (int j = 0; j < k; j++) CHECK(a[j] != a[k]);
    }
    CHECK(same && differ);
    itemSetDay(-1);
    CHECK(!itemOnSpecial(a[0]) && itemPrice(a[0]) == itemById(a[0])->price);
    itemSetDay(9800);
    const Item *sp = itemById(a[0]);
    CHECK(itemOnSpecial(a[0]) && itemPrice(a[0]) < sp->price && itemPrice(a[0]) % 5 == 0);
    int notSp = 0;
    for (int i = 0; i < itemCount() && !notSp; i++) if (itemAt(i).price > 0 && !itemOnSpecial(itemAt(i).id)) notSp = itemAt(i).id;
    CHECK(itemPrice(notSp) == itemById(notSp)->price);
    cartClear();
    uint32_t before = walletCoins();
    if (!itemOwned(a[0])) {
      CHECK(cartAdd(a[0]) && cartTotal() == (uint32_t)itemPrice(a[0]) && cartPay());
      CHECK(walletCoins() == before - itemPrice(a[0]) && itemOwned(a[0]));
      cartClear();
    }
    itemSetDay(-1);
  }
  // furniture: bought, it goes to its own place only
  itemsReset();
  walletEarn(1000, "test");
  CHECK(itemCat(*itemById(66)) == SC_DECOR && itemFits(66, SPOT_SOFA) && !itemFits(66, SPOT_TV) && !itemFits(66, SPOT_FLOOR_L));
  CHECK(!itemFits(41, SPOT_SOFA) && !itemPlace(SPOT_SOFA, 66));    // not yours yet
  CHECK(itemBuy(67) && itemUse(67) && inventory().spot[SPOT_TV] == 67 && !inventory().spot[SPOT_FLOOR_L]);
  // house paint: on its own shelf; ids past 63 are owned too
  itemsReset();
  walletEarn(1000, "test");
  CHECK(itemCat(*itemById(64)) == SC_PAINT && itemCat(*itemById(58)) == SC_PAINT && !itemOwned(64) && !itemOwned(58));
  CHECK(itemBuy(64) && itemOwned(64) && !itemOwned(65) && itemUse(64) && inventory().paint[2] == 64 && !itemInUse(63));
  CHECK(itemBuy(58) && itemUse(58) && itemBuy(62) && itemUse(62) && inventory().paint[0] == 58 && inventory().paint[1] == 62);
  itemsBegin();   // saved
  CHECK(itemOwned(64) && inventory().paint[2] == 64 && inventory().paint[0] == 58);
  CHECK(itemUse(57) && inventory().paint[0] == 57);   // back to mint
  // the rug is its own spot: swapped for a bought one, or rolled up
  itemsReset();
  walletEarn(500, "test");
  CHECK(!inventory().spot[SPOT_RUG] && !itemOwned(50) && itemFits(51, SPOT_RUG) && !itemFits(51, SPOT_FLOOR_L) && !itemFits(42, SPOT_RUG));
  CHECK(itemCat(*itemById(51)) == SC_FLOOR);
  CHECK(itemBuy(51) && itemUse(51) && inventory().spot[SPOT_RUG] == 51 && inventory().floor == 29);  // the flooring stays
  CHECK(itemPlace(SPOT_RUG, 0) && !inventory().spot[SPOT_RUG]);
  CHECK(!itemPlace(SPOT_RUG, 50) && itemPlace(SPOT_RUG, 51) && inventory().spot[SPOT_RUG] == 51);
  itemSetFit(IK_HEAD, FIT_ROT, 50);                               // the tilt goes round: 250 degrees is -110
  CHECK(itemFit(IK_HEAD, FIT_ROT) == -22);
  itemSetFit(IK_HEAD, FIT_ROT, 36);                               // 180 degrees: upside down
  CHECK(itemFit(IK_HEAD, FIT_ROT) == -36);
  if (!shots.empty()) {   // each rug in the room
    for (int r = 50; r <= 56; r++) { itemBuy(r); itemPlace(SPOT_RUG, r); }
    walletEarn(2000, "test");
    for (int r = 50; r <= 56; r++) {
      itemBuy(r); itemPlace(SPOT_RUG, r);
      roomDrawFull(hal_canvas(), LIGHT_DAY, RK_LIVING);
      char n[32]; snprintf(n, sizeof n, "26r-rug-%d", r); shot(n);
    }
    itemPlace(SPOT_RUG, 0);
    roomDrawFull(hal_canvas(), LIGHT_DAY, RK_LIVING); shot("26r-rug-none");
  }
  // the look on a spread of creatures, for tuning where things sit
  if (!shots.empty()) {
    static const int DEX[] = {1, 33, 65, 97, 129, 161, 193, 225, 257, 289, 321, 385};
    static const int WEAR[3][3] = {{3, 2, 6}, {1, 47, 8}, {5, 2, 7}};   // head, eyes, neck
    Canvas &g = hal_canvas();
    for (int page = 0; page < 3; page++) {
      itemsNewPet();
      for (int k = 0; k < 3; k++) { itemBuy(WEAR[page][k]); itemUse(WEAR[page][k]); }
      g.fillScreen(0x9CF3);
      for (int c = 0; c < 4; c++) {
        Sprite sp;
        if (!sp.load(DEX[page * 4 + c], 2)) continue;
        int cx = 60 + (c % 2) * 120, gy = 150 + (c / 2) * 160;
        spriteDraw(g, sp, ACT_IDLE, 0, cx, gy, 1);
        wearDraw(g, sp, ACT_IDLE, 0, cx, gy, false);
        sp.unload();
      }
      char n[32];
      snprintf(n, sizeof n, "26w%d-wear", page);
      shot(n);
    }
    itemsNewPet();
  }
  // WEAR_SHEETS: each accessory alone on ten creatures at all three stages, for
  // tools/art/wear_sheets.py to lay out (shots/ws/<item>-<dex>-<stage>.png)
  if (!shots.empty() && getenv("WEAR_SHEETS")) {
    static const int DEX[] = {1, 5, 9, 33, 69, 81, 193, 205, 301, 377};
    static const int ACC[] = {1, 3, 4, 5, 2, 47, 6, 8, 7};   // every accessory
    Canvas &g = hal_canvas();
    std::error_code ec;
    std::filesystem::create_directories(shots + "/ws", ec);
    for (int a : ACC)
      for (int d : DEX)
        for (int st = 0; st < 3; st++) {
          itemsNewPet();
          walletEarn(500, "test");
          itemBuy(a); itemUse(a);
          Sprite sp;
          if (!sp.load(d, st)) continue;
          g.fillScreen(0x9CF3);
          spriteDraw(g, sp, ACT_IDLE, 0, 120, 220, 1);
          wearDraw(g, sp, ACT_IDLE, 0, 120, 220, false);
          sp.unload();
          char n[48];
          snprintf(n, sizeof n, "ws/%d-%d-%d", a, d, st);
          shot(n);
        }
    itemsNewPet();
  }
  // REVIEW_SHEETS: every creature at every stage in sunglasses, for Ber's sprite review page
  // (shots/rv/<dex>-<stage>.png; tools/art/review_sheets.py makes the page's pictures)
  if (!shots.empty() && getenv("REVIEW_SHEETS")) {
    Canvas &g = hal_canvas();
    std::error_code ec;
    std::filesystem::create_directories(shots + "/rv", ec);
    itemsNewPet();
    walletEarn(500, "test");
    itemBuy(2); itemUse(2);
    for (int d = 1; d <= SPECIES_COUNT; d++)
      for (int st = 0; st < 3; st++) {
        Sprite sp;
        if (!sp.load(d, st)) continue;
        g.fillScreen(0x9CF3);
        spriteDraw(g, sp, ACT_IDLE, 0, 120, 220, 1);
        wearDraw(g, sp, ACT_IDLE, 0, 120, 220, false);
        sp.unload();
        char n[48];
        snprintf(n, sizeof n, "rv/%d-%d", d, st);
        shot(n);
      }
    itemsNewPet();
  }
  // the basket: picked off the shelves, paid for at the till
  itemsReset();
  walletReset();
  CHECK(cartAdd(3) && !cartAdd(3) && !cartAdd(21) && cartCount() == 1);   // once each; owned things can't go in
  CHECK(cartAdd(5) && cartTotal() == (uint32_t)(itemPrice(3) + itemPrice(5)) && !cartPay() && !itemOwned(3));  // not enough coins
  cartRemove(3);
  CHECK(!cartHas(3) && cartHas(5) && cartCount() == 1);
  cartClear();
  // the screens: the shop, its shelves, trying on, the till, then the wardrobe and decorating.
  // Each shelf lists its things in the table's order; `go` turns to one.
  itemsReset();
  walletEarn(3000, "test");
  int at = 0;
  auto shelfIdx = [](ShopCat c, int id) {
    int n = 0;
    for (int i = 0; i < itemCount(); i++) {
      const Item &it = itemAt(i);
      if (itemCat(it) != c || (it.price <= 0 && c != SC_PAINT)) continue;
      if (it.id == id) return n;
      n++;
    }
    return -1;
  };
  auto go = [&](ShopCat c, int id) { int i = shelfIdx(c, id); CHECK(i >= 0); turnBy(i - at); at = i; };
  app_home(); run(20);
  app_push(scrMarket);
  run(1200); shot("26a-market");
  press(BTN_PUSH); at = 0;                           // hats and glasses
  run(100); shot("26b-shelf");
  go(SC_WEAR, 3); press(BTN_PUSH);                   // the Top Hat
  run(100); shot("26c-try");
  press(BTN_PUSH);                                   // into the basket
  CHECK(cartHas(3) && !itemOwned(3) && walletCoins() == 3000);
  go(SC_WEAR, 2); press(BTN_PUSH); press(BTN_PUSH);  // Sunglasses
  go(SC_WEAR, 47); press(BTN_PUSH); press(BTN_PUSH); // Heart Glasses
  press(BTN_A); turn(1); press(BTN_PUSH); at = 0;    // neckwear and held
  run(100); shot("26b2-shelf-held");
  go(SC_HELD, 6); press(BTN_PUSH); press(BTN_PUSH);  // Scarf
  run(100); shot("26d-shelf-basket");
  uint32_t four = itemPrice(3) + itemPrice(2) + itemPrice(47) + itemPrice(6);
  CHECK(cartCount() == 4 && cartTotal() == four);
  press(BTN_B);                                      // B: to the till
  run(100); shot("26e-till");
  turn(1); press(BTN_PUSH);                          // take the Top Hat back out
  CHECK(!cartHas(3) && cartCount() == 3);
  press(BTN_A); press(BTN_A); turn(-1); press(BTN_PUSH); at = 0;   // changed my mind: the Top Hat again
  go(SC_WEAR, 3); press(BTN_PUSH); press(BTN_PUSH);
  CHECK(cartHas(3));
  press(BTN_B); turn(-1); turn(1);                   // back on Pay
  press(BTN_PUSH);
  CHECK(itemOwned(3) && itemOwned(2) && itemOwned(47) && itemOwned(6) && walletCoins() == 3000 - four);
  run(100); shot("26e2-till-paid");
  press(BTN_PUSH);                                   // yes, wear them now
  CHECK(cartCount() == 0 && itemWorn(IK_HEAD) == 3 && itemWorn(IK_EYES) == 47 && itemWorn(IK_NECK) == 6);
  press(BTN_A);
  turn(2); press(BTN_PUSH); at = 0;                  // Decor & toys
  go(SC_DECOR, 48); press(BTN_PUSH); press(BTN_PUSH);   // Wall Clock
  go(SC_DECOR, 42); press(BTN_PUSH); press(BTN_PUSH);   // Toy Box
  go(SC_DECOR, 44); press(BTN_PUSH); press(BTN_PUSH);   // Arcade Cabinet
  run(100); shot("26f-shelf-decor");
  press(BTN_A);
  turn(1); press(BTN_PUSH); at = 0;                  // Wallpaper
  go(SC_WALLPAPER, 24); press(BTN_PUSH);             // Dusty Rose
  run(100); shot("26g-try-wallpaper");
  press(BTN_PUSH);
  go(SC_WALLPAPER, 159); run(100); shot("26g1-shelf-patterns");   // the patterns
  press(BTN_A); turn(1); press(BTN_PUSH);            // Floors & rugs
  run(100); shot("26g2-shelf-rugs");
  press(BTN_A);
  turn(1); run(300); shot("26g3-market-paint");      // the paint pot
  press(BTN_PUSH); at = 0;                           // House paint
  go(SC_PAINT, 58); press(BTN_PUSH);                 // Butter Siding
  run(100); shot("26g4-try-paint");
  press(BTN_PUSH);
  go(SC_PAINT, 61); press(BTN_PUSH); press(BTN_PUSH);   // Blueberry Roof
  go(SC_PAINT, 65); press(BTN_PUSH); press(BTN_PUSH);   // Sunny Gate
  run(100); shot("26g5-shelf-paint");
  CHECK(cartHas(58) && cartHas(61) && cartHas(65));
  press(BTN_A);
  turn(1); press(BTN_PUSH);                          // today's specials
  run(100); shot("26g6-specials");
  press(BTN_A);
  press(BTN_B); press(BTN_PUSH); press(BTN_PUSH);    // the till: pay, put them out now
  CHECK(inventory().spot[SPOT_WALL] == 48 && inventory().spot[SPOT_FLOOR_L] == 42 && inventory().spot[SPOT_FLOOR_R] == 44);
  CHECK(inventory().wallpaper == 24 && !inventory().spot[SPOT_WALL_R] && !inventory().spot[SPOT_SOFA]);
  CHECK(inventory().paint[0] == 58 && inventory().paint[1] == 61 && inventory().paint[2] == 65);
  press(BTN_A);
  app_push(scrWardrobe);
  run(100); shot("26h-wardrobe");
  turn(1); press(BTN_PUSH);
  run(100); shot("26i-wardrobe-eyes");
  turn(-1); press(BTN_PUSH);                         // back to the Sunglasses
  CHECK(itemWorn(IK_EYES) == 2);
  press(BTN_B);                                      // B: adjust the fit of the Sunglasses
  CHECK(app_top() != scrWardrobe);
  turn(3); press(BTN_PUSH);                          // 3 across, then up/down
  turn(2); press(BTN_PUSH);                          // 2 up, then size
  turn(1); press(BTN_PUSH);                          // 110%, then tilt
  turn(2);                                           // 10 degrees
  CHECK(abs(itemFit(IK_EYES, FIT_X)) == 3 && itemFit(IK_EYES, FIT_Y) == -2 && itemFit(IK_EYES, FIT_SIZE) == 1);
  CHECK(abs(itemFit(IK_EYES, FIT_ROT)) == 2);
  run(100); shot("26i2-fit");
  longPress();                                       // back to automatic
  CHECK(!itemFit(IK_EYES, FIT_X) && !itemFit(IK_EYES, FIT_Y) && !itemFit(IK_EYES, FIT_SIZE) && !itemFit(IK_EYES, FIT_ROT));
  press(BTN_B);                                      // the next thing worn: the Scarf
  turn(-2);
  CHECK(abs(itemFit(IK_NECK, FIT_X)) == 2);
  press(BTN_A);
  CHECK(app_top() == scrWardrobe);
  press(BTN_A);
  app_push(scrDecorate);
  run(100); shot("26j-decorate");
  turn(1);
  run(100); shot("26j2-decorate-right");             // the landscape's spot
  press(BTN_A);
  app_home(); run(300);
  shot("26k-home-decorated");
  if (petStage() < 2) {                              // grown up, it wears them on Home
    petJumpToDay(25, app_now()); app_time_changed(); run(4100);
    press(BTN_PUSH); run(1500);
  }
  CHECK(petStage() == 2 && wearShows());
  app_home(); run(300);
  shot("26l-home-wearing");
  zoom(-1); run(600);                                 // and in the dollhouse, and in a room
  CHECK(app_top() == scrFloorPlan);
  shot("26l2-house-wearing");
  turn(2); press(BTN_PUSH); run(1500);               // the Kitchen
  shot("26l3-room-wearing");
  app_home(); run(300);
  if (getenv("WEAR_DEBUG")) {
    Canvas &g = hal_canvas();
    const Sprite &sp = petSprite();
    printf("species %d\n", petSpecies());
    for (int a = 0; a < ACT_COUNT; a++)
      if (sp.has(a)) printf("act %d: %dx%d base %d\n", a, sp.acts[a].w, sp.acts[a].h, sp.acts[a].base);
    for (int pg = 0; pg < 2; pg++) {
      g.fillScreen(0x9CF3);
      for (int k = 0; k < 9; k++) {
        int a = pg * 9 + k;
        if (!sp.has(a)) continue;
        int cx = 40 + (k % 3) * 80, gy = 100 + (k / 3) * 100;
        spriteDraw(g, sp, a, 0, cx, gy, 1);   // 1x: overlaps, fine
        wearDraw(g, sp, a, 0, cx, gy, false);
        char n[8]; snprintf(n, sizeof n, "%d", a); textAt(g, cx - 30, gy - 90, 1, 0, n);
      }
      char n[32]; snprintf(n, sizeof n, "dbg-acts%d", pg); shot(n);
    }
    for (int a = 12; a < 18; a++) {   // every frame of the mood faces
      g.fillScreen(0x9CF3);
      for (int k = 0; k < sp.acts[a].frames && k < 9; k++) {
        int cx = 40 + (k % 3) * 80, gy = 100 + (k / 3) * 100;
        spriteDraw(g, sp, a, k, cx, gy, 1);
        wearDraw(g, sp, a, k, cx, gy, false);
      }
      char n[32]; snprintf(n, sizeof n, "dbg-frames%d", a); shot(n);
    }
  }
  walletEarn(500, "test");
  CHECK(itemBuy(120) && itemUse(120) && itemWorn(IK_HELD) == 120);   // the Teddy Bear, held beside it
  app_home(); run(300); shot("26l4-home-holding");
  app_push(scrWardrobe);
  run(100); shot("26m-wardrobe-adult");
  press(BTN_A);
  walletReset();
  itemsReset();
}

// Emoji in UI text (decision 126): a card with five, the longest match, and how they're drawn.
static void testEmoji() {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::remove_all("emoji_card", ec);
  fs::create_directories("emoji_card/fonts");
  // the keys sorted as bytes: keycap 1, heart, bird, black bird (a ZWJ sequence), crown
  const char *keys[5] = {"1\xE2\x83\xA3", "\xE2\x99\xA5", "\xF0\x9F\x90\xA6",
                         "\xF0\x9F\x90\xA6\xE2\x80\x8D\xE2\xAC\x9B", "\xF0\x9F\x91\x91"};
  const uint16_t colour[5] = {0x001F, 0xF800, 0x07E0, 0x0841, 0xFFE0};
  std::string blob, offs;
  for (auto k : keys) {
    uint32_t o = (uint32_t)blob.size();
    offs.append((const char *)&o, 4);
    blob += k;
    blob += '\0';
  }
  uint32_t kAt = 24 + 20, gAt = kAt + (uint32_t)blob.size(), per = 12 * 12 * 5 / 2 + 16 * 16 * 5 / 2;
  std::string f = "TEM1";
  uint16_t n = 5;
  f.append((const char *)&n, 2);
  f += (char)12;
  f += (char)16;
  uint32_t h[4] = {kAt, (uint32_t)blob.size(), gAt, per};
  f.append((const char *)h, 16);
  f += offs + blob;
  for (int e = 0; e < 5; e++)
    for (int s : {12, 16}) {
      for (int i = 0; i < s * s; i++) f.append((const char *)&colour[e], 2);
      f.append(s * s / 2, (char)0xFF);   // solid all over
    }
  FILE *o = fopen("emoji_card/fonts/emoji.bin", "wb");
  fwrite(f.data(), 1, f.size(), o);
  fclose(o);

  emu.sdPath = "";
  emojiReset();
  int len;
  CHECK(emojiCount() == 0 && emojiAt("\xF0\x9F\x91\x91", len) == -1 && len == 4);   // no card: no emoji, left out
  int plain = textW("Crow king", 1);
  CHECK(textW("Crow king\xF0\x9F\x91\x91", 1) == plain);   // as before: nothing

  emu.sdPath = "emoji_card";
  emojiReset();
  CHECK(emojiCount() == 5);
  CHECK(emojiAt("\xE2\x99\xA5\xEF\xB8\x8F rest", len) == 1 && len == 6);           // heart, its U+FE0F with it
  CHECK(emojiAt("\xF0\x9F\x90\xA6\xE2\x80\x8D\xE2\xAC\x9B!", len) == 3 && len == 10);   // the longest: black bird
  CHECK(emojiAt("\xF0\x9F\x90\xA6\xE2\x80\x8Dx", len) == 2 && len == 4);         // only the bird
  CHECK(emojiAt("\xE2\x80\x8Dx", len) == -1 && len == 3);                            // a lone joiner: left out
  CHECK(emojiAt("1\xEF\xB8\x8F\xE2\x83\xA3", len) == 0 && len == 7);               // keycap one
  CHECK(!emojiMaybe("12") && emojiMaybe("1\xE2\x83\xA3"));
  CHECK(emojiAt("\xF0\x9F\x98\x80", len) == -1 && len == 4);                        // one this card lacks
  CHECK(emojiAt("\xF0\x9F", len) == -1 && len >= 1);                                  // cut short: no harm
  CHECK(textW("Crow king\xF0\x9F\x91\x91", 1) == plain + 13);   // 12 px and a gap
  CHECK(textW("Crow king\xF0\x9F\x91\x91", 2) == textW("Crow king", 2) + 18);   // 16 px doubled font
  CHECK(textW("Crow king\xF0\x9F\x98\x80", 1) == plain);

  Canvas &g = hal_canvas();
  g.fillScreen(0);
  textAt(g, 10, 100, 1, col::WHITE, "a\xF0\x9F\x91\x91" "b");
  const uint16_t *fb = g.getFramebuffer();
  int ex = 10 + textW("a", 1), yel = 0, other = 0;
  for (int y = 90; y < 120; y++)
    for (int x = ex; x < ex + 12; x++) yel += fb[y * SCREEN_W + x] == 0xFFE0;
  for (int y = 90; y < 120; y++)
    for (int x = ex + 13; x < ex + 25; x++) other += fb[y * SCREEN_W + x] == 0xFFE0;
  CHECK(yel == 144 && other == 0);   // a 12 x 12 crown, and nothing of it past its square
  g.fillScreen(0);
  textOutlined(g, 10, 100, 1, col::WHITE, 0x1234, "\xF0\x9F\x91\x91");
  int ring = 0;
  for (int y = 90; y < 120; y++) ring += fb[y * SCREEN_W + 9] == 0x1234;
  CHECK(ring == 14);   // the outline goes round the emoji's shape (12 rows and one above and below), in its colour
  shot("emoji");

  emu.sdPath = "";
  emojiReset();
  fs::remove_all("emoji_card", ec);
}

// Decision 132: long text slides in its box when picked, and ends in ".." when not.
static void testTextBox() {
  printf("-- text box\n");
  Canvas &g = hal_canvas();
  const char *s = "A very long playlist name that goes on";
  char t[64];
  textShorten(t, sizeof t, s, 60, 1);
  CHECK(strstr(t, "..") && textW(t, 1) <= 60);
  textShorten(t, sizeof t, "Short", 60, 1);
  CHECK(!strcmp(t, "Short"));
  // what the box drew, as a fingerprint of its columns
  auto shot = [&](bool live) {
    g.fillRect(0, 100, SCREEN_W, 20, 0);
    textBox(g, 40, 104, 60, 1, 0xFFFF, s, live);
    uint32_t h = 0;
    for (int y = 100; y < 120; y++)
      for (int x = 0; x < SCREEN_W; x++) {
        uint16_t p = g.pixel(x, y);
        if (p) { CHECK(x >= 40 && x < 100); h = h * 31 + x * 7 + y; }   // nothing outside its box
      }
    return h;
  };
  bool was = emu.manualTime;
  emu.manualTime = true;
  uint32_t a = shot(true);
  emuAdvance(500);
  CHECK(shot(true) == a);            // a pause at the start
  CHECK(textSliding(hal_millis()));
  for (int k = 0; k < 15; k++) { emuAdvance(100); shot(true); }   // drawn every frame, as the app does
  uint32_t b = shot(true);
  CHECK(b != a);                     // then it moves
  CHECK(shot(false) != b);           // not picked: still, with ".."
  uint32_t c = shot(false);
  emuAdvance(1000);
  CHECK(shot(false) == c);
  emuAdvance(2000);
  CHECK(!textSliding(hal_millis()));   // stopped asking for frames once nothing slides
  emu.manualTime = was;
}

// Decision 133: days from another app are added to what's there, never over it.
static void testCheckinImport() {
  printf("-- check-in import\n");
  checkinClearAll();
  int32_t day = dayNumber(2026, 10, 6), today = dayNumber(2026, 12, 22);
  char l[80];
  snprintf(l, sizeof l, "2026-10-06 2 0 %d,%d:5", CK_ACNE, CK_HEADACHE);
  CHECK(checkinImportLine(l, today) == 1);
  CheckIn c;
  CheckInMore m;
  CHECK(checkinGet(day, c) && c.flow == 2 && ckHas(c, CK_ACNE) && ckHas(c, CK_HEADACHE) && ckCat(c, CK_CAT_SKIN) && ckCat(c, CK_CAT_HEAD));
  CHECK(checkinGetMore(day, m) && m.n == 1 && ckDetail(m, CK_HEADACHE)->sev == 5);
  CHECK(checkinImportLine(l, today) == 0);   // again: nothing new
  snprintf(l, sizeof l, "2026-10-06 4 5 %d:9,%d", CK_HEADACHE, CK_SOCIABLE);   // its own answers stay; new items join
  CHECK(checkinImportLine(l, today) == 2);
  CHECK(checkinGet(day, c) && c.flow == 2 && c.discharge == 0 && ckHas(c, CK_ACNE) && ckHas(c, CK_SOCIABLE) && ckCat(c, CK_CAT_SOCIAL));
  CHECK(checkinGetMore(day, m) && ckDetail(m, CK_HEADACHE)->sev == 5);
  CHECK(checkinImportLine("2026-07-16 3 0 -", today) == 1);
  uint32_t v = checkinVersion();
  for (const char *bad : {"", "hello", "2026-12-23 1 0 -", "2023-12-23 1 0 -", "2026-02-30 1 0 -", "2026-07-17 6 0 -", "2026-07-17 1 6 -",
                          "2026-07-17 1 0", "2026-07-17 1 0 200", "2026-07-17 1 0 1,", "2026-07-17 1 0 1x", "2026-07-17 1 0 1:1"})
    CHECK(checkinImportLine(bad, today) == -1);
  CHECK(checkinVersion() == v);
  checkinClearAll();
}

// Attic > Fresh start (decision 130): everything goes but the check-ins, Wi-Fi, the sync settings, the songs and the books.
static void testFreshStart() {
  namespace fs = std::filesystem;
  std::error_code ec;
  std::string old = emu.sdPath;
  fs::remove_all("fresh_card", ec);
  auto put = [](const std::string &p, const char *text) {
    fs::create_directories(fs::path(p).parent_path());
    FILE *f = fopen(p.c_str(), "wb"); fputs(text, f); fclose(f);
  };
  put("fresh_card/books/lib/abcdef123456.tbk", "a book");
  put("fresh_card/books/lib/abcdef123456.notes.json", "{\"highlights\":[]}");
  put("fresh_card/books/state.json", "{\"books\":{}}");
  put("fresh_card/books/sessions.json", "[]");
  put("fresh_card/books/rewarded.txt", "abcdef123456\n");
  put("fresh_card/books/catalog.json", "[]");
  put("fresh_card/music/tracks/ab/song.mp3", "music");
  put("fresh_card/music/tracks.tsv", "song");
  emu.sdPath = "fresh_card";
  // a lived-in Tama: coins, a hat, a check-in file, a game score, a reading spot, Wi-Fi and the sync's settings
  walletReset(); itemsReset();
  walletEarn(500, "test");
  CHECK(itemBuy(1) && itemUse(1));
  hal_data_write("/bestiary/9800.bin", "x", 1);
  int32_t ckDay = dayNumber(2025, 6, 1);
  char ckl[64];
  snprintf(ckl, sizeof ckl, "2025-06-01 2 0 %d,%d:5", CK_ACNE, CK_HEADACHE);
  CHECK(checkinImportLine(ckl, ckDay + 30) == 1);
  hal_save("bpabcdef123456", "spot", 4);
  hal_save("wifi", "home-net", 8);
  hal_save("msync", "server", 6);
  settings.brightness = 40; settingsSave();
  int restarts = emu.restarts;
  app_home(); run(20);
  app_push(scrSettings); run(50);
  turn(-1); press(BTN_PUSH);                         // the last row: Fresh start
  run(100); shot("30a-fresh");
  press(BTN_PUSH);                                   // "No" is first: nothing happens
  CHECK(emu.restarts == restarts && walletCoins() > 0);
  press(BTN_PUSH); turn(1); press(BTN_PUSH);         // yes, start fresh
  run(100); shot("30b-fresh-sure");
  CHECK(emu.restarts == restarts);
  turn(1); press(BTN_PUSH);                          // yes, wipe it all
  run(200); shot("30c-fresh-wiping");
  CHECK(emu.restarts == restarts + 1);
  char b[16] = {};
  CHECK(hal_load("wifi", b, 8) == 8 && !memcmp(b, "home-net", 8));      // kept
  CHECK(hal_load("msync", b, 6) == 6);
  CHECK(!hal_load("bpabcdef123456", b, 4) && !hal_load("settings", b, sizeof settings) && !hal_load("items", b, 1));
  CHECK(!hal_data_read("/bestiary/9800.bin", b, 1));
  // every check-in and its answers stay (decision 134), as the next start-up reads them
  checkinLoad();
  CheckIn ck;
  CheckInMore cm;
  CHECK(checkinGet(ckDay, ck) && ck.flow == 2 && ckHas(ck, CK_ACNE) && ckHas(ck, CK_HEADACHE));
  CHECK(checkinGetMore(ckDay, cm) && ckDetail(cm, CK_HEADACHE) && ckDetail(cm, CK_HEADACHE)->sev == 5);
  checkinErase(ckDay);
  CHECK(fs::exists("fresh_card/books/lib/abcdef123456.tbk") && fs::exists("fresh_card/books/catalog.json"));
  CHECK(fs::exists("fresh_card/music/tracks/ab/song.mp3") && fs::exists("fresh_card/music/tracks.tsv"));
  CHECK(!fs::exists("fresh_card/books/lib/abcdef123456.notes.json") && !fs::exists("fresh_card/books/state.json"));
  CHECK(!fs::exists("fresh_card/books/sessions.json") && !fs::exists("fresh_card/books/rewarded.txt"));
  // as after the restart: as new, into the first-time setup
  settingsLoad(); walletBegin(); itemsBegin();
  CHECK(!settings.setupDone && settings.brightness != 40 && !walletCoins() && !itemOwned(1) && itemOwned(21));
  app_home(); run(20);
  emu.sdPath = old;
  fs::remove_all("fresh_card", ec);
}

// ---------------------------------------------------------------- the battery's diary (decision 137)
static void testBatLog() {
  int pct = emu.batteryPct;
  bool chg = emu.charging;
  batLogClear();
  hal_data_write("/batlog.bin", "x", 1);
  emu.charging = true; emu.batteryPct = 90;
  batLogBegin();
  DateTime t = {2026, 12, 22, 22, 5, 0};
  auto at = [&](int h, int mi) { t.h = (int8_t)h; t.mi = (int8_t)mi; };
  batLogTick(t, false, true);                    // no clock yet: nothing
  CHECK(batLogCount() == 0);
  batLogTick(t, true, true);
  CHECK(batLogCount() == 1 && batLogAt(0).flags == (BAT_USB | BAT_BOOT) && batLogAt(0).pct == 90);
  at(22, 7); emu.charging = false;
  emu.manualMs += 5000; batLogTick(t, true, true);    // unplugged
  CHECK(batLogCount() == 2 && batLogAt(1).flags == 0 && batLogAt(1).awakeS == 5);
  emu.manualMs += 8000; batLogTick(t, true, false);   // the screen goes off, and is looked at once
  at(22, 10); emu.manualMs += 60000; batLogTick(t, true, false);
  batLogTick(t, true, true); emu.manualMs += 3000; batLogTick(t, true, false);
  CHECK(batLogCount() == 2);
  at(23, 0); emu.batteryPct = 88; batLogTick(t, true, false);
  CHECK(batLogCount() == 3 && batLogAt(2).pct == 88 && batLogAt(2).awakeS == 11 && batLogAt(2).wakes == 1);
  batLogBegin();                                 // it's all there after a restart, which is noted
  CHECK(batLogCount() == 3);
  batLogTick(t, true, true);
  CHECK(batLogCount() == 4 && batLogAt(3).flags == BAT_BOOT);
  for (int i = 0; i < 200; i++) { at(i % 24, 0); batLogTick(t, true, false); }
  CHECK(batLogCount() == 120);
  batLogPrint();
  emu.batteryPct = pct; emu.charging = chg;
}

// ---------------------------------------------------------------- Dean's tours (decision 136)
// waits for that step to be on the screen, takes its picture, and checks a wrong input does nothing
static bool tourAt(int id, int k) {
  for (uint32_t t = 0; t < 8000 && !(tourNow() == id && tourStep() == k && tourShowing()); t += 20) run(20);
  bool ok = tourNow() == id && tourStep() == k && tourShowing();
  if (!ok) printf("  tour %d step %d: on tour %d step %d, showing %d, screen %s\n", id, k, tourNow(), tourStep(), tourShowing(), app_top()->title);
  run(60);
  char n[40];
  snprintf(n, sizeof n, "tour-%02d-%02d", id, k + 1);
  shot(n);
  return ok;
}
static bool tourOver(int id) { run(100); return tourNow() != id && tourSeen(id) && !hal_practice; }
static void twist(int n) { turn(n); run(900); }   // turn, and the moment's rest
static void holdTurn(int n) { zoom(n); run(1000); }

static void testTours() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.sdPath = "sdcard";
  emuClearStore();
  hal_rtc_write(DateTime{2026, 12, 25, 9, 0, 0});
  tourAuto = true;
  app_setup();
  run(200);
  // ---- the welcome
  CHECK(tourAutoOn() && app_top() == scrSetup && tourAt(TOUR_WELCOME, 0));
  press(BTN_B); turn(2);                         // not what it asked for
  CHECK(tourStep() == 0 && app_top()->tourState() == 0);
  press(BTN_PUSH);
  CHECK(tourAt(TOUR_WELCOME, 1));
  press(BTN_PUSH);
  CHECK(tourAt(TOUR_WELCOME, 2));
  press(BTN_PUSH);                               // the clock is wrong: Dean steps aside
  CHECK(app_top() == scrSetClock && !tourShowing());
  for (int i = 0; i < 5; i++) press(BTN_PUSH);
  CHECK(tourAt(TOUR_WELCOME, 2));
  press(BTN_B);
  CHECK(tourAt(TOUR_WELCOME, 3));
  press(BTN_A);                                  // back a page, and on again
  CHECK(tourAt(TOUR_WELCOME, 2));
  press(BTN_B);
  CHECK(tourAt(TOUR_WELCOME, 3));
  turn(-1); run(60); shot("tour-00-04-last"); turn(1);   // the last habit shows above him
  press(BTN_B);
  CHECK(tourAt(TOUR_WELCOME, 4));
  turn(-1); run(60); shot("tour-00-05-last"); turn(1);
  press(BTN_B);
  CHECK(tourAt(TOUR_WELCOME, 5));
  press(BTN_B);
  run(200);
  CHECK(app_top() == scrHatch && !tourShowing());   // the egg hatches without him
  CHECK(tourAt(TOUR_WELCOME, 6));
  press(BTN_PUSH);
  CHECK(app_top() == scrName && tourAt(TOUR_WELCOME, 7));
  press(BTN_B);                                  // no name yet
  CHECK(tourAt(TOUR_WELCOME, 7));
  press(BTN_PUSH); turn(1); press(BTN_PUSH); press(BTN_A);
  press(BTN_B);
  CHECK(tourAt(TOUR_WELCOME, 8) && !strcmp(petName(), "A") && !walletCoins());
  press(BTN_PUSH);
  CHECK(app_top() == scrStatus && tourAt(TOUR_WELCOME, 9));
  turnBy(9); run(60); shot("tour-00-10-last");
  CHECK(app_top() == scrStatus && tourStep() == 9);
  run(100000);                                   // reading takes a while: the screen stays on
  CHECK(!app_asleep() && tourShowing());
  press(BTN_PUSH);
  CHECK(app_top() == scrHome && tourAt(TOUR_WELCOME, 10));
  holdTurn(-1);                                  // the wrong way: nothing
  CHECK(app_top() == scrHome && tourAt(TOUR_WELCOME, 10));
  // the screen goes off here: he is still there after
  app_sleep_now(); run(300);
  CHECK(!tourShowing());
  press(BTN_PUSH); run(500);
  CHECK(tourAt(TOUR_WELCOME, 10));
  holdTurn(1);
  CHECK(app_top() == scrCycle && tourAt(TOUR_WELCOME, 11));
  press(BTN_A);
  CHECK(app_top() == scrHome && tourAt(TOUR_WELCOME, 12));
  holdTurn(1);
  CHECK(app_top() == scrHome);
  holdTurn(-1);
  CHECK(app_top() == scrFloorPlan && tourAt(TOUR_WELCOME, 13));
  twist(4);
  CHECK(tourAt(TOUR_WELCOME, 14));
  press(BTN_PUSH);
  CHECK(app_top() == scrFloorPlan);              // a room only later
  press(BTN_A);
  CHECK(tourAt(TOUR_WELCOME, 15));
  shot("tour-00-wake");
  app_sleep_now(); run(300);                     // how to wake it: just as he says
  press(BTN_A); press(BTN_B); turn(2); run(300);
  CHECK(app_asleep());
  press(BTN_PUSH); run(500);
  CHECK(!app_asleep() && tourAt(TOUR_WELCOME, 15));
  press(BTN_PUSH);
  CHECK(tourAt(TOUR_WELCOME, 16) && app_top() == scrHome);
  CHECK(walletCoins() == 0);
  press(BTN_PUSH);
  CHECK(tourOver(TOUR_WELCOME) && app_top() == scrHome && walletCoins() == 50);
  run(1500);
  CHECK(walletCoins() == 50 && tourNow() == -1);

  // ---- the Kitchen: log, undo, put right; nothing of it stays
  app_jump(0); habitRoomOpen(habitRoomSlotOf(0));
  CHECK(tourAt(TOUR_KITCHEN, 0) && hal_practice);
  twist(2);
  CHECK(tourAt(TOUR_KITCHEN, 1));
  press(BTN_PUSH);
  CHECK(tourAt(TOUR_KITCHEN, 2));
  run(6000);                                     // the undo bar waits for as long as it takes
  CHECK(tourAt(TOUR_KITCHEN, 2));
  press(BTN_A);
  CHECK(app_top() == scrHabitRoom && tourAt(TOUR_KITCHEN, 3));
  press(BTN_B);
  CHECK(tourAt(TOUR_KITCHEN, 4));
  turn(3); press(BTN_PUSH);
  CHECK(tourAt(TOUR_KITCHEN, 5));
  int logged = 0;
  for (int h = 0; h < HABIT_COUNT; h++) logged += habitToday((HabitID)h);
  CHECK(logged == 3);
  press(BTN_PUSH);
  CHECK(tourOver(TOUR_KITCHEN) && app_top() == scrHabitRoom);
  run(1500);
  logged = 0;
  for (int h = 0; h < HABIT_COUNT; h++) logged += habitToday((HabitID)h);
  CHECK(logged == 0 && walletCoins() == 50);
  press(BTN_PUSH); run(100);                     // for real now
  CHECK(habitToday(HABIT_WATER) == 1);
  // only the first time
  app_home(); run(100); app_jump(0); habitRoomOpen(habitRoomSlotOf(0)); run(1500);
  CHECK(tourNow() == -1);

  // ---- skipping: hold A, a question, No, then Yes
  app_jump(0); habitRoomOpen(habitRoomSlotOf(1));
  CHECK(tourAt(TOUR_BATHROOM, 0));
  twist(1);
  CHECK(tourAt(TOUR_BATHROOM, 1));
  press(BTN_PUSH);
  CHECK(tourAt(TOUR_BATHROOM, 2) && (habitToday(HABIT_SHOWER) == 1 || habitToday(HABIT_TEETH) == 1));
  holdA();
  CHECK(tourAsking());
  shot("tour-skip");
  press(BTN_PUSH);                               // No, keep going
  CHECK(!tourAsking() && tourAt(TOUR_BATHROOM, 2));
  holdA(); press(BTN_A);                         // A is no as well
  CHECK(!tourAsking() && tourAt(TOUR_BATHROOM, 2));
  holdA(); turn(1);
  shot("tour-skip-yes");
  press(BTN_PUSH);
  CHECK(tourOver(TOUR_BATHROOM) && !habitToday(HABIT_SHOWER) && !habitToday(HABIT_TEETH) && app_top() == scrHabitRoom);
  // left alone half-way (the screen goes off): put back, and it comes again
  CHECK(!tourReplay(TOUR_BATHROOM) && tourAt(TOUR_BATHROOM, 0));
  twist(1); press(BTN_PUSH);
  CHECK(tourAt(TOUR_BATHROOM, 2));
  app_sleep_now(); run(100);
  CHECK(!hal_practice && tourNow() == -1 && !habitToday(HABIT_SHOWER) && !habitToday(HABIT_TEETH));
  press(BTN_PUSH); run(500);
  // the whole of it, from the Attic
  uint32_t shower = habitLastTs(HABIT_SHOWER);
  CHECK(!tourReplay(TOUR_BATHROOM) && tourAt(TOUR_BATHROOM, 0));
  twist(1); press(BTN_PUSH); CHECK(tourAt(TOUR_BATHROOM, 2));
  run(5000); CHECK(app_top() == scrHabitRoom);
  press(BTN_A); CHECK(tourAt(TOUR_BATHROOM, 3));
  press(BTN_B); CHECK(tourAt(TOUR_BATHROOM, 4));
  turn(2); press(BTN_PUSH);
  CHECK(tourOver(TOUR_BATHROOM) && habitLastTs(HABIT_SHOWER) == shower);

  // ---- the Bedroom: nobody is put to bed
  app_jump(0); habitRoomOpen(habitRoomSlotOf(2));
  CHECK(tourAt(TOUR_BEDROOM, 0));
  press(BTN_PUSH);
  CHECK(app_top() == scrSleepPick && tourAt(TOUR_BEDROOM, 1));
  turn(2); press(BTN_PUSH);
  CHECK(app_top() == scrSleepPick && !petAsleep());
  press(BTN_A);
  CHECK(tourAt(TOUR_BEDROOM, 2));
  twist(1);
  CHECK(tourAt(TOUR_BEDROOM, 3));
  press(BTN_PUSH); CHECK(tourAt(TOUR_BEDROOM, 4));
  press(BTN_A); CHECK(tourAt(TOUR_BEDROOM, 5));
  press(BTN_B); CHECK(tourAt(TOUR_BEDROOM, 6));
  turn(4); press(BTN_PUSH);
  CHECK(tourOver(TOUR_BEDROOM) && !habitToday(HABIT_TIDY));

  // ---- the wardrobe, with things lent for it
  app_push(scrWardrobe);
  CHECK(tourAt(TOUR_WARDROBE, 0));
  twist(2); CHECK(tourAt(TOUR_WARDROBE, 1));
  press(BTN_PUSH); turn(1); run(100);
  CHECK(app_top() == scrPick && tourShowing());
  shot("tour-16-02b");
  press(BTN_PUSH); CHECK(tourAt(TOUR_WARDROBE, 2));
  press(BTN_B); CHECK(app_top() == scrFit && tourAt(TOUR_WARDROBE, 3));
  turn(2); press(BTN_A);
  CHECK(tourOver(TOUR_WARDROBE) && app_top() == scrWardrobe);
  for (int k = 0; k < WEAR_SLOTS; k++) CHECK(!itemWorn((ItemKind)k));

  // ---- the Library, the timer, the Bestiary
  app_jump(0); app_push(scrLibrary);
  CHECK(tourAt(TOUR_LIBRARY, 0)); twist(4);
  CHECK(tourAt(TOUR_LIBRARY, 1)); press(BTN_PUSH);
  CHECK(tourOver(TOUR_LIBRARY) && app_top() == scrLibrary);
  app_push(scrFocus);
  CHECK(tourAt(TOUR_FOCUS, 0)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_FOCUS, 1)); run(70000); press(BTN_PUSH);
  CHECK(tourAt(TOUR_FOCUS, 2)); longPress();
  CHECK(habitToday(HABIT_FOCUS) == 1 && tourAt(TOUR_FOCUS, 3)); press(BTN_B);
  CHECK(tourAt(TOUR_FOCUS, 4)); twist(3);
  CHECK(tourOver(TOUR_FOCUS) && habitToday(HABIT_FOCUS) == 0 && app_top() == scrFocus);
  app_pop(); app_push(scrBestiary);
  CHECK(tourAt(TOUR_BESTIARY, 0)); twist(2);
  CHECK(tourAt(TOUR_BESTIARY, 1)); press(BTN_B);
  CHECK(tourAt(TOUR_BESTIARY, 2)); press(BTN_PUSH);
  CHECK(tourOver(TOUR_BESTIARY));

  // ---- the cycle page and a practice check-in
  int32_t day = checkinTodayDay();
  app_jump(2);
  CHECK(tourAt(TOUR_CYCLE, 0)); twist(1);
  CHECK(tourAt(TOUR_CYCLE, 1)); press(BTN_PUSH);
  CHECK(app_top() == scrPastDays && tourAt(TOUR_CYCLE, 2)); press(BTN_A);
  CHECK(tourAt(TOUR_CYCLE, 3)); twist(1);
  for (int k = 4; k < 7; k++) { CHECK(tourAt(TOUR_CYCLE, k)); turn(1); run(60); CHECK(tourStep() == k); press(BTN_PUSH); }
  CHECK(tourAt(TOUR_CYCLE, 7)); press(BTN_PUSH);
  CHECK(tourOver(TOUR_CYCLE) && app_top() == scrCycle);
  CheckIn c;
  CHECK(!checkinGet(day, c));
  checkinOpen(day);
  CHECK(tourAt(TOUR_CHECKIN, 0)); twist(3);
  CHECK(tourAt(TOUR_CHECKIN, 1)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_CHECKIN, 2)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_CHECKIN, 3)); turn(2); press(BTN_PUSH); press(BTN_A);
  CHECK(tourAt(TOUR_CHECKIN, 4)); press(BTN_B);
  CHECK(checkinGet(day, c));
  run(2500);
  CHECK(tourOver(TOUR_CHECKIN) && app_top() == scrCycle && !checkinGet(day, c) && petMood() == MOOD_NONE);
  // skipped half-way: the ticks don't stay on the page either
  CHECK(!tourReplay(TOUR_CHECKIN) && tourAt(TOUR_CHECKIN, 0));
  twist(3); press(BTN_PUSH); CHECK(tourAt(TOUR_CHECKIN, 2)); press(BTN_PUSH); CHECK(tourAt(TOUR_CHECKIN, 3));
  holdA(); turn(1); press(BTN_PUSH);
  CHECK(tourOver(TOUR_CHECKIN) && app_top() == scrCheckin && app_top()->tourState() == 0);
  press(BTN_B); run(2500);
  CHECK(checkinGet(day, c) && !ckHas(c, CK_CRAMPS) && !c.flow);
  checkinErase(day);

  // ---- out of the front door
  app_jump(0); app_push(scrOutdoor);
  CHECK(tourAt(TOUR_OUTDOORS, 0)); twist(-2);
  CHECK(tourAt(TOUR_OUTDOORS, 1)); press(BTN_PUSH);
  CHECK(tourOver(TOUR_OUTDOORS) && app_top() == scrCarnival);
  CHECK(tourAt(TOUR_CARNIVAL, 0)); press(BTN_B);
  CHECK(app_top()->tourState() == -1 && tourAt(TOUR_CARNIVAL, 1)); press(BTN_PUSH); run(100);
  CHECK(tourOver(TOUR_CARNIVAL) && app_top() != scrCarnival);
  app_jump(0); app_push(scrOutdoor); app_push(scrMarket);
  CHECK(tourAt(TOUR_MARKET, 0)); twist(3);
  CHECK(tourAt(TOUR_MARKET, 1)); press(BTN_PUSH); run(100);
  CHECK(app_top() == scrShelf && tourShowing());
  turn(2); run(60); shot("tour-15-02b"); press(BTN_PUSH);
  CHECK(tourAt(TOUR_MARKET, 2)); press(BTN_PUSH);
  CHECK(cartCount() == 1 && tourAt(TOUR_MARKET, 3)); press(BTN_B);
  CHECK(tourAt(TOUR_MARKET, 4)); press(BTN_PUSH);
  CHECK(app_top() == scrTill && walletCoins() == 51);   // (50, and the glass of water)
  press(BTN_A);
  CHECK(tourOver(TOUR_MARKET) && app_top() == scrMarket && cartCount() == 0 && walletCoins() == 51);

  // ---- decorating, the Attic, the list of them
  app_jump(1); app_push(scrDecorate);
  CHECK(tourAt(TOUR_DECORATE, 0)); twist(3);
  CHECK(tourAt(TOUR_DECORATE, 1)); press(BTN_PUSH);
  CHECK(tourOver(TOUR_DECORATE) && app_top() == scrDecorate);
  app_jump(0); app_push(scrSettings);
  CHECK(tourAt(TOUR_SETTINGS, 0)); twist(3);
  CHECK(tourAt(TOUR_SETTINGS, 1)); press(BTN_PUSH);
  CHECK(tourOver(TOUR_SETTINGS) && app_top() == scrSettings);
  app_push(scrTutorials); run(300); shot("tutorials");
  turn(1); press(BTN_PUSH);                      // the welcome again: from Home, no setup, no more money
  CHECK(tourAt(TOUR_WELCOME, 8));
  uint32_t had = walletCoins();
  press(BTN_PUSH); CHECK(tourAt(TOUR_WELCOME, 9)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_WELCOME, 10)); holdTurn(1); CHECK(tourAt(TOUR_WELCOME, 11)); press(BTN_A);
  CHECK(tourAt(TOUR_WELCOME, 12)); holdTurn(-1); CHECK(tourAt(TOUR_WELCOME, 13)); twist(4);
  CHECK(tourAt(TOUR_WELCOME, 14)); press(BTN_A); CHECK(tourAt(TOUR_WELCOME, 15)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_WELCOME, 16)); shot("tour-00-17-again"); press(BTN_PUSH);
  CHECK(tourOver(TOUR_WELCOME) && walletCoins() == had);
  app_jump(0); app_push(scrSettings); app_push(scrTutorials);

  // ---- books and music, from the test card
  emu.sdPath = "tests/sd";
  const char *why = tourReplay(TOUR_MYBOOKS);
  CHECK(!why && tourAt(TOUR_MYBOOKS, 0));
  int books = myBooksCount();
  CHECK(books >= 1);
  twist(1); twist(-1);
  CHECK(tourAt(TOUR_MYBOOKS, 2)); press(BTN_PUSH);
  CHECK(app_top() == scrMyBooks); longPress(); run(100); shot("tour-06-02b");
  CHECK(tourAt(TOUR_MYBOOKS, 3) && myBooksCount() == books);
  press(BTN_PUSH);
  CHECK(tourOver(TOUR_MYBOOKS) && app_top() == scrBrowse);
  CHECK(tourAt(TOUR_BROWSE, 0)); twist(5);
  for (int k = 1; k < 4; k++) { CHECK(tourAt(TOUR_BROWSE, k)); press(BTN_PUSH); }
  CHECK(tourAt(TOUR_BROWSE, 4)); press(BTN_B);
  CHECK(tourAt(TOUR_BROWSE, 5)); turn(-1);
  CHECK(tourAt(TOUR_BROWSE, 6)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_BROWSE, 7)); press(BTN_PUSH);
  CHECK(tourOver(TOUR_BROWSE) && app_top() == scrBrowse);
  CHECK(!tourReplay(TOUR_READER) && tourAt(TOUR_READER, 0));
  press(BTN_B); CHECK(tourAt(TOUR_READER, 1));
  press(BTN_A); CHECK(tourAt(TOUR_READER, 2)); turn(3); run(100); shot("tour-08-03b"); run(900);
  CHECK(tourAt(TOUR_READER, 3)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_READER, 4)); press(BTN_A);
  CHECK(tourAt(TOUR_READER, 5)); holdTurn(1); CHECK(app_top() == scrReader); holdTurn(-1);
  CHECK(tourOver(TOUR_READER) && app_top() == scrMyBooks);
  CHECK(!tourReplay(TOUR_JUKEBOX) && tourAt(TOUR_JUKEBOX, 0)); twist(3);
  CHECK(tourAt(TOUR_JUKEBOX, 1)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_JUKEBOX, 2)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_JUKEBOX, 3)); press(BTN_PUSH);
  CHECK(tourAt(TOUR_JUKEBOX, 4)); press(BTN_A); run(100); press(BTN_A); run(100);   // up to the top: no question now
  CHECK(tourAt(TOUR_JUKEBOX, 4) && app_top()->tourState() == 0); press(BTN_PUSH); run(100); press(BTN_PUSH); run(500);
  turn(1); run(300); turn(1); run(300); press(BTN_PUSH);
  CHECK(tourAt(TOUR_JUKEBOX, 5)); twist(3);
  CHECK(tourAt(TOUR_JUKEBOX, 6)); press(BTN_B);
  CHECK(tourAt(TOUR_JUKEBOX, 7)); press(BTN_A);
  CHECK(tourAt(TOUR_JUKEBOX, 8) && playerSong());
  shot("tour-09-skip");
  press(BTN_B); CHECK(tourAt(TOUR_JUKEBOX, 8) && app_top()->tourState() == 1);   // a short press isn't it: no menu
  std::string before = playerSong() ? playerSong()->id : "";
  holdB(); run(1200);
  CHECK(playerSong() && before != playerSong()->id);
  CHECK(tourAt(TOUR_JUKEBOX, 9)); longPress();
  run(1000);
  CHECK(tourOver(TOUR_JUKEBOX) && app_top() == scrMusic);
  playerStop();
  // an empty shelf: there's nothing to turn to yet
  emu.sdPath = "tests/none";
  CHECK(!tourReplay(TOUR_MYBOOKS) && tourAt(TOUR_MYBOOKS, 1) && !myBooksCount()); press(BTN_PUSH);
  CHECK(tourAt(TOUR_MYBOOKS, 3)); press(BTN_PUSH);
  CHECK(tourOver(TOUR_MYBOOKS));
  // nothing to show: it says why
  app_jump(0); app_push(scrSettings); app_push(scrTutorials);
  CHECK(tourReplay(TOUR_JUKEBOX) && tourReplay(TOUR_READER) && tourReplay(TOUR_BROWSE) && app_top() == scrTutorials);
  emu.sdPath = "sdcard";
  for (int i = 0; i < TOUR_COUNT; i++) CHECK(tourSeen(i));

  // ---- the welcome skipped in the middle of setup: setup goes on without him, the money still comes
  emuClearStore();
  hal_rtc_write(DateTime{2026, 12, 25, 9, 0, 0});
  app_setup(); run(200);
  CHECK(tourAt(TOUR_WELCOME, 0));
  holdA(); turn(1); press(BTN_PUSH);
  CHECK(tourNow() == -1 && app_top() == scrSetup);
  onboard(); run(300);
  CHECK(app_top() == scrHome && walletCoins() == 50);
  // a pet from before the tours: none of them
  emuClearStore();
  tourAuto = false;
  app_setup(); onboard();
  hal_save("tours", "", 0);
  tourAuto = true;
  app_setup(); run(200);
  app_jump(0); habitRoomOpen(habitRoomSlotOf(0)); run(1000);
  CHECK(!tourAutoOn() && tourNow() == -1 && walletCoins() == 0);
  tourSetAuto(true);                             // unless they are switched on in the Attic
  CHECK(tourAt(TOUR_KITCHEN, 0) && walletCoins() == 0);
  tourSleep();
  tourAuto = false;
  app_home(); run(50);
}

// What Ber found testing on the board: the screen going out as the focus timer paused, no way out of the jukebox
static void testBoardFinds() {
  emu = EmuState();
  emu.manualTime = true;
  emu.rtcFixed = true;
  emu.sdPath = "tests/sd";
  emuClearStore();
  hal_rtc_write(DateTime{2026, 12, 25, 9, 0, 0});
  app_setup(); onboard();
  emu.creep = true;                              // time passes while the app works, as it does on the board
  app_home(); run(50);
  app_push(scrFocus); run(50);
  press(BTN_PUSH); run(1000);
  CHECK(app_top()->tourState() == 1);
  press(BTN_PUSH); run(100);
  CHECK(!app_asleep() && app_top() == scrFocus && app_top()->tourState() == 2);
  longPress(); run(200);
  CHECK(!app_asleep() && app_top() == scrFocus);
  emu.creep = false;
  // the jukebox: from a song's record, A asks; no, then yes
  app_home(); app_push(scrLibrary); app_push(scrMusic); run(500);
  if (app_top()->tourState() != 0) longPress(), run(1000);
  while (app_top()->tourSel() > 0) { press(BTN_A); run(50); }
  press(BTN_A); run(50);
  CHECK(app_top() == scrMusic && app_top()->tourState() == 5);   // the top of the cards: asks
  shot("29y-leave");
  press(BTN_A); run(50);
  CHECK(app_top()->tourState() == 0);
  press(BTN_PUSH); run(50); press(BTN_PUSH); run(50); press(BTN_PUSH); run(1500);   // a playlist, play all
  CHECK(playerActive() && app_top()->tourState() == 1);
  shot("29z-record");
  press(BTN_B); run(50); CHECK(app_top()->tourState() == 3);
  press(BTN_A); run(50); CHECK(app_top()->tourState() == 1);     // the menu closes,
  press(BTN_A); run(50); CHECK(app_top()->tourState() == 5);     // then it asks
  shot("29y-leave-on");
  press(BTN_PUSH); run(100);
  CHECK(app_top() == scrLibrary && !playerActive());
  // hold + turn back leaves too, at once; the other way, or not far enough, doesn't
  app_push(scrMusic); run(800);
  zoom(1); CHECK(app_top() == scrMusic);
  emu.buttons |= BTN_PUSH; run(60); emu.clicks -= 2; run(40); emu.buttons &= ~BTN_PUSH; run(60);
  CHECK(app_top() == scrMusic);
  zoom(-1); CHECK(app_top() == scrLibrary);
  playerStop();
  app_home(); run(50);
}

int main(int argc, char **argv) {
  tourAuto = false;   // no tours of their own accord: testTours turns them on
  if (argc > 1) shots = argv[1];
  bool films = argc > 2 && !strcmp(argv[2], "films");
  testCalendar();
  testDecoder();
  testSprite();
  testPet();
  testHabits();
  testSetup();
  testApp();
  testRooms();
  testBedAndFocus();
  testRoom();
  testHomeWithPet();
  testZoomSteps();
  testRoomZoom();
  testCheckinLogic();
  testCycleScore();
  testBestiary();
  testBestiaryScreens();
  testLibraryDen();
  testNet();
  testMusic();
  testSounds();
  testBgm();
  testFonts();
  testBook();
  testReader();
  testReaderMenu();
  testReaderWords();
  testMyBooks();
  testBrowse();
  testBorrow();
  testReading();
  testBookSync();
  testBooksSettings();
  testReaderTimeout();
  testEmoji();
  testMusicSync();
  testNightlyScreenOff();
  testCheckinScreens();
  testCarnival();
  testItems();
  testWallet();
  testFreshStart();
  testTextBox();
  testCheckinImport();
  testBatLog();
  testTours();
  testBoardFinds();
  testRoomFit();
  testParade();
  testMakeRoom();
  if (films) testFilms();
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
