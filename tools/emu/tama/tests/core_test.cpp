// Headless test of the step-2 core: no window, no board. Time only moves when
// the test says so. Pass a folder to also get a PNG of each screen.
//
//   bash tools/emu/tama/build.sh test        (builds and runs this)
#include <cstdio>
#include <cstring>
#include <string>
#include "app.h"
#include "emu_hal.h"
#include "input.h"
#include "screens.h"
#include "settings.h"
#include "pet.h"
#include "sprite.h"
#include <vector>
#include <cstdlib>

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
static void press(uint8_t bit) { emu.buttons |= bit; run(60); emu.buttons &= ~bit; run(60); }
static void turn(int n) { emu.clicks += n; run(20); }
static void zoom(int n) {  // hold the click and turn n zoom steps (4 clicks each)
  emu.buttons |= BTN_PUSH; run(60);
  emu.clicks += n * InputDecoder::ZOOM_CLICKS; run(40);
  emu.buttons &= ~BTN_PUSH; run(60);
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

static void testDecoder() {
  InputDecoder in;
  uint32_t t = 0;
  in.update(t, 0, BTN_A);  t += 5;  in.update(t, 0, 0);     // a 5 ms blip: bounce, ignored
  t += 100; in.update(t, 0, 0);
  CHECK(in.next() == EV_NONE);
  in.update(t, 0, BTN_PUSH); t += 25; in.update(t, 0, BTN_PUSH);   // held...
  CHECK(in.next() == EV_NONE);                                     // ...no click yet
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_CLICK);                                    // click on release
  in.update(t, 0, BTN_PUSH); t += 25; in.update(t, 3, BTN_PUSH);   // hold + a 3-click nudge
  CHECK(in.next() == EV_NONE);                                     // not enough to zoom
  in.update(t, -1, BTN_PUSH); in.update(t, 3, BTN_PUSH);           // turning back starts over...
  CHECK(in.next() == EV_NONE);
  in.update(t, 1, BTN_PUSH);                                       // ...so the 4th click this way zooms
  CHECK(in.next() == EV_ZOOM_IN);
  in.update(t, 8, BTN_PUSH);                                       // 8 more = two more steps
  CHECK(in.next() == EV_ZOOM_IN);
  CHECK(in.next() == EV_ZOOM_IN);
  CHECK(in.next() == EV_NONE);
  t += 25; in.update(t, 0, 0); t += 25; in.update(t, 0, 0);
  CHECK(in.next() == EV_NONE);                                     // and no click after zooming
  in.update(t, -1, 0);
  CHECK(in.next() == EV_CCW);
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
  run(50);
  CHECK(app_top() == scrHome);
  CHECK(emu.backlight == settingsBacklight());
  CHECK(app_time_ok() && app_now().h == 9 && app_now().mi == 41);
  shot("1-home");

  // Settings: click opens it, brightness down one step, A twice comes back
  press(BTN_PUSH);
  CHECK(app_top() == scrSettings);
  shot("2-settings");
  press(BTN_PUSH);                 // edit brightness
  turn(-1);
  CHECK(settings.brightness == 70);
  CHECK(emu.backlight == settingsBacklight());   // applied straight away
  shot("3-settings-editing");
  press(BTN_A);                    // done editing
  CHECK(app_top() == scrSettings);
  press(BTN_A);                    // back to Home
  CHECK(app_top() == scrHome);
  Settings copy = settings;        // it was saved: loading gives the same back
  settingsLoad();
  CHECK(settings.brightness == 70 && !memcmp(&copy, &settings, sizeof copy));

  // Zoom: in to Mood, out past Home to the floor plan, A goes home
  zoom(+1);
  CHECK(app_top() == scrMood);
  shot("4-mood");
  zoom(-2);
  CHECK(app_top() == scrFloorPlan);
  shot("5-floorplan");
  zoom(-1);
  CHECK(app_top() == scrFloorPlan);   // already the furthest out
  press(BTN_A);
  CHECK(app_top() == scrHome);

  // Zoom is only at the bottom of the stack
  press(BTN_PUSH);
  zoom(+1);
  CHECK(app_top() == scrSettings);
  press(BTN_A);

  // Set the clock: Settings > Date & time, year +1, then click through to save
  press(BTN_PUSH);
  turn(4);                         // down to "Date & time"
  press(BTN_PUSH);
  CHECK(app_top() == scrSetClock);
  turn(1);                         // 2027
  shot("6-set-clock");
  for (int i = 0; i < 5; i++) press(BTN_PUSH);
  CHECK(app_top() == scrSettings);
  run(1100);
  CHECK(app_now().y == 2027 && app_now().mo == 12 && app_now().d == 7 && app_now().h == 9);
  press(BTN_A);

  // Screen sleep after 30 s idle; the press that wakes it does nothing else
  CHECK(app_top() == scrHome && !app_asleep());
  run(29000);
  CHECK(!app_asleep());
  run(1500);
  CHECK(app_asleep() && emu.backlight == 0);
  press(BTN_PUSH);                 // would open Settings if it weren't waking
  run(300);
  CHECK(!app_asleep() && app_top() == scrHome);
  CHECK(emu.backlight == settingsBacklight());

  // Any input wakes to Home, even from deep in a menu
  press(BTN_PUSH); turn(4); press(BTN_PUSH);
  CHECK(app_top() == scrSetClock);
  run(31000);
  CHECK(app_asleep());
  turn(1);
  run(300);
  CHECK(!app_asleep() && app_top() == scrHome && app_depth() == 1);

  // B = "Screen off" by default; holding B doesn't wake it straight back up
  emu.buttons |= BTN_B; run(200);
  CHECK(app_asleep());
  run(500);
  CHECK(app_asleep());
  emu.buttons &= ~BTN_B; run(500);
  CHECK(app_asleep());
  press(BTN_A); run(300);
  CHECK(!app_asleep());

  // The focus timer (later) will block sleep
  app_block_sleep(true);
  run(40000);
  CHECK(!app_asleep());
  app_block_sleep(false);
  run(31000);
  CHECK(app_asleep());
  press(BTN_A); run(300);

  // B can be set to open Settings instead
  press(BTN_PUSH); turn(2); press(BTN_PUSH); turn(1); press(BTN_PUSH);
  CHECK(settings.bAction == B_SETTINGS);
  press(BTN_A);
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
  // the real card, if this computer has the sprites unpacked
  emu.sdPath = "sdcard";
  if (hal_sd_ok()) {
    CHECK(s.load(1, 0) && s.dex == 1 && s.stage == 0 && s.has(ACT_SLEEP) && s.has(ACT_HAPPY));
    CHECK(s.load(325, 2) && s.dex == 325);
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
  CHECK(!petAsleep());
  t.h = 23; petUpdate(t, true); CHECK(petAsleep());
  t.h = 6;  petUpdate(t, true); CHECK(petAsleep());
  t.h = 7;  petUpdate(t, true); CHECK(!petAsleep());

  // the stages follow the calendar, across a month end
  auto at = [&](int y, int m, int d) { t.y = y; t.mo = m; t.d = d; petUpdate(t, true); };
  at(2026, 12, 16); CHECK(petDay() == 10 && petStage() == 0);
  at(2026, 12, 17); CHECK(petDay() == 11 && petStage() == 1);
  at(2026, 12, 27); CHECK(petDay() == 21 && petStage() == 2);
  at(2027, 1, 5);   CHECK(petDay() == 30 && petStage() == 2 && petSpecies() == first);
  at(2027, 1, 6);   // day 31: moves out, the next one hatches today
  CHECK(petDay() == 1 && petSpecies() != first && petCycles() == 2);

  // saved and loaded back
  int second = petSpecies();
  petBegin();
  petUpdate(t, true);
  CHECK(petSpecies() == second && petDay() == 1 && petCycles() == 2 && petRaised(first));

  // a new animal every time until every one has been raised
  bool seen[SPECIES_COUNT + 1] = {};
  seen[first] = seen[second] = true;
  bool repeat = false;
  for (int i = 2; i < SPECIES_COUNT; i++) {
    petNewCycle(t);
    if (seen[petSpecies()]) repeat = true;
    seen[petSpecies()] = true;
  }
  CHECK(!repeat);
  petNewCycle(t);                               // all 325 raised: the list starts over
  CHECK(petAlive() && petSpecies() >= 1);

  // the clock going backwards doesn't break the day count
  petJumpToDay(5, t);
  at(2027, 1, 1);
  CHECK(petDay() == 1);
}

// With the real sprites (if unpacked here): the pet on Home, for the screenshots.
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
  run(3000);
  CHECK(petAlive() && petSprite().loaded && app_top() == scrHome);
  shot("8-home-cub");
  petJumpToDay(14, app_now()); app_time_changed(); run(3000);
  CHECK(petStage() == 1 && petSprite().stage == 1);
  shot("9-home-juvenile");
  petJumpToDay(25, app_now()); app_time_changed(); petSetMood(MOOD_HAPPY); run(1500);
  CHECK(petStage() == 2 && petSprite().stage == 2);
  shot("10-home-adult-happy");
  petSetMood(MOOD_FINE);
}

int main(int argc, char **argv) {
  if (argc > 1) shots = argv[1];
  testCalendar();
  testDecoder();
  testSprite();
  testPet();
  testApp();
  testHomeWithPet();
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
