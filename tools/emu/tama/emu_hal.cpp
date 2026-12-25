// The desktop HAL: the app's hardware calls, answered by the PC.
#include "hal.h"
#include "emu_hal.h"
#include <chrono>
#include <ctime>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

EmuState emu;
static Canvas canvas(SCREEN_W, SCREEN_H);
static std::map<std::string, std::vector<uint8_t>> store;
static bool storeLoaded = false;

// ---------------------------------------------------------------- time
uint32_t hal_millis() {
  if (emu.manualTime) return emu.creep ? emu.manualMs++ : emu.manualMs;
  using namespace std::chrono;
  static auto t0 = steady_clock::now();
  return (uint32_t)duration_cast<milliseconds>(steady_clock::now() - t0).count();
}
static AudioFill audioFill = nullptr;
int emuAudioPull(int16_t *lr, int n) {
  int got = (emu.audioOn && audioFill) ? audioFill(lr, n) : 0;
  emu.audioFrames += got;
  for (int i = 0; i < got * 2; i++) {
    int v = lr[i] < 0 ? -lr[i] : lr[i];
    if (v > emu.audioPeak) emu.audioPeak = v;
  }
  for (int i = got * 2; i < n * 2; i++) lr[i] = 0;
  return got;
}
void hal_audio_begin(AudioFill fill) { audioFill = fill; emu.audioOn = true; }
void hal_audio_end() { emu.audioOn = false; }

void emuAdvance(uint32_t ms) {
  static uint32_t rem = 0;   // the 44.1 kHz clock's leftover, in 1/1000 frames
  emu.manualMs += ms;
  if (!emu.audioOn || emu.audioRealtime) return;
  uint32_t want = ms * 44100 + rem;
  int frames = (int)(want / 1000);
  rem = want % 1000;
  static int16_t buf[1024 * 2];
  while (frames > 0) {
    int n = frames < 1024 ? frames : 1024;
    emuAudioPull(buf, n);
    frames -= n;
  }
}

// ---------------------------------------------------------------- screen + input
Canvas &hal_canvas() { return canvas; }
void hal_present() { emu.frameReady = true; }
void hal_backlight(uint8_t level) { emu.backlight = level; }
int hal_enc_take() { int n = emu.clicks; emu.clicks = 0; return n; }
uint8_t hal_buttons() { return emu.buttons; }
int hal_battery_pct() { return emu.batteryPct; }
bool hal_charging() { return emu.charging; }
uint32_t hal_random(uint32_t n) {
  emu.seed = emu.seed * 1103515245u + 12345u;
  return n ? (emu.seed >> 8) % n : 0;
}
int hal_battery_mv() { return 3300 + emu.batteryPct * 9; }
bool hal_idle_sleep() { return false; }

void hal_log(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vprintf(fmt, ap);
  va_end(ap);
  fflush(stdout);
}

// ---------------------------------------------------------------- saved records
static void storeRead() {
  if (storeLoaded) return;
  storeLoaded = true;
  if (emu.storePath.empty()) return;
  FILE *f = fopen(emu.storePath.c_str(), "r");
  if (!f) return;
  char key[64];
  static char hex[65536];  // the biggest record: a year of check-ins
  while (fscanf(f, "%63s %65535s", key, hex) == 2) {
    std::vector<uint8_t> v;
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
      unsigned b;
      sscanf(hex + i, "%2x", &b);
      v.push_back((uint8_t)b);
    }
    store[key] = v;
  }
  fclose(f);
}
static void storeWrite() {
  if (emu.storePath.empty()) return;
  FILE *f = fopen(emu.storePath.c_str(), "w");
  if (!f) return;
  for (auto &kv : store) {
    fprintf(f, "%s ", kv.first.c_str());
    for (uint8_t b : kv.second) fprintf(f, "%02x", b);
    fprintf(f, "\n");
  }
  fclose(f);
}
size_t hal_load(const char *key, void *buf, size_t len) {
  storeRead();
  auto it = store.find(key);
  if (it == store.end() || it->second.size() != len) return 0;
  memcpy(buf, it->second.data(), len);
  return len;
}
void hal_save(const char *key, const void *buf, size_t len) {
  if (hal_practice && strcmp(key, "emu_rtc")) return;
  storeRead();
  store[key] = std::vector<uint8_t>((const uint8_t *)buf, (const uint8_t *)buf + len);
  storeWrite();
}
// The board's flash files live in the same store, under "file:<path>"
size_t hal_data_read(const char *path, void *buf, size_t len) {
  storeRead();
  auto it = store.find(std::string("file:") + path);
  if (it == store.end()) return 0;
  size_t n = it->second.size() < len ? it->second.size() : len;
  memcpy(buf, it->second.data(), n);
  return n;
}
bool hal_data_write(const char *path, const void *buf, size_t len) {
  if (hal_practice) return true;
  storeRead();
  store[std::string("file:") + path] = std::vector<uint8_t>((const uint8_t *)buf, (const uint8_t *)buf + len);
  storeWrite();
  return true;
}
void hal_saved_reset(const char *const *keep, int n) {
  storeRead();
  for (auto it = store.begin(); it != store.end();) {
    bool k = it->first.rfind("file:", 0) == 0 || it->first == "emu_rtc";   // flash files: hal_data_wipe
    for (int i = 0; i < n && !k; i++) k = it->first == keep[i];
    it = k ? std::next(it) : store.erase(it);
  }
  storeWrite();
}
void hal_data_wipe(const char *keepDir) {
  storeRead();
  std::string keep = std::string("file:") + keepDir + "/";
  for (auto it = store.begin(); it != store.end();)
    it = it->first.rfind("file:", 0) == 0 && it->first.rfind(keep, 0) != 0 ? store.erase(it) : std::next(it);
  storeWrite();
}
void hal_restart() { emu.restarts++; }   // the tests start the parts again themselves
void emuClearStore() { store.clear(); storeLoaded = true; storeWrite(); }

// ---------------------------------------------------------------- SD card (a folder)
bool hal_sd_space(uint32_t &usedMB, uint32_t &totalMB) {  // a pretend 8 GB card
  if (!hal_sd_ok()) return false;
  usedMB = 1210;
  totalMB = 7580;
  return true;
}
bool hal_sd_ok() {
  if (emu.sdPath.empty()) return false;
  FILE *f = fopen((emu.sdPath + "/animals/p001.bin").c_str(), "rb");
  if (f) fclose(f);
  return f != nullptr;
}
void *hal_big_alloc(size_t n) {
  if (emu.lowMemory && !(hal_low_memory && hal_low_memory())) return nullptr;   // tests: full until something is given back
  emu.lowMemory = false;
  return malloc(n);
}
void hal_big_free(void *p) { free(p); }
size_t hal_big_largest() { return emu.bigLargest; }

struct HalFile { FILE *f; };
HalFile *hal_fopen(const char *path) {
  if (emu.sdPath.empty()) return nullptr;
  FILE *f = fopen((emu.sdPath + path).c_str(), "rb");
  if (!f) return nullptr;
  return new HalFile{f};
}
int hal_fread(HalFile *h, void *buf, int n) { return h ? (int)fread(buf, 1, n, h->f) : 0; }
bool hal_fseek(HalFile *h, uint32_t pos) { return h && fseek(h->f, (long)pos, SEEK_SET) == 0; }
uint32_t hal_fsize(HalFile *h) {
  if (!h) return 0;
  long at = ftell(h->f);
  fseek(h->f, 0, SEEK_END);
  long n = ftell(h->f);
  fseek(h->f, at, SEEK_SET);
  return (uint32_t)n;
}
void hal_fclose(HalFile *h) {
  if (!h) return;
  fclose(h->f);
  delete h;
}

struct HalWFile { FILE *f; };
HalWFile *hal_fcreate(const char *path, bool append) {
  if (emu.sdPath.empty()) return nullptr;
  std::filesystem::path p(emu.sdPath + path);
  std::error_code ec;
  std::filesystem::create_directories(p.parent_path(), ec);
  FILE *f = fopen(p.string().c_str(), append ? "ab" : "wb");
  return f ? new HalWFile{f} : nullptr;
}
bool hal_fwrite(HalWFile *h, const void *buf, int n) { return h && fwrite(buf, 1, n, h->f) == (size_t)n; }
void hal_fwclose(HalWFile *h) { if (h) { fclose(h->f); delete h; } }
bool hal_fremove(const char *path) {
  if (emu.sdPath.empty()) return false;
  std::error_code ec;
  std::filesystem::remove(emu.sdPath + path, ec);
  return !std::filesystem::exists(emu.sdPath + path);
}
bool hal_frename(const char *from, const char *to) {
  if (emu.sdPath.empty()) return false;
  std::error_code ec;
  std::filesystem::remove(emu.sdPath + to, ec);
  std::filesystem::rename(emu.sdPath + from, emu.sdPath + to, ec);
  return !ec;
}

bool hal_file_exists(const char *path) {
  if (emu.sdPath.empty()) return false;
  FILE *f = fopen((emu.sdPath + path).c_str(), "rb");
  if (f) fclose(f);
  return f != nullptr;
}
uint8_t *hal_file_load(const char *path, size_t *size, size_t maxSize) {
  if (emu.sdPath.empty()) return nullptr;
  FILE *f = fopen((emu.sdPath + path).c_str(), "rb");
  if (!f) return nullptr;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t *b = (n > 0 && (size_t)n <= maxSize) ? (uint8_t *)hal_big_alloc(n) : nullptr;
  if (b && fread(b, 1, n, f) != (size_t)n) { free(b); b = nullptr; }
  fclose(f);
  if (b && size) *size = (size_t)n;
  return b;
}
void hal_file_free(uint8_t *p) { free(p); }

// ---------------------------------------------------------------- clock
// Seconds since 2000-01-01 00:00, so the arithmetic needs no time zones.
static long long toSecs(const DateTime &t) {
  long long days = 0;
  for (int y = 2000; y < t.y; y++) days += isLeap(y) ? 366 : 365;
  for (int m = 1; m < t.mo; m++) days += daysInMonth(t.y, m);
  days += t.d - 1;
  return ((days * 24 + t.h) * 60 + t.mi) * 60 + t.s;
}
static DateTime fromSecs(long long s) {
  DateTime t;
  t.s = s % 60; s /= 60;
  t.mi = s % 60; s /= 60;
  t.h = s % 24; s /= 24;
  int y = 2000;
  while (s >= (isLeap(y) ? 366 : 365)) { s -= isLeap(y) ? 366 : 365; y++; }
  int m = 1;
  while (s >= daysInMonth(y, m)) { s -= daysInMonth(y, m); m++; }
  t.y = y; t.mo = m; t.d = (int8_t)(s + 1);
  return t;
}
static long long pcNow() {
  if (emu.rtcFixed) return emu.rtcFixedTime + hal_millis() / 1000;
  time_t now = time(nullptr);
  struct tm lt = *localtime(&now);
  DateTime t = {(int16_t)(lt.tm_year + 1900), (int8_t)(lt.tm_mon + 1), (int8_t)lt.tm_mday,
                (int8_t)lt.tm_hour, (int8_t)lt.tm_min, (int8_t)lt.tm_sec};
  return toSecs(t);
}
bool hal_rtc_read(DateTime &t) {
  static bool loaded = false;
  if (!loaded) { loaded = true; hal_load("emu_rtc", &emu.rtcOffset, sizeof emu.rtcOffset); }
  t = fromSecs(pcNow() + emu.rtcOffset);
  return true;
}
bool hal_rtc_write(const DateTime &t) {
  emu.rtcOffset = toSecs(t) - pcNow();
  hal_save("emu_rtc", &emu.rtcOffset, sizeof emu.rtcOffset);
  return true;
}
long long emuDateToSecs(const DateTime &t) { return toSecs(t); }

void hal_begin() { storeRead(); }

// ---------------------------------------------------------------- PNG of the canvas
// Uncompressed ("stored") deflate: bigger files, but no zlib needed.
static uint32_t crcTable[256];
static uint32_t crc32(const uint8_t *p, size_t n, uint32_t c = 0xFFFFFFFF) {
  if (!crcTable[1])
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t r = i;
      for (int k = 0; k < 8; k++) r = (r & 1) ? 0xEDB88320 ^ (r >> 1) : r >> 1;
      crcTable[i] = r;
    }
  for (size_t i = 0; i < n; i++) c = crcTable[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return c;
}
static void be32(std::vector<uint8_t> &v, uint32_t x) {
  for (int s = 24; s >= 0; s -= 8) v.push_back((uint8_t)(x >> s));
}
static void chunk(FILE *f, const char *type, const std::vector<uint8_t> &data) {
  std::vector<uint8_t> c;
  be32(c, (uint32_t)data.size());
  c.insert(c.end(), type, type + 4);
  c.insert(c.end(), data.begin(), data.end());
  be32(c, crc32(c.data() + 4, c.size() - 4) ^ 0xFFFFFFFF);
  fwrite(c.data(), 1, c.size(), f);
}
bool emuSavePng(const char *path) {
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  static const uint8_t sig[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  fwrite(sig, 1, 8, f);
  std::vector<uint8_t> ihdr;
  be32(ihdr, SCREEN_W); be32(ihdr, SCREEN_H);
  ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});  // 8-bit RGB
  chunk(f, "IHDR", ihdr);
  std::vector<uint8_t> raw;
  for (int y = 0; y < SCREEN_H; y++) {
    raw.push_back(0);
    for (int x = 0; x < SCREEN_W; x++) {
      uint16_t c = canvas.pixel(x, y);
      raw.push_back((uint8_t)(((c >> 11) & 31) * 255 / 31));
      raw.push_back((uint8_t)(((c >> 5) & 63) * 255 / 63));
      raw.push_back((uint8_t)((c & 31) * 255 / 31));
    }
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
  for (size_t i = 0; i < raw.size(); i += 65535) {
    size_t n = std::min<size_t>(65535, raw.size() - i);
    z.push_back(i + n == raw.size() ? 1 : 0);
    z.push_back(n & 0xFF); z.push_back(n >> 8);
    z.push_back(~n & 0xFF); z.push_back((~n >> 8) & 0xFF);
    z.insert(z.end(), raw.begin() + i, raw.begin() + i + n);
  }
  be32(z, (b << 16) | a);
  chunk(f, "IDAT", z);
  chunk(f, "IEND", {});
  fclose(f);
  return true;
}

// ---------------------------------------------------------------- pretend Wi-Fi
int hal_wifi_scan(WifiAp *out, int max) {
  emu.wifiOn = true;
  int k = 0;
  for (auto &a : emu.wifiAps) {
    if (k >= max) break;
    snprintf(out[k].ssid, sizeof out[k].ssid, "%s", a.first.c_str());
    out[k].rssi = (int8_t)a.second;
    auto it = emu.wifiPasswords.find(a.first);
    out[k].open = it != emu.wifiPasswords.end() && it->second.empty();
    k++;
  }
  return k;
}
bool hal_wifi_connect(const char *ssid, const char *pass, uint32_t) {
  emu.wifiOn = true;
  emu.wifiConnects++;
  auto it = emu.wifiPasswords.find(ssid);
  bool seen = false;
  for (auto &a : emu.wifiAps) if (a.first == ssid) seen = true;
  bool ok = seen && it != emu.wifiPasswords.end() && it->second == pass;
  emu.wifiJoined = ok ? ssid : "";
  hal_log("[wifi] %s %s\n", ok ? "connected to" : "could not join", ssid);
  return ok;
}
void hal_ls(const char *, int) {}
int hal_list(const char *dir, HalListFn cb, void *user) {
  if (emu.sdPath.empty()) return -1;
  std::error_code ec;
  std::filesystem::directory_iterator it(emu.sdPath + dir, ec), end;
  if (ec) return -1;
  int n = 0;
  for (; it != end; it.increment(ec)) {
    if (ec) break;
    bool d = it->is_directory(ec);
    if (cb) cb(it->path().filename().string().c_str(), d, d ? 0 : (uint32_t)it->file_size(ec), user);
    n++;
  }
  return n;
}
void hal_wifi_off() { emu.wifiOn = false; emu.wifiJoined.clear(); }
static bool served(const char *url, std::string &path);
static bool is404(const char *url);
int hal_http_get(const char *url, char *buf, size_t cap, uint32_t) {
  if (!cap) return -1;
  buf[0] = 0;
  emu.httpLog.push_back(url);
  if (emu.wifiJoined.empty()) return -1;
  std::string path;
  if (served(url, path)) {   // the pretend music server
    FILE *f = is404(url) ? nullptr : fopen(path.c_str(), "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = 0;
    return (int)n;
  }
  const std::string *best = nullptr;
  size_t bestLen = 0;
  for (auto &kv : emu.http)
    if (!strncmp(url, kv.first.c_str(), kv.first.size()) && kv.first.size() >= bestLen) { best = &kv.second; bestLen = kv.first.size(); }
  if (!best || best->empty()) return -1;
  size_t n = best->size() < cap - 1 ? best->size() : cap - 1;
  memcpy(buf, best->data(), n);
  buf[n] = 0;
  return (int)n;
}
// ---- the pretend music server
static bool served(const char *url, std::string &path) {
  if (emu.serveUrl.empty() || strncmp(url, emu.serveUrl.c_str(), emu.serveUrl.size())) return false;
  path = emu.serveDir + "/" + (url + emu.serveUrl.size());
  return true;
}
static bool is404(const char *url) {
  size_t n = strlen(url);
  for (auto &e : emu.http404) if (n >= e.size() && !strcmp(url + n - e.size(), e.c_str())) return true;
  return false;
}
static FILE *dlFile = nullptr;
static long dlLeft = 0, dlCut = -1;
bool hal_http_open(const char *url, uint32_t from, int &status, int32_t &length, uint32_t) {
  hal_http_close();
  status = 0;
  length = -1;
  emu.httpOpens.push_back({url, from});
  if (emu.wifiJoined.empty()) return false;
  std::string path;
  if (!served(url, path)) return false;
  FILE *f = is404(url) ? nullptr : fopen(path.c_str(), "rb");
  if (!f) { status = 404; length = 0; return true; }
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  if ((long)from > size) { fclose(f); status = 416; length = 0; return true; }
  fseek(f, (long)from, SEEK_SET);
  dlFile = f;
  dlLeft = size - (long)from;
  status = from ? 206 : 200;
  length = (int32_t)dlLeft;
  dlCut = -1;
  size_t ul = strlen(url), cl = emu.httpCutUrl.size();
  if (cl && ul >= cl && !strcmp(url + ul - cl, emu.httpCutUrl.c_str())) { dlCut = emu.httpCutAfter; emu.httpCutUrl.clear(); }
  return true;
}
int hal_http_read(void *buf, int n, uint32_t) {
  if (!dlFile) return -1;
  if (dlCut == 0) return -1;   // it broke off
  if (dlCut > 0 && n > dlCut) n = (int)dlCut;
  int got = (int)fread(buf, 1, n, dlFile);
  if (dlCut > 0) dlCut -= got;
  dlLeft -= got;
  return got;
}
void hal_http_close() {
  if (dlFile) fclose(dlFile);
  dlFile = nullptr;
}
int hal_http_post(const char *url, const char *json, const char *, char *buf, size_t cap, uint32_t) {
  if (!cap) return -1;
  buf[0] = 0;
  emu.postLog.push_back(std::string(url) + " " + json);
  if (emu.wifiJoined.empty() || !emu.httpPost) return -1;
  std::string reply;
  int code = emu.httpPost(url, json, reply);
  size_t n = reply.size() < cap - 1 ? reply.size() : cap - 1;
  memcpy(buf, reply.data(), n);
  buf[n] = 0;
  return code;
}
bool hal_ntp_utc(int64_t &secs, uint32_t) {
  if (emu.wifiJoined.empty() || emu.ntpUtc == 0) return false;
  if (emu.ntpUtc > 0) { secs = emu.ntpUtc; return true; }
  secs = (int64_t)time(nullptr) - 946684800LL;
  return true;
}
