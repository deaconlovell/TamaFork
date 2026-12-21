// Reading time (docs/ereader.md §8). Seconds go into the book's secondsRead (state.json) and, while
// "Reading counts as Focus" is on, whole minutes go to the Focus habit; leftover seconds carry over (NVS
// "rdfocus"), so short reads add up. Sessions of 30 s or more are added to /books/sessions.json for the
// server; finished books that paid coins are listed in /books/rewarded.txt.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reading.h"
#include "app.h"
#include "clock.h"
#include "habits.h"
#include "hal.h"
#include "reader.h"
#include "wallet.h"

static const uint32_t IDLE_MS = 180000;   // a gap counts for at most 3 minutes
static const uint32_t MIN_SESSION = 30;   // seconds

struct FocusCarry {
  int32_t day;        // tamaDay() of minutesToday
  uint16_t minutesToday;
  uint16_t seconds;   // not yet a whole minute
};
static FocusCarry carry;
static bool carryLoaded = false;

struct Session {
  bool on = false;
  char id[13];
  uint32_t startSecs, lastSecs;   // dtSecs() of the start and of the last input
  uint32_t lastMs;
  uint32_t ms;                    // active time
  uint32_t msLeft;                // under a second, not yet banked
  uint32_t startPos, endPos;
  int startPct, endPct;
};
static Session S;

static void loadCarry() {
  if (carryLoaded) return;
  carryLoaded = true;
  if (hal_load("rdfocus", &carry, sizeof carry) != sizeof carry) carry = FocusCarry{0, 0, 0};
}
static void saveCarry() { hal_save("rdfocus", &carry, sizeof carry); }

uint16_t readingMinutesToday() {
  loadCarry();
  return carry.day == tamaDay(app_now()) ? carry.minutesToday : 0;
}

void readingReset() {
  carry = FocusCarry{0, 0, 0};
  carryLoaded = true;
  saveCarry();
  S.on = false;
}

static void stamp(uint32_t secs, char out[20]) {
  DateTime t = dtFromSecs(secs);
  snprintf(out, 20, "%04d-%02d-%02d %02d:%02d:%02d", t.y, t.mo, t.d, t.h, t.mi, t.s);
}

// ms of reading: to the book, and (in whole minutes) to Focus
static void bank(uint32_t ms) {
  S.ms += ms;
  S.msLeft += ms;
  uint32_t secs = S.msLeft / 1000;
  S.msLeft %= 1000;
  if (!secs) return;
  if (BookState *b = readerBook(S.id, true)) b->secondsRead += secs;
  if (!readerPrefs.focus) return;
  loadCarry();
  int32_t today = tamaDay(app_now());
  if (carry.day != today) { carry.day = today; carry.minutesToday = 0; }
  uint32_t total = carry.seconds + secs;
  uint16_t mins = total / 60;
  carry.seconds = total % 60;
  if (mins) {
    habitLog(HABIT_FOCUS, app_now(), mins);
    carry.minutesToday += mins;
    hal_log("[reading] +%u Focus min (%u today from reading)\n", mins, carry.minutesToday);
  }
  saveCarry();
}

// adds the session to /books/sessions.json (a JSON array the nightly sync sends and clears)
static void logSession(uint32_t endSecs) {
  uint32_t secs = S.ms / 1000;
  if (secs < MIN_SESSION) return;
  char a[20], b[20], e[300];
  stamp(S.startSecs, a);
  stamp(endSecs, b);
  snprintf(e, sizeof e, "{\"id\":\"%s\",\"start\":\"%s\",\"end\":\"%s\",\"seconds\":%u,\"start_pos\":%u,\"end_pos\":%u,"
           "\"start_percent\":%d,\"end_percent\":%d}", S.id, a, b, (unsigned)secs, (unsigned)S.startPos,
           (unsigned)S.endPos, S.startPct, S.endPct);
  const char *path = "/books/sessions.json";
  size_t n = 0;
  char *old = (char *)hal_file_load(path, &n, 256 * 1024);
  int close = -1;   // where the old array's ']' is
  for (int i = (int)n - 1; old && i >= 0; i--) if (old[i] == ']') { close = i; break; }
  bool empty = true;
  for (int i = 0; i < close; i++) if (old[i] == '{') { empty = false; break; }
  HalWFile *f = hal_fcreate("/books/sessions.json.part", false);
  bool ok = f != nullptr;
  if (ok) {
    if (close > 0 && !empty) ok = hal_fwrite(f, old, close) && hal_fwrite(f, ",\n", 2);
    else ok = hal_fwrite(f, "[\n", 2);
    ok = ok && hal_fwrite(f, e, strlen(e)) && hal_fwrite(f, "\n]\n", 3);
    hal_fwclose(f);
  }
  if (old) hal_file_free((uint8_t *)old);
  if (ok) hal_frename("/books/sessions.json.part", path);
  hal_log("[reading] session %s: %u s\n", S.id, (unsigned)secs);
}

static void end(uint32_t endSecs) {
  logSession(endSecs);
  S.on = false;
}

static void begin(const char *id, uint32_t pos, int percent) {
  S = Session();
  S.on = true;
  snprintf(S.id, sizeof S.id, "%s", id);
  S.startSecs = S.lastSecs = dtSecs(app_now());
  S.lastMs = hal_millis();
  S.startPos = S.endPos = pos;
  S.startPct = S.endPct = percent;
}

void readingStart(const char *id, uint32_t pos, int percent) {
  if (S.on) end(S.lastSecs);
  begin(id, pos, percent);
}

void readingInput(uint32_t pos, int percent) {
  if (!S.on) return;
  uint32_t now = hal_millis(), gap = now - S.lastMs;
  if (gap > IDLE_MS) {   // Ber had stopped: that session ended 3 minutes after its last input
    bank(IDLE_MS);
    char id[13];
    snprintf(id, sizeof id, "%s", S.id);
    end(S.lastSecs + IDLE_MS / 1000);
    begin(id, pos, percent);
    return;
  }
  bank(gap);
  S.lastMs = now;
  S.lastSecs = dtSecs(app_now());
  S.endPos = pos;
  S.endPct = percent;
}

void readingStop(uint32_t pos, int percent) {
  if (!S.on) return;
  uint32_t gap = hal_millis() - S.lastMs;
  if (gap > IDLE_MS) { bank(IDLE_MS); end(S.lastSecs + IDLE_MS / 1000); return; }
  bank(gap);
  S.endPos = pos;
  S.endPct = percent;
  end(dtSecs(app_now()));
}

// --- the finish reward ---

static bool rewardedBefore(const char *id) {
  size_t n = 0;
  char *t = (char *)hal_file_load("/books/rewarded.txt", &n, 64 * 1024);
  if (!t) return false;
  bool found = false;
  size_t L = strlen(id);
  for (size_t i = 0; i + L <= n && !found; i++)
    if ((i == 0 || t[i - 1] == '\n') && !memcmp(t + i, id, L) && (i + L == n || t[i + L] == '\n' || t[i + L] == '\r')) found = true;
  hal_file_free((uint8_t *)t);
  return found;
}

int readingFinished(const char *id, uint32_t words) {
  if (rewardedBefore(id)) return -1;
  BookState *b = readerBook(id, true);
  uint32_t need = words / 10;   // words / 600 minutes, in seconds
  if (!b || b->secondsRead < need) {
    hal_log("[reading] %s finished in %u s (needs %u): no coins\n", id, b ? (unsigned)b->secondsRead : 0, (unsigned)need);
    return 0;
  }
  HalWFile *f = hal_fcreate("/books/rewarded.txt", true);
  if (!f) return 0;
  char line[16];
  snprintf(line, sizeof line, "%s\n", id);
  hal_fwrite(f, line, strlen(line));
  hal_fwclose(f);
  walletEarn(READING_REWARD, "finished a book");
  return READING_REWARD;
}
