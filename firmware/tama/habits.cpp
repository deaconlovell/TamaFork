#include "habits.h"
#include "sound.h"
#include "hal.h"
#include "sprite.h"
#include <string.h>
#include <stdio.h>

static const uint8_t STATE_VERSION = 2, CONFIG_VERSION = 2;
static const char *STATE_KEY = "habits", *CONFIG_KEY = "hcfg";


const char *const HABIT_NAMES[HABIT_COUNT] = {"Water", "Food", "Coffee", "Teeth", "Shower",
                                              "Tidy", "Focus", "Entertainment", "Steps"};
const char *const HABIT_NEED[HABIT_COUNT] = {"Thirsty", "Hungry", "Coffee", "Teeth", "Stinky",
                                             "Messy", "Focus", "Bored", "Steps"};
const HabitID HABIT_PRIORITY[HABIT_COUNT - 1] = {HABIT_TEETH, HABIT_SHOWER, HABIT_WATER, HABIT_FOOD,
                                                 HABIT_COFFEE, HABIT_FOCUS, HABIT_TIDY, HABIT_ENTERTAIN};

static const HabitConfig DEFAULTS[HABIT_COUNT] = {
    {1, 1, 9}, {1, 1, 3}, {1, 1, 3}, {1, 1, 2}, {1, 1, 36}, {1, 1, 72}, {1, 1, 30}, {1, 1, 2}, {0, 0, 8000}};

static const HabitGoalRange RANGES[HABIT_COUNT] = {
    {1, 20, 1, "a day", false},   {1, 8, 1, "a day", false},      {1, 10, 1, "a day", false},
    {1, 5, 1, "a day", false},    {12, 96, 6, "h", true},         {24, 168, 12, "h", true},
    {5, 240, 5, "min a day", false}, {1, 3, 1, "a day", false},  {1000, 30000, 500, "steps a day", false}};

const HabitGoalRange &habitGoalRange(HabitID h) { return RANGES[h < HABIT_COUNT ? h : 0]; }
void habitGoalText(HabitID h, uint16_t goal, char *out, int n) {
  const HabitGoalRange &r = habitGoalRange(h);
  if (r.every) snprintf(out, n, "every %u %s", goal, r.unit);
  else if (h == HABIT_ENTERTAIN) snprintf(out, n, "up to %u %s", goal, r.unit);
  else snprintf(out, n, "%u %s", goal, r.unit);
}

static struct { uint8_t version; HabitConfig h[HABIT_COUNT]; } cfg;
static HabitState st;
static bool due[HABIT_COUNT];
static bool messy = false, smelly = false;
static struct {
  bool valid;
  HabitID h;
  uint16_t amount;
  uint32_t prevTs;
  uint8_t prevBored;
} lastLog;

static void saveState() { hal_save(STATE_KEY, &st, sizeof st); }

const HabitConfig &habitConfig(HabitID h) { return cfg.h[h]; }
void habitSetConfig(HabitID h, const HabitConfig &c) {
  cfg.h[h] = c;
  hal_save(CONFIG_KEY, &cfg, sizeof cfg);
}
uint16_t habitToday(HabitID h) { return st.today[h]; }
uint32_t habitLastTs(HabitID h) { return h == HABIT_SHOWER ? st.lastShower : h == HABIT_TIDY ? st.lastTidy : 0; }
const HabitState &habitState() { return st; }

int habitExpected(int goal, int minutesAwake, int wakingMins) {
  if (goal <= 0 || wakingMins <= 0 || minutesAwake <= 0) return 0;
  int e = (int)((int32_t)minutesAwake * goal / wakingMins);  // = floor(minutesAwake / (wakingMins / goal))
  return e > goal ? goal : e;
}

// Today's 1-2 entertainment times, as minutes after waking (spread over the middle of the day).
static void pickBoredTimes(int wakingMins) {
  int most = cfg.h[HABIT_ENTERTAIN].goal < 1 ? 1 : cfg.h[HABIT_ENTERTAIN].goal > 3 ? 3 : cfg.h[HABIT_ENTERTAIN].goal;
  int n = 1 + (int)hal_random(most);
  int lo = 60, hi = wakingMins - 60;
  if (hi <= lo) { lo = 0; hi = wakingMins > 1 ? wakingMins : 1; }
  for (int k = 0; k < 3; k++) st.boredAt[k] = k < n ? (uint16_t)(lo + hal_random(hi - lo)) : 0xFFFF;
  for (int a = 0; a < n; a++)  // earliest first
    for (int b = a + 1; b < n; b++)
      if (st.boredAt[b] < st.boredAt[a]) { uint16_t t = st.boredAt[a]; st.boredAt[a] = st.boredAt[b]; st.boredAt[b] = t; }
  st.boredDone = 0;
  st.bored = 0;
}

static int wakingMinutes(uint16_t wakeMin, uint16_t sleepMin) {
  int w = (sleepMin - wakeMin + 1440) % 1440;
  return w ? w : 1440;
}

void habitsBegin(const DateTime &now, bool timeOk) {
  memset(&cfg, 0, sizeof cfg);
  if (!(hal_load(CONFIG_KEY, &cfg, sizeof cfg) == sizeof cfg && cfg.version == CONFIG_VERSION)) {
    cfg.version = CONFIG_VERSION;
    memcpy(cfg.h, DEFAULTS, sizeof DEFAULTS);
  }
  memset(&st, 0, sizeof st);
  if (!(hal_load(STATE_KEY, &st, sizeof st) == sizeof st && st.version == STATE_VERSION)) {
    memset(&st, 0, sizeof st);
    st.version = STATE_VERSION;
    st.boredAt[0] = st.boredAt[1] = st.boredAt[2] = 0xFFFF;
  }
  if (timeOk && !st.lastShower) st.lastShower = st.lastTidy = dtSecs(now);  // nothing due at once
  memset(due, 0, sizeof due);
  lastLog.valid = false;
}

void habitsNewCycle() {
  memset(st.log, 0, sizeof st.log);
  memset(st.goalLog, 0, sizeof st.goalLog);
  saveState();
}

// The day changed (at 04:00, or several days at once after being off): file the old
// day's counts in the pet's log and start today from zero.
static void rollover(int32_t today, int petDay, int wakingMins) {
  for (int32_t d = st.day; d < today; d++) {
    int idx = petDay - (int)(today - d);  // that day's place in the pet's cycle (1..30)
    if (idx >= 1 && idx <= HABIT_LOG_DAYS)
      for (int h = 0; h < HABIT_COUNT; h++) {
        st.log[idx - 1][h] = d == st.day ? st.today[h] : 0;
        st.goalLog[idx - 1][h] = cfg.h[h].enabled ? (cfg.h[h].goal ? cfg.h[h].goal : 1) : 0;
      }
  }
  memset(st.today, 0, sizeof st.today);
  st.day = today;
  pickBoredTimes(wakingMins);
  lastLog.valid = false;
  saveState();
}

void habitsCatchUp(const DateTime &now, int petDay, uint16_t wakeMin, uint16_t sleepMin) {
  int32_t today = tamaDay(now);
  if (st.day && today > st.day) rollover(today, petDay, wakingMinutes(wakeMin, sleepMin));
}

bool habitsUpdate(const DateTime &now, bool timeOk, int petDay, uint16_t wakeMin, uint16_t sleepMin, bool asleep) {
  if (!timeOk) return false;
  bool changed = false;
  int wm = wakingMinutes(wakeMin, sleepMin);
  int32_t today = tamaDay(now);
  if (!st.lastShower) st.lastShower = st.lastTidy = dtSecs(now);
  if (st.day == 0) { st.day = today; pickBoredTimes(wm); saveState(); changed = true; }
  else if (today > st.day) { rollover(today, petDay, wm); changed = true; }

  int nowMin = now.h * 60 + now.mi;
  int awakeFor = (nowMin - wakeMin + 1440) % 1440;   // minutes since the learned wake time
  bool waking = awakeFor < wm && !asleep;
  uint32_t secs = dtSecs(now);

  // entertainment: today's times go off one by one
  if (waking && st.boredDone < 3 && st.boredAt[st.boredDone] != 0xFFFF && awakeFor >= st.boredAt[st.boredDone]) {
    st.bored = 1;
    st.boredDone++;
    saveState();
    changed = true;
  }

  bool m = cfg.h[HABIT_TIDY].enabled && secs - st.lastTidy > cfg.h[HABIT_TIDY].goal * 3600u;
  bool s = cfg.h[HABIT_SHOWER].enabled && secs - st.lastShower > cfg.h[HABIT_SHOWER].goal * 3600u;
  if (m != messy || s != smelly) changed = true;
  messy = m;
  smelly = s;

  for (int i = 0; i < HABIT_COUNT; i++) {
    HabitID h = (HabitID)i;
    const HabitConfig &c = cfg.h[h];
    bool d = false;
    if (c.enabled && c.reminders && waking) {
      switch (h) {
        case HABIT_WATER: case HABIT_FOOD: case HABIT_COFFEE: case HABIT_TEETH:
          d = st.today[h] < habitExpected(c.goal, awakeFor, wm);
          break;
        case HABIT_SHOWER: d = smelly; break;
        case HABIT_TIDY: d = messy; break;
        case HABIT_FOCUS: d = awakeFor >= wm / 2 && st.today[h] == 0; break;
        case HABIT_ENTERTAIN: d = st.bored; break;
        default: break;  // steps: never a reminder
      }
    }
    if (d != due[h]) { due[h] = d; changed = true; }
  }
  return changed;
}

void habitLog(HabitID h, const DateTime &now, uint16_t amount) {
  if (h >= HABIT_COUNT) return;
  lastLog = {true, h, amount, habitLastTs(h), st.bored};
  st.today[h] = st.today[h] + amount > 0xFFFF ? 0xFFFF : st.today[h] + amount;
  if (h == HABIT_SHOWER) { st.lastShower = dtSecs(now); smelly = false; }
  if (h == HABIT_TIDY) { st.lastTidy = dtSecs(now); messy = false; }
  if (h == HABIT_ENTERTAIN) st.bored = 0;
  soundPlay(due[h] ? SFX_NEED_MET : SFX_LOG);   // a need that was showing: met
  due[h] = false;  // re-checked on the next update
  saveState();
  hal_log("[habit] %s +%u (today %u)\n", HABIT_NAMES[h], amount, st.today[h]);
}

bool habitUndo() {
  if (!lastLog.valid) return false;
  HabitID h = lastLog.h;
  st.today[h] = st.today[h] > lastLog.amount ? st.today[h] - lastLog.amount : 0;
  if (h == HABIT_SHOWER) st.lastShower = lastLog.prevTs;
  if (h == HABIT_TIDY) st.lastTidy = lastLog.prevTs;
  if (h == HABIT_ENTERTAIN) st.bored = lastLog.prevBored;
  lastLog.valid = false;
  saveState();
  hal_log("[habit] undid %s (today %u)\n", HABIT_NAMES[h], st.today[h]);
  return true;
}

void habitSetToday(HabitID h, uint16_t count) {
  if (h >= HABIT_COUNT) return;
  st.today[h] = count;
  lastLog.valid = false;
  saveState();
}

void habitSetLast(HabitID h, uint32_t ts) {
  if (h == HABIT_SHOWER) st.lastShower = ts;
  else if (h == HABIT_TIDY) st.lastTidy = ts;
  else return;
  lastLog.valid = false;
  saveState();
}

bool habitDue(HabitID h) { return h < HABIT_COUNT && due[h]; }
HabitID habitTopNeed() {
  for (HabitID h : HABIT_PRIORITY)
    if (due[h]) return h;
  return HABIT_NONE;
}
int habitDueCount() {
  int n = 0;
  for (int h = 0; h < HABIT_COUNT; h++) n += due[h];
  return n;
}
HabitID habitFaceNeed() {
  for (HabitID h : HABIT_PRIORITY)
    if (due[h] && (h == HABIT_SHOWER || h == HABIT_WATER || h == HABIT_FOOD || h == HABIT_COFFEE)) return h;
  return HABIT_NONE;
}
uint8_t habitFaceAction() {
  for (HabitID h : HABIT_PRIORITY) {
    if (!due[h]) continue;
    if (h == HABIT_SHOWER) return ACT_DIRTY;
    if (h == HABIT_WATER || h == HABIT_FOOD) return ACT_HUNGRY;
    if (h == HABIT_COFFEE) return ACT_TIRED;
  }
  return 0xFF;
}
int habitCoinsToday() {
  int n = 0;
  for (int i = 0; i < HABIT_COUNT; i++) {
    const HabitConfig &c = cfg.h[i];
    if (!c.enabled) continue;
    int t = st.today[i];
    switch (i) {
      case HABIT_WATER: case HABIT_FOOD: case HABIT_COFFEE: case HABIT_TEETH:
        n += t < c.goal ? t : c.goal;
        break;
      case HABIT_FOCUS: n += (t < c.goal ? t : c.goal) / 10; break;
      case HABIT_SHOWER: case HABIT_TIDY: n += t ? 3 : 0; break;
      case HABIT_STEPS: n += c.goal && t >= c.goal ? 5 : 0; break;
      default: break;  // entertainment: the games pay
    }
  }
  return n;
}

bool habitDayComplete() {
  int on = 0;
  for (int i = 0; i < HABIT_COUNT; i++) {
    const HabitConfig &c = cfg.h[i];
    if (!c.enabled) continue;
    on++;
    int t = st.today[i];
    switch (i) {
      case HABIT_WATER: case HABIT_FOOD: case HABIT_COFFEE: case HABIT_TEETH: case HABIT_FOCUS: case HABIT_STEPS:
        if (t < c.goal) return false;
        break;
      case HABIT_SHOWER: if (smelly) return false; break;
      case HABIT_TIDY: if (messy) return false; break;
      case HABIT_ENTERTAIN: if (st.bored) return false; break;
      default: break;
    }
  }
  return on > 0;
}

bool habitMessy() { return messy; }
bool habitSmelly() { return smelly; }
