// Ber's ESP32 Tama -- main sketch for the Waveshare ESP32-S3-LCD-2.
//
// The app (app.cpp, screens.cpp, ...) is plain C++ and also runs in the desktop
// emulator (tools/emu/tama). Only hw_esp32.cpp and this file are board-specific.
//
// Build: arduino-cli compile -b esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,CDCOnBoot=cdc,PartitionScheme=app3M_fat9M_16MB firmware/tama
// Serial (115200): type "help".
#include "app.h"
#include "settings.h"
#include "pet.h"
#include "habits.h"
#include "checkin_ui.h"
#include "batlog.h"
void hw_nap(uint32_t seconds);
void hw_nap_last();
#include "games.h"
#include "wallet.h"
#include "screens.h"
#include "reader.h"
#include "library.h"
#include "market.h"
#include "items.h"
#include "net.h"
#include "weather_fx.h"
#include "music.h"
#include "musicsync.h"

static String cmd;

static void help() {
  Serial.println(
      "Commands:\n"
      "  cw | ccw | click | a | b | zin | zout   pretend to use the controls\n"
      "  zs+ | zs- | zend                       a click of hold + turn, and letting go\n"
      "  time YYYY-MM-DD HH:MM:SS                set the clock\n"
      "  sleep                                   screen off now\n"
      "  nap N                                   really sleep N seconds, even on USB, and report\n"
      "  batlog | batlog clear                   the battery's diary, an hour a line\n"
      "  pet | pet day N | pet new | name X      the pet\n"
      "  mood NAME | mood none                   happy sad angry anxious calm excited tired bored\n"
      "                                          grateful stressed loved meh\n"
      "  bed MINUTES | wake                      put the pet to bed / wake it\n"
      "  habits | log HABIT | undo               today's habits; log one (water food coffee teeth\n"
      "                                          shower tidy focus entertainment); undo the last\n"
      "  ckclear                                 forget today's check-in\n"
      "  ckdel DATE                              forget one day's check-in (2026-12-21)\n"
      "  cklist                                  the days checked in (dates only)\n"
      "  ckin DATE FLOW DISCHARGE ITEMS          add a day from another app (checkin_import.py)\n"
      "  carnival | play maths|dino|clock        go outdoors / straight to a game\n"
      "  fonts                                   the e-reader's font test (rotate, click, long click, B)\n"
      "  read ID                                 open /books/lib/ID.tbk in the reader\n"
      "  books | browse                          My Books (the books on the card) / the library's catalog\n"
      "  booksync                                the books part of the nightly sync (progress, catalog, dictionary)\n"
      "  market | wardrobe | decorate            open the Market, the wardrobe, Decorate\n"
      "  itemsclear                              own nothing again (coins kept)\n"
      "  coins N                                 add N coins (or take, with -N)\n"
      "  long                                    pretend to long-click the knob\n"
      "  wifi | sync                             the network and weather; sync now\n"
      "  wifi set NETWORK|PASSWORD | wifi forget save (password not echoed) or forget a network\n"
      "  weather KIND | weather real             show clear partly cloudy fog drizzle rain snow storm\n"
      "  music | listen N | pause | next | prev | stop | vol N   music (N: playlist number)\n"
      "  msync | msync check | msync now | msync on|off | msync url U | msync battery N   the music sync\n"
      "  msync verify | msync verify crc         check the card's songs: there and the right size (and CRC)\n"
      "  LS                                      list the sprites on the card\n"
      "  state                                   what is on screen, settings, battery\n"
      "  SHOT                                    send the screen as raw pixels (tools/remote/screen.py)");
}

bool sdSerialCommand(const String &line);  // PUT / LS, in hw_esp32.cpp

// Screenshot for remote viewing: "SHOT W H" then W*H RGB565 pixels (little-endian), then "DONE".
static bool screenshot(const String &s) {
  if (s != "SHOT") return false;
  Canvas &g = hal_canvas();
  int w = g.width(), h = g.height();
  Serial.printf("SHOT %d %d\n", w, h);
  Serial.write((const uint8_t *)g.getFramebuffer(), (size_t)w * h * 2);
  Serial.println("DONE");
  return true;
}

static void handle(String s) {
  s.trim();
  if (!s.length()) return;
  if (sdSerialCommand(s)) return;  // file upload: answered quietly, the host parses it
  if (screenshot(s)) return;
  if (s.startsWith("wifi set ")) Serial.println("> wifi set (hidden)");   // never echo a password
  else Serial.printf("> %s\n", s.c_str());
  static const struct { const char *name; Ev ev; } evs[] = {
      {"cw", EV_CW}, {"ccw", EV_CCW}, {"click", EV_CLICK}, {"a", EV_A},
      {"b", EV_B},   {"zin", EV_ZOOM_IN}, {"zout", EV_ZOOM_OUT}, {"long", EV_LONG_CLICK},
      {"zs+", EV_ZOOM_STEP_IN}, {"zs-", EV_ZOOM_STEP_OUT}, {"zend", EV_ZOOM_END}};
  for (auto &e : evs)
    if (s == e.name) { app_inject(e.ev); return; }
  if (s == "pet") {
    Serial.printf("[pet] %s, a %s (#%d), %s, day %d of %d, mood %s%s, pet number %d, sprite %s\n", petName(),
                  petSpeciesName(), petSpecies(), STAGE_NAMES[petStage()], petDay(), CYCLE_DAYS,
                  petMood() == MOOD_NONE ? "none" : MOOD_NAMES[petMood()], petAsleep() ? ", asleep" : "",
                  petCycles(), petSprite().loaded ? "loaded" : "MISSING");
    Serial.printf("[pet] awake %02d:%02d-%02d:%02d (from %d nights)\n", petWakeMinute() / 60, petWakeMinute() % 60,
                  petSleepMinute() / 60, petSleepMinute() % 60, petSchedule().n);
  } else if (s.startsWith("pet day ")) {
    petJumpToDay(s.substring(8).toInt(), app_now());
    app_time_changed();
  } else if (s == "pet new") {
    petNewCycle(app_now());
    app_time_changed();
  } else if (s.startsWith("mood ")) {
    for (int m = 0; m < MOOD_COUNT; m++)
      if (s.substring(5) == MOOD_NAMES[m]) petLogMood((PetMood)m);
    if (s == "mood none") petLogMood(MOOD_NONE);
    app_dirty();
  } else if (s == "ckclear") {   // forget today's check-in
    if (checkinTodayDay() >= 0) checkinErase(checkinTodayDay());
    Serial.println("[checkin] today's check-in cleared");
    app_dirty();
  } else if (s.startsWith("ckdel ")) {   // forget one day's check-in
    int y, mo, d;
    CheckIn c;
    if (sscanf(s.c_str() + 6, "%d-%d-%d", &y, &mo, &d) == 3 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31 &&
        checkinGet(dayNumber(y, mo, d), c)) {
      checkinErase(dayNumber(y, mo, d));
      Serial.printf("[checkin] %04d-%02d-%02d forgotten\n", y, mo, d);
    } else Serial.println("[checkin] no check-in that day");
    app_dirty();
  } else if (s == "cklist") {   // which days are checked in: only the dates, never what was said
    int n = 0;
    CheckIn c;
    for (int32_t day = dayNumber(2020, 1, 1); app_time_ok() && day <= tamaDay(app_now()); day++)
      if (checkinGet(day, c)) { DateTime t = dtFromSecs((uint32_t)day * 86400UL); Serial.printf("[checkin] %04d-%02d-%02d\n", t.y, t.mo, t.d); n++; }
    Serial.printf("[checkin] %d days\n", n);
  } else if (s.startsWith("ckin ")) {   // one day from another app (tools/remote/checkin_import.py)
    int r = app_time_ok() ? checkinImportLine(s.c_str() + 5, tamaDay(app_now())) : -1;
    Serial.printf("[ckin] %s\n", r < 0 ? "refused" : r == 0 ? "nothing new" : r == 1 ? "new day" : "added to");
    app_dirty();
  } else if (s.startsWith("name ")) {
    petSetName(s.substring(5).c_str());
    app_dirty();
  } else if (s.startsWith("bed ")) {
    petPutToBed(app_now(), s.substring(4).toInt());
    app_dirty();
  } else if (s.startsWith("play ")) {   // straight to a game's start screen
    String n = s.substring(5);
    GameID g = n == "dino" ? G_DINO : n == "clock" ? G_CLOCK : G_MATHS;
    app_home();
    carnivalPlay(g);
  } else if (s.startsWith("read ")) {   // open a book on the card: read <id>
    app_home();
    if (!readerOpen(s.substring(5).c_str())) Serial.println("[reader] no such book in /books/lib");
  } else if (s == "books") {   // Library > Books
    app_home();
    myBooksOpen();
  } else if (s == "booksync") {   // the books part of the nightly sync, now
    auto progress = [](uint32_t done, uint32_t total) {
      static uint32_t lastAt = 0;
      if (millis() - lastAt > 2000) { lastAt = millis(); Serial.printf("[library] %u / %u KB\n", (unsigned)(done >> 10), (unsigned)(total >> 10)); }
      return Serial.available() == 0;   // typing anything stops it
    };
    libSync(hal_charging(), progress);
  } else if (s == "browse") {   // the library's catalog
    app_home();
    myBooksOpen();
    browseOpen();
  } else if (s == "fonts") {   // the e-reader's font test (docs/ereader.md)
    app_home();
    app_push(scrFontTest);
  } else if (s == "carnival") {
    app_home();
    app_push(scrOutdoor);
  } else if (s == "market" || s == "wardrobe" || s == "decorate") {
    app_home();
    app_push(s == "market" ? scrMarket : s == "wardrobe" ? scrWardrobe : scrDecorate);
  } else if (s == "itemsclear") {   // owns nothing again (coins are kept)
    itemsReset();
  } else if (s.startsWith("coins ")) {   // add (or take, with -) coins
    long n = s.substring(6).toInt();
    if (n > 0) walletEarn(n, "serial");
    else if (n < 0) walletSpend(-n < (long)walletCoins() ? -n : walletCoins(), "serial");
    Serial.printf("[coins] %lu\n", (unsigned long)walletCoins());
    app_dirty();
  } else if (s == "habits") {
    for (int i = 0; i < HABIT_COUNT; i++) {
      const HabitConfig &c = habitConfig((HabitID)i);
      Serial.printf("[habit] %-13s %s today %u / %u%s\n", HABIT_NAMES[i], c.enabled ? "on " : "off",
                    habitToday((HabitID)i), c.goal, habitDue((HabitID)i) ? "  DUE" : "");
    }
    HabitID top = habitTopNeed();
    Serial.printf("[habit] top need: %s%s%s\n", top == HABIT_NONE ? "none" : HABIT_NAMES[top],
                  habitSmelly() ? ", smelly" : "", habitMessy() ? ", messy" : "");
  } else if (s.startsWith("log ")) {
    String w = s.substring(4);
    for (int i = 0; i < HABIT_COUNT; i++) {
      String n = HABIT_NAMES[i];
      n.toLowerCase();
      if (w == n) habitLog((HabitID)i, app_now());
    }
    app_time_changed();
  } else if (s == "undo") {
    Serial.println(habitUndo() ? "[habit] undone" : "[habit] nothing to undo");
    app_time_changed();
  } else if (s == "wake") {
    petWake(app_now());
    app_dirty();
  } else if (s == "help") help();
  else if (s == "sleep") app_sleep_now();
  else if (s == "mem") {
    Serial.printf("[mem] PSRAM %u KB free, %u in one piece; internal %u KB free, %u in one piece, lowest %u\n",
                  (unsigned)(ESP.getFreePsram() >> 10), (unsigned)(hal_big_largest() >> 10),
                  (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >> 10), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) >> 10),
                  (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) >> 10));
  }
  else if (s == "batlog") batLogPrint();
  else if (s == "batlog clear") { batLogClear(); Serial.println("[bat] cleared"); }
  else if (s == "nap") hw_nap_last();
  else if (s.startsWith("nap ")) { app_sleep_now(); hw_nap((uint32_t)constrain(s.substring(4).toInt(), 1, 120)); }
  else if (s == "state") {
    char tm[24] = "not set";
    if (app_time_ok()) dtFormatTime(app_now(), true, tm, sizeof tm, true);
    Serial.printf("[state] screen %s (depth %d)%s, time %s, battery %d%% (%d mV)\n", app_top()->title,
                  app_depth(), app_asleep() ? ", ASLEEP" : "", tm, hal_battery_pct(), hal_battery_mv());
    Serial.printf("[state] brightness %d%%, screen off %s, B = %s, %s clock\n", settings.brightness,
                  SLEEP_NAMES[settings.sleepIdx], B_ACTION_NAMES[settings.bAction], settings.clock24 ? "24 h" : "12 h");
  } else if (s.startsWith("time ")) {
    int y, mo, d, h, mi, sec;
    if (sscanf(s.c_str() + 5, "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &sec) == 6) {
      DateTime t = {(int16_t)y, (int8_t)mo, (int8_t)d, (int8_t)h, (int8_t)mi, (int8_t)sec};
      if (dtValid(t) && hal_rtc_write(t)) { app_time_changed(); Serial.println("[clock] set"); }
      else Serial.println("[clock] not a valid time, or the clock chip didn't answer");
    } else Serial.println("format: time 2026-12-07 14:30:00");
  } else if (s == "music") {
    if (!musicPlaylistCount()) musicLoad();
    for (int i = 0; i < musicPlaylistCount(); i++) Serial.printf("  %d  %s (%d)\n", i, musicPlaylist(i).name, musicPlaylist(i).count);
    const Song *so = playerSong();
    Serial.printf("[music] %s%s, %u ms in, volume %d, %u underruns %s\n", so ? so->title : "nothing",
                  so ? (playerPlaying() ? " playing" : " paused") : "", (unsigned)playerPosMs(), playerVolume(),
                  (unsigned)playerUnderruns(), playerError());
    Serial.printf("[music] %d artists, %d albums; %u KB of PSRAM free\n", musicArtistCount(), musicAlbumCount(),
                  (unsigned)(ESP.getFreePsram() / 1024));
  } else if (s.startsWith("listen ")) {
    if (!musicPlaylistCount()) musicLoad();
    playerStart(s.substring(7).toInt(), 0, false);
    if (playerActive() && app_top() != scrNowPlaying) app_push(scrNowPlaying);
    Serial.printf("[music] %s\n", playerSong() ? playerSong()->title : playerError());
  } else if (s == "pause") playerToggle();
  else if (s == "next") playerNext();
  else if (s == "prev") playerPrev();
  else if (s == "stop") playerStop();
  else if (s.startsWith("vol ")) playerSetVolume(s.substring(4).toInt());
  else if (s == "wifi") {
    const NetState &n = netState();
    Serial.printf("[net] network %s, %s, %d.%d F, code %d, sunrise %02d:%02d sunset %02d:%02d, UTC%+ld h\n",
                  netHasWifi() ? netSsid() : "(none)", n.haveLocation ? n.city : "(nowhere yet)", n.tempF10 / 10,
                  abs(n.tempF10) % 10, n.wxCode, n.sunriseMin / 60, n.sunriseMin % 60, n.sunsetMin / 60, n.sunsetMin % 60,
                  (long)(n.tzOffset / 3600));
    Serial.printf("[net] showing: %s\n", weatherName(weatherNow()));
  } else if (s.startsWith("wifi set ")) {   // wifi set NETWORK|PASSWORD: save a network from the serial line
    String a = s.substring(9);
    int bar = a.indexOf('|');
    String ssid = bar < 0 ? a : a.substring(0, bar), pass = bar < 0 ? String("") : a.substring(bar + 1);
    if (!ssid.length() || ssid.length() > 32 || pass.length() > 63) Serial.println("[net] use: wifi set NETWORK|PASSWORD");
    else {
      netSetWifi(ssid.c_str(), pass.c_str());
      bool ok = netTryJoin(ssid.c_str(), pass.c_str());
      Serial.printf("[net] saved \"%s\"; joining %s\n", ssid.c_str(), ok ? "worked" : "failed");
    }
  } else if (s.startsWith("ls ")) {   // ls PATH [N]: a folder on the card
    String a = s.substring(3);
    int sp = a.indexOf(' ');
    hal_ls(sp < 0 ? a.c_str() : a.substring(0, sp).c_str(), sp < 0 ? 20 : a.substring(sp + 1).toInt());
  } else if (s == "wifi forget") {
    netForget();
    Serial.println("[net] network forgotten");
  } else if (s == "msync" || s.startsWith("msync ")) {
    String a = s.length() > 6 ? s.substring(6) : String("");
    auto progress = [](const char *what, uint64_t done, uint64_t total) {
      static uint32_t lastAt = 0;
      if (millis() - lastAt > 2000) {
        lastAt = millis();
        if (total > 100000) Serial.printf("[msync] %s %u / %u MB\n", what, (unsigned)(done >> 20), (unsigned)(total >> 20));
        else Serial.printf("[msync] %s %u / %u\n", what, (unsigned)done, (unsigned)total);
      }
      return Serial.available() == 0;   // typing anything stops it
    };
    if (a == "check") musicSyncRun(true, app_now(), progress);
    else if (a == "now") musicSyncRun(false, app_now(), progress);
    else if (a == "on" || a == "off") musicSyncSetNightly(a == "on");
    else if (a.startsWith("url ")) musicSyncSetUrl(a.substring(4).c_str());
    else if (a.startsWith("battery ")) musicSyncSetMinBattery(a.substring(8).toInt());
    else if (a == "verify" || a == "verify crc") { musicSyncVerify(a == "verify crc", progress); return; }
    const MusicSyncCfg &c = musicSyncCfg();
    const MusicSyncReport &r = musicSyncLast();
    Serial.printf("[msync] nightly %s, %s, battery >= %d%% unless charging\n", c.nightly ? "on" : "off", c.url, c.minBattery);
    Serial.printf("[msync] last: %s; server v%d, card v%d; %d to get (%u MB), %d to delete; got %d, %d failed\n",
                  musicSyncResultText(r.result), (int)r.serverVersion, (int)r.cardVersion, (int)r.toGet,
                  (unsigned)(r.bytesToGet >> 20), (int)r.toDelete, (int)r.got, (int)r.failed);
  } else if (s == "sync") {
    bool set = false;
    SyncResult r = netSync(app_now(), app_time_ok(), set);
    if (set) app_time_changed();
    Serial.printf("[net] %s%s\n", syncResultText(r), set ? " (clock set)" : "");
  } else if (s.startsWith("weather ")) {
    String k = s.substring(8);
    int found = k == "real" ? -1 : -2;
    for (int i = 0; i < WX_COUNT && found == -2; i++) {
      String nm = weatherName((WeatherKind)i);
      nm.toLowerCase();
      if (nm.startsWith(k)) found = i;
    }
    if (found == -2) Serial.println("weather: clear partly cloudy fog drizzle rain snow storm, or real");
    else { weatherForce(found); app_dirty(); Serial.printf("[net] showing %s\n", weatherName(weatherNow())); }
  } else Serial.println("unknown command; type help");
}

void setup() {
  app_setup();
  help();
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { handle(cmd); cmd = ""; }
    else if (c != '\r' && cmd.length() < 80) cmd += c;
  }
  app_loop();
  delay(5);
}
