#include "bestiary.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hal.h"
#include "clock.h"
#include "checkin.h"
#include "cycle_score.h"
#include "games.h"
#include "items.h"
#include "wallet.h"
#include "species.h"

#define FIRMWARE_VERSION "0.7.0"
static const char *INDEX = "/bestiary/index.bin";
static const int MAX_PETS = 512;            // a pet a month: 42 years
static const size_t JSON_MAX = 48 * 1024;    // a record is about 10 KB
static BestiaryEntry *idx = nullptr;
static int nIdx = -1;                        // -1: not read yet

static void loadIndex() {
  if (nIdx >= 0) return;
  if (!idx) idx = (BestiaryEntry *)hal_big_alloc(MAX_PETS * sizeof(BestiaryEntry));
  nIdx = 0;
  if (!idx) return;
  size_t n = hal_data_read(INDEX, idx, MAX_PETS * sizeof(BestiaryEntry));
  nIdx = (int)(n / sizeof(BestiaryEntry));
}

int bestiaryCount() { loadIndex(); return nIdx; }
bool bestiaryAt(int i, BestiaryEntry &out) {
  loadIndex();
  if (i < 0 || i >= nIdx) { memset(&out, 0, sizeof out); return false; }
  out = idx[i];
  return true;
}
void bestiaryRecordPath(int id, char *buf, size_t n) { snprintf(buf, n, "/bestiary/%03d.json", id); }

char *bestiaryRecord(int id, size_t *len) {
  char path[32];
  bestiaryRecordPath(id, path, sizeof path);
  char *buf = (char *)malloc(JSON_MAX + 1);
  if (!buf) return nullptr;
  size_t n = hal_data_read(path, buf, JSON_MAX);
  if (!n) { free(buf); return nullptr; }
  buf[n] = 0;
  if (len) *len = n;
  return buf;
}

void bestiaryClearAll() {
  loadIndex();
  char path[32];
  for (int i = 0; i < nIdx; i++) {
    bestiaryRecordPath(idx[i].id, path, sizeof path);
    hal_data_write(path, "", 0);
  }
  nIdx = 0;
  hal_data_write(INDEX, "", 0);
}

void dayIso(int32_t day, char *buf, size_t n) {
  int y = 2000, m = 1;
  if (day < 0) day = 0;
  while (day >= (isLeap(y) ? 366 : 365)) { day -= isLeap(y) ? 366 : 365; y++; }
  while (day >= daysInMonth(y, m)) { day -= daysInMonth(y, m); m++; }
  snprintf(buf, n, "%04d-%02d-%02d", y, m, (int)day + 1);
}

// ---------------------------------------------------------------- a small JSON writer
struct Json {
  char *b;
  size_t n = 0, cap;
  bool ok = true, first = true;   // first: no comma before the next value in this object/array
  Json(char *buf, size_t c) : b(buf), cap(c) { b[0] = 0; }
  void put(const char *fmt, ...) {
    if (!ok) return;
    va_list a;
    va_start(a, fmt);
    int k = vsnprintf(b + n, cap - n, fmt, a);
    va_end(a);
    if (k < 0 || n + k >= cap) { ok = false; return; }
    n += k;
  }
  void sep() { if (!first) put(","); first = false; }
  void open(char c) { put("%c", c); first = true; }
  void close(char c) { put("%c", c); first = false; }
  void key(const char *k) { sep(); put("\"%s\":", k); first = true; }
  void str(const char *s) {
    sep();
    put("\"");
    for (; *s; s++) {
      if (*s == '"' || *s == '\\') put("\\%c", *s);
      else if ((unsigned char)*s < 32) put(" ");
      else put("%c", *s);
    }
    put("\"");
  }
  void num(long v) { sep(); put("%ld", v); }
  void boolean(bool v) { sep(); put(v ? "true" : "false"); }
  void kstr(const char *k, const char *v) { key(k); str(v); }
  void knum(const char *k, long v) { key(k); num(v); }
};

// "HABIT_WATER", "MOOD_HAPPY", "GAME_RUNNING_MAN", "FLOW_MEDIUM": a prefix and the name in capitals
static const char *ident(const char *prefix, const char *name) {
  static char buf[4][40];
  static int k = 0;
  char *o = buf[k = (k + 1) & 3];
  size_t n = snprintf(o, 40, "%s_", prefix);
  for (const char *s = name; *s && n < 39; s++)
    o[n++] = (*s >= 'a' && *s <= 'z') ? *s - 32 : ((*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9')) ? *s : '_';
  o[n] = 0;
  return o;
}
static const char *habitKey(int h) { return ident("HABIT", HABIT_NAMES[h]); }
static const char *moodKey(int m) { return m < MOOD_COUNT ? ident("MOOD", MOOD_NAMES[m]) : "MOOD_NONE"; }
static const char *overlayKey(uint8_t o) {
  return ident(HABIT_NAMES[overlayHabit(o)], overlayBad(o) ? "NEGATIVE" : "POSITIVE");
}

static void writeRecord(Json &j, int id, const BestiaryPet &p, const CycleScores &cs) {
  char date[16];
  const HabitState &st = habitState();
  int days = p.days > HABIT_LOG_DAYS ? HABIT_LOG_DAYS : p.days;
  j.open('{');
  j.knum("schemaVersion", 2);
  j.knum("id", id);
  j.key("pet"); j.open('{');
  j.kstr("name", p.name);
  j.knum("speciesId", p.species);
  j.kstr("speciesName", p.species >= 1 && p.species <= SPECIES_COUNT ? SPECIES_NAME[p.species] : "?");
  dayIso(p.born, date, sizeof date); j.kstr("hatchDate", date);
  dayIso(p.born + p.days - 1, date, sizeof date); j.kstr("endDate", date);
  j.knum("daysLived", p.days);
  j.kstr("finalStage", p.days > 20 ? "ADULT" : p.days > 10 ? "LITTLE_GUY" : "BABY");
  j.kstr("dominantMood", moodKey(cs.mood));
  j.knum("dominantMoodDays", cs.moodDays);
  j.key("appliedOverlays"); j.open('[');
  for (int i = 0; i < cs.nOverlays; i++) j.str(overlayKey(cs.overlay[i]));
  j.close(']');
  j.close('}');
  // the habits as they were set at the end, and every day's count and goal (goal 0 = off that day)
  j.key("habitConfig"); j.open('{');
  for (int h = 0; h < HABIT_COUNT; h++) {
    const HabitConfig &c = habitConfig((HabitID)h);
    j.key(habitKey(h)); j.open('{');
    j.key("enabled"); j.boolean(c.enabled);
    j.knum("goal", c.goal);
    j.close('}');
  }
  j.close('}');
  j.key("habits"); j.open('{');
  for (int h = 0; h < HABIT_COUNT; h++) {
    j.key(habitKey(h)); j.open('{');
    j.key("daily"); j.open('[');
    for (int d = 0; d < days; d++) j.num(st.log[d][h]);
    j.close(']');
    j.key("goals"); j.open('[');
    for (int d = 0; d < days; d++) j.num(st.goalLog[d][h]);
    j.close(']');
    j.close('}');
  }
  j.close('}');
  j.key("scores"); j.open('{');
  for (int h = 0; h < HABIT_COUNT; h++)
    if (cs.score[h] != SCORE_NONE) j.knum(habitKey(h), cs.score[h]);
  j.close('}');
  // the check-ins: the day's feeling, and everything logged with its answers
  j.key("moods"); j.open('[');
  for (int d = 0; d < p.days; d++) {
    CheckIn c;
    CheckInMore m;
    if (!checkinGet(p.born + d, c)) continue;
    checkinGetMore(p.born + d, m);
    PetMood f = checkinFeeling(c, &m);
    if (f >= MOOD_COUNT) continue;
    j.sep(); j.open('{');
    j.kstr("mood", moodKey(f));
    j.knum("day", d + 1);
    dayIso(p.born + d, date, sizeof date); j.kstr("date", date);
    j.close('}');
  }
  j.close(']');
  j.key("cycle"); j.open('[');
  for (int d = 0; d < p.days; d++) {
    CheckIn c;
    CheckInMore m;
    if (!checkinGet(p.born + d, c)) continue;
    checkinGetMore(p.born + d, m);
    j.sep(); j.open('{');
    dayIso(p.born + d, date, sizeof date); j.kstr("date", date);
    j.kstr("flow", ident("FLOW", CK_FLOW[c.flow < 6 ? c.flow : 0].label));
    j.kstr("discharge", ident("DISCHARGE", CK_DIS[c.discharge < 6 ? c.discharge : 0].label));
    int pain = 0;
    j.key("symptoms"); j.open('[');
    for (int i = 0; i < CK_ITEM_COUNT; i++) {
      if (!ckHas(c, i)) continue;
      j.str(CK_ITEMS[i].label);
      const CkDetail *e = ckDetail(m, i);
      if (e && ckScale(i) == 10 && e->sev > pain) pain = e->sev;
    }
    j.close(']');
    j.knum("pain", pain);   // the worst pain dial that day (0 = none)
    j.key("details"); j.open('[');   // the follow-up answers: strength, and a bit per answer picked
    for (int i = 0; i < m.n && i < 30; i++) {
      const CkDetail &e = m.e[i];
      if (e.item >= CK_ITEM_COUNT || !ckHas(c, e.item)) continue;
      j.sep(); j.open('{');
      j.kstr("item", CK_ITEMS[e.item].label);
      j.knum("strength", e.sev);
      j.knum("scale", ckScale(e.item));
      j.knum("answers", e.bits);
      j.close('}');
    }
    j.close(']');
    j.close('}');
  }
  j.close(']');
  // games: this pet's bests, and its places on the leaderboards
  j.key("games"); j.open('{');
  j.key("petBests"); j.open('{');
  for (int g = 0; g < G_COUNT; g++) {
    int b = scoresPetBest((GameID)g);
    if (b >= 0) j.knum(ident("GAME", gameName((GameID)g)), b);
  }
  j.close('}');
  j.key("best"); j.open('{');
  for (int g = 0; g < G_COUNT; g++)
    for (int i = 0; i < scoresCount((GameID)g); i++) {
      const ScoreEntry &e = scoresAt((GameID)g, i);
      if (e.species != p.species || e.day < p.born || e.day >= p.born + p.days || strncmp(e.pet, p.name, 8)) continue;
      j.key(ident("GAME", gameName((GameID)g))); j.open('{');
      j.knum("score", e.score);
      j.knum("rank", i + 1);
      dayIso(e.day, date, sizeof date); j.kstr("date", date);
      j.close('}');
      break;   // its best on that board
    }
  j.close('}');
  j.close('}');
  const Wallet &w = wallet();
  j.key("coins"); j.open('{');
  j.knum("earnedThisCycle", (long)w.earnedThisCycle);
  j.knum("balanceAtEnd", (long)w.coins);
  j.close('}');
  // top moments
  long focus = 0, showers = 0, tidies = 0, steps = 0;
  int bestWater = 0, bestWaterDay = -1;
  for (int d = 0; d < days; d++) {
    focus += st.log[d][HABIT_FOCUS];
    showers += st.log[d][HABIT_SHOWER];
    tidies += st.log[d][HABIT_TIDY];
    steps += st.log[d][HABIT_STEPS];
    if (st.log[d][HABIT_WATER] > bestWater) { bestWater = st.log[d][HABIT_WATER]; bestWaterDay = d; }
  }
  j.key("topMoments"); j.open('{');
  j.knum("focusMinutes", focus);
  if (bestWaterDay >= 0) {
    j.key("bestWaterDay"); j.open('{');
    j.knum("count", bestWater);
    dayIso(p.born + bestWaterDay, date, sizeof date); j.kstr("date", date);
    j.close('}');
  }
  j.knum("steps", steps);
  j.knum("showers", showers);
  j.knum("tidies", tidies);
  j.close('}');
  // what it wore and owned, and the house it lived in
  const Inventory &v = inventory();
  j.key("equipped"); j.open('{');
  j.knum("head", v.wear[IK_HEAD]);
  j.knum("eyes", v.wear[IK_EYES]);
  j.knum("neck", v.wear[IK_NECK]);
  j.close('}');
  j.key("wardrobeOwned"); j.open('[');
  for (int i = 0; i < itemCount(); i++) {
    const Item &it = itemAt(i);
    if (it.kind <= IK_NECK && itemOwned(it.id)) j.num(it.id);
  }
  j.close(']');
  j.key("room"); j.open('{');
  j.knum("wallpaper", v.wallpaper);
  j.knum("flooring", v.floor);
  j.key("decor"); j.open('{');
  for (int s = 0; s < SPOT_COUNT; s++) j.knum(ident("SPOT", spotName((DecorSpot)s)), v.spot[s]);
  j.close('}');
  j.key("paint"); j.open('{');
  j.knum("siding", v.paint[0]);
  j.knum("roof", v.paint[1]);
  j.knum("gate", v.paint[2]);
  j.close('}');
  j.close('}');
  j.kstr("firmware", FIRMWARE_VERSION);
  j.close('}');
  j.put("\n");
}

int bestiaryFile(const BestiaryPet &p) {
  loadIndex();
  if (!idx || nIdx >= MAX_PETS) return 0;
  int id = 1;
  for (int i = 0; i < nIdx; i++) if (idx[i].id >= id) id = idx[i].id + 1;
  CycleScores cs;
  cycleScore(habitState(), p.born, p.days, cs);
  char *buf = (char *)malloc(JSON_MAX);
  if (!buf) return 0;
  Json j(buf, JSON_MAX);
  writeRecord(j, id, p, cs);
  char path[32];
  bestiaryRecordPath(id, path, sizeof path);
  bool ok = j.ok && hal_data_write(path, buf, j.n);
  free(buf);
  if (!ok) { hal_log("[bestiary] could not write %s\n", path); return 0; }
  BestiaryEntry &e = idx[nIdx];
  memset(&e, 0, sizeof e);
  e.version = 1;
  e.days = (uint8_t)p.days;
  e.mood = cs.mood;
  e.nOverlays = cs.nOverlays;
  e.id = (uint16_t)id;
  e.species = (int16_t)p.species;
  e.born = p.born;
  memcpy(e.overlay, cs.overlay, sizeof e.overlay);
  memcpy(e.score, cs.score, sizeof e.score);
  strncpy(e.name, p.name, NAME_MAX);
  if (!hal_data_write(INDEX, idx, (nIdx + 1) * sizeof(BestiaryEntry))) {
    hal_log("[bestiary] could not write the index\n");
    return 0;
  }
  nIdx++;
  hal_log("[bestiary] %s filed as #%d (%u bytes)\n", p.name, id, (unsigned)j.n);
  return id;
}
