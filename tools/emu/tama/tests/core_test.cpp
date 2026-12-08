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

int main(int argc, char **argv) {
  if (argc > 1) shots = argv[1];
  testCalendar();
  testDecoder();
  testApp();
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0;
}
