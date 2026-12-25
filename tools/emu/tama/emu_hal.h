// What the emulator window and the tests use to drive the desktop HAL.
#pragma once
#include <stdint.h>
#include <string>
#include <map>
#include <vector>
#include <functional>

struct EmuState {
  int clicks = 0;               // knob clicks waiting to be read (+ = clockwise)
  uint8_t buttons = 0;          // BTN_* bits held
  uint8_t backlight = 0;        // what the app last set
  bool frameReady = false;      // hal_present() was called
  int batteryPct = 87;
  bool lowMemory = false;       // tests: the next big buffer doesn't fit until hal_low_memory frees something
  size_t bigLargest = 8u << 20; // what hal_big_largest() says
  bool charging = false;
  bool manualTime = false;      // tests: time only moves with emuAdvance()
  uint32_t manualMs = 0;
  bool creep = false;           // tests: every look at the clock takes a millisecond, as work does on the board
  long long rtcOffset = 0;      // seconds added to the PC's clock (set by "Date & time")
  int restarts = 0;             // hal_restart calls (a fresh start)
  bool rtcFixed = false;        // tests: the clock reads rtcFixedTime + manualMs/1000
  long long rtcFixedTime = 0;   // seconds since 2000-01-01, local
  std::string storePath;        // where saved records live; empty = memory only
  std::string sdPath;           // the folder standing in for the SD card; empty = no card
  uint32_t seed = 12345;        // hal_random
  // pretend Wi-Fi: these networks are around; joining needs the password listed (none = refused)
  std::vector<std::pair<std::string, int>> wifiAps = {{"Ber's Wi-Fi", -48}, {"Neighbours", -71}, {"Cafe Free", -80}};
  std::map<std::string, std::string> wifiPasswords = {{"Ber's Wi-Fi", "tama1234"}, {"Cafe Free", ""}};
  bool wifiOn = false;
  std::string wifiJoined;       // the network joined, "" = none
  int wifiConnects = 0;         // tests: how many times it tried to join
  // GET replies by URL prefix (the longest that matches); "" = fails
  std::map<std::string, std::string> http = {
      {"http://ip-api.com/json", "{\"status\":\"success\",\"city\":\"Portland\",\"lat\":45.52,\"lon\":-122.68,\"offset\":-28800}"},
      {"https://api.open-meteo.com/v1/forecast",
       "{\"latitude\":45.52,\"current\":{\"time\":\"2026-12-10T12:00\",\"temperature_2m\":47.3,\"weather_code\":61,\"is_day\":1},"
       "\"daily\":{\"sunrise\":[\"2026-12-10T07:43\"],\"sunset\":[\"2026-12-10T16:28\"]}}"}};
  std::vector<std::string> httpLog;   // tests: every URL asked for
  // tests: a pretend server's POSTs (url, body, reply) -> HTTP status; none: they can't connect
  std::function<int(const std::string &, const std::string &, std::string &)> httpPost;
  std::vector<std::string> postLog;   // tests: "url body" of each POST
  // A pretend music server: URLs under serveUrl are files under serveDir (downloads, spec 20.4)
  std::string serveUrl, serveDir;
  std::string httpCutUrl;             // tests: the next download whose URL ends like this breaks off...
  long httpCutAfter = -1;             // ...after this many bytes (once)
  std::vector<std::string> http404;   // tests: URLs ending like this answer 404
  std::vector<std::pair<std::string, uint32_t>> httpOpens;   // tests: each download and the byte it asked from
  // sound: in tests (manual time) emuAdvance pulls the samples; the window plays them through SDL
  bool audioOn = false;
  bool audioRealtime = false;   // the window: SDL's thread pulls them
  uint64_t audioFrames = 0;     // frames the app gave (not silence)
  int audioPeak = 0;            // the loudest sample since the test last cleared it
  long long ntpUtc = -1;        // seconds since 2000 UTC the internet says; -1: the PC's own clock; 0: no answer
};
extern EmuState emu;

void emuAdvance(uint32_t ms);   // manual time only
int emuAudioPull(int16_t *lr, int n);   // the window's audio callback: n frames, silence when off
bool emuSavePng(const char *path);  // the canvas as a PNG
void emuClearStore();
