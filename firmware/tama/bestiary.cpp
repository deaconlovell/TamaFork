#include "bestiary.h"
#include "json.h"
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
  j.knum("held", v.wear[IK_HELD]);
  j.close('}');
  j.key("wardrobeOwned"); j.open('[');
  for (int i = 0; i < itemCount(); i++) {
    const Item &it = itemAt(i);
    if (itemIsWorn((ItemKind)it.kind) && itemOwned(it.id)) j.num(it.id);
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

// ---------------------------------------------------------------- reading a record back
static int dayOf(const char *iso, int32_t born) {   // "2026-12-08" -> its index in the pet's days
  int y, m, d;
  if (sscanf(iso, "%d-%d-%d", &y, &m, &d) != 3) return -1;
  int32_t n = 0;
  for (int yy = 2000; yy < y; yy++) n += isLeap(yy) ? 366 : 365;
  for (int mm = 1; mm < m; mm++) n += daysInMonth(y, mm);
  n += d - 1;
  return (int)(n - born);
}

static void readSummary(const char *doc, PetSummary &o) {
  char buf[48];
  const int days = o.e.days < SUMMARY_DAYS ? o.e.days : SUMMARY_DAYS;
  const char *hab = jsonKey(doc, "habits");
  for (int h = 0; h < HABIT_COUNT; h++) {
    const char *one = jsonKey(hab, habitKey(h));
    const char *dl = jsonKey(one, "daily"), *gl = jsonKey(one, "goals");
    for (int d = 0; d < days; d++) {
      o.daily[h][d] = (uint16_t)jsonNum(jsonAt(dl, d));
      o.goal[h][d] = (uint16_t)jsonNum(jsonAt(gl, d));
    }
  }
  const char *moods = jsonKey(doc, "moods");
  for (int i = 0;; i++) {
    const char *m = jsonAt(moods, i);
    if (!m) break;
    int d = (int)jsonNum(jsonKey(m, "day")) - 1;
    jsonStr(jsonKey(m, "mood"), buf, sizeof buf);
    if (d < 0 || d >= days) continue;
    for (int k = 0; k < MOOD_COUNT; k++) if (!strcmp(buf, moodKey(k))) o.moodDay[d] = (uint8_t)k;
  }
  static uint8_t count[CK_ITEM_COUNT];
  memset(count, 0, sizeof count);
  const char *cyc = jsonKey(doc, "cycle");
  for (int i = 0;; i++) {
    const char *c = jsonAt(cyc, i);
    if (!c) break;
    jsonStr(jsonKey(c, "date"), buf, sizeof buf);
    int d = dayOf(buf, o.e.born);
    if (d < 0 || d >= days) continue;
    o.checkins++;
    jsonStr(jsonKey(c, "flow"), buf, sizeof buf);
    o.flow[d] = 0;
    for (int k = 0; k < CK_FLOW_COUNT; k++) if (!strcmp(buf, ident("FLOW", CK_FLOW[k].label))) o.flow[d] = (uint8_t)k;
    o.pain[d] = (uint8_t)jsonNum(jsonKey(c, "pain"));
    const char *sy = jsonKey(c, "symptoms");
    for (int k = 0;; k++) {
      const char *v = jsonAt(sy, k);
      if (!v) break;
      jsonStr(v, buf, sizeof buf);
      for (int it = 0; it < CK_ITEM_COUNT; it++)   // feelings (happy, calm...) are moods, not symptoms
        if (!strcmp(buf, CK_ITEMS[it].label)) { if (count[it] < 255 && CK_ITEMS[it].feeling == 0xFF) count[it]++; break; }
    }
  }
  for (int r = 0; r < 3; r++) {   // the three most common, most first (the earlier item on a tie)
    int best = -1;
    for (int it = 0; it < CK_ITEM_COUNT; it++) if (count[it] && (best < 0 || count[it] > count[best])) best = it;
    if (best < 0) break;
    o.symptom[r] = (uint8_t)best;
    o.symptomDays[r] = count[best];
    o.nSymptoms++;
    count[best] = 0;
  }
  const char *pb = jsonKey(jsonKey(doc, "games"), "petBests");
  for (int g = 0; g < G_COUNT; g++) {
    const char *v = jsonKey(pb, ident("GAME", gameName((GameID)g)));
    if (!v) continue;
    long sc = jsonNum(v, -1);
    if (sc > o.bestScore) { o.bestScore = (int16_t)sc; o.bestGame = (int8_t)g; }
  }
  o.coins = (int32_t)jsonNum(jsonKey(jsonKey(doc, "coins"), "earnedThisCycle"));
  const char *tm = jsonKey(doc, "topMoments");
  o.focusMin = (int32_t)jsonNum(jsonKey(tm, "focusMinutes"));
  o.steps = (int32_t)jsonNum(jsonKey(tm, "steps"));
  o.showers = (int32_t)jsonNum(jsonKey(tm, "showers"));
  o.tidies = (int32_t)jsonNum(jsonKey(tm, "tidies"));
  const char *bw = jsonKey(tm, "bestWaterDay");
  if (bw) {
    o.bestWater = (int16_t)jsonNum(jsonKey(bw, "count"));
    jsonStr(jsonKey(bw, "date"), buf, sizeof buf);
    int d = dayOf(buf, o.e.born);
    o.bestWaterDay = (int8_t)(d >= 0 && d < days ? d : -1);
  }
  const char *eq = jsonKey(doc, "equipped");
  o.head = (int16_t)jsonNum(jsonKey(eq, "head"));
  o.eyes = (int16_t)jsonNum(jsonKey(eq, "eyes"));
  o.neck = (int16_t)jsonNum(jsonKey(eq, "neck"));
  o.held = (int16_t)jsonNum(jsonKey(eq, "held"));   // 0 in entries from before decision 129
  const char *room = jsonKey(doc, "room");
  o.wallpaper = (int16_t)jsonNum(jsonKey(room, "wallpaper"));
  o.flooring = (int16_t)jsonNum(jsonKey(room, "flooring"));
}

bool bestiarySummary(int id, PetSummary &o) {
  memset(&o, 0, sizeof o);
  memset(o.moodDay, MOOD_COUNT, sizeof o.moodDay);
  memset(o.flow, 0xFF, sizeof o.flow);
  o.bestGame = -1;
  o.bestScore = -1;
  o.bestWaterDay = -1;
  char *doc = nullptr;
  if (id == 0) {   // the pet being raised: its record as it would be written today
    if (!petAlive() || petNeedsHatch()) return false;
    int days = petDay();
    BestiaryPet p = {petName(), petSpecies(), petBornDay(), days};
    CycleScores cs;
    cycleScore(habitState(), p.born, days, cs);
    doc = (char *)malloc(JSON_MAX);
    if (!doc) return false;
    Json j(doc, JSON_MAX);
    writeRecord(j, 0, p, cs);
    if (!j.ok) { free(doc); return false; }
    BestiaryEntry &e = o.e;
    e.version = 1;
    e.days = (uint8_t)days;
    e.mood = cs.mood;
    e.nOverlays = cs.nOverlays;
    e.species = (int16_t)p.species;
    e.born = p.born;
    memcpy(e.overlay, cs.overlay, sizeof e.overlay);
    memcpy(e.score, cs.score, sizeof e.score);
    strncpy(e.name, p.name, NAME_MAX);
    o.live = true;
  } else {
    loadIndex();
    int i = 0;
    while (i < nIdx && idx[i].id != id) i++;
    if (i == nIdx) return false;
    o.e = idx[i];
    doc = bestiaryRecord(id);
    if (!doc) return true;   // the list's facts, without the details
  }
  readSummary(doc, o);
  free(doc);
  if (o.live && o.e.days >= 1 && o.e.days <= SUMMARY_DAYS)   // today isn't in the log yet
    for (int h = 0; h < HABIT_COUNT; h++) {
      const HabitConfig &c = habitConfig((HabitID)h);
      o.daily[h][o.e.days - 1] = habitToday((HabitID)h);
      o.goal[h][o.e.days - 1] = c.enabled ? (c.goal ? c.goal : 1) : 0;
    }
  if (o.live) {   // and in the top moments
    o.focusMin += habitToday(HABIT_FOCUS);
    o.steps += habitToday(HABIT_STEPS);
    o.showers += habitToday(HABIT_SHOWER);
    o.tidies += habitToday(HABIT_TIDY);
    if (habitToday(HABIT_WATER) > o.bestWater) { o.bestWater = (int16_t)habitToday(HABIT_WATER); o.bestWaterDay = (int8_t)(o.e.days - 1); }
  }
  return true;
}
