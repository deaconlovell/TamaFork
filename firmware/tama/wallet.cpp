#include "wallet.h"
#include "sound.h"
#include <string.h>
#include "hal.h"
#include "habits.h"

static const char *KEY = "wallet";
static const uint8_t VERSION = 1;
static Wallet w;
static int lastChange = 0;
static uint32_t lastChangeMs = 0, bonusMs = 0;
static bool bonusNew = false;

static void save() { hal_save(KEY, &w, sizeof w); }

void walletBegin() {
  if (hal_load(KEY, &w, sizeof w) != sizeof w || w.version != VERSION) {
    memset(&w, 0, sizeof w);
    w.version = VERSION;
  }
  hal_log("[coins] %lu in the wallet\n", (unsigned long)w.coins);
}

void walletReset() {
  memset(&w, 0, sizeof w);
  w.version = VERSION;
  lastChange = 0;
  bonusNew = false;
  save();
}

const Wallet &wallet() { return w; }
uint32_t walletCoins() { return w.coins; }

static void change(int n) {
  if (!n) return;
  if (n > 0) {
    soundPlay(SFX_COIN);
    w.coins += n;
    w.lifetimeEarned += n;
    w.earnedThisCycle += n;
  } else {
    // taking an allowance back: never below zero (it may already be spent)
    uint32_t back = (uint32_t)-n;
    if (back > w.coins) back = w.coins;
    w.coins -= back;
    w.lifetimeEarned = w.lifetimeEarned > back ? w.lifetimeEarned - back : 0;
    w.earnedThisCycle = w.earnedThisCycle > back ? w.earnedThisCycle - back : 0;
  }
  lastChange = n;
  lastChangeMs = hal_millis();
}

void walletEarn(uint32_t n, const char *why) {
  if (!n) return;
  change((int)n);
  save();
  hal_log("[coins] +%lu (%s): %lu\n", (unsigned long)n, why, (unsigned long)w.coins);
}

bool walletSpend(uint32_t n, const char *what) {
  if (n > w.coins) return false;
  w.coins -= n;
  w.lifetimeSpent += n;
  lastChange = -(int)n;
  lastChangeMs = hal_millis();
  save();
  hal_log("[coins] -%lu (%s): %lu\n", (unsigned long)n, what, (unsigned long)w.coins);
  return true;
}

void walletNewCycle() {
  w.earnedThisCycle = 0;
  save();
}

bool walletHabitsUpdate() {
  const HabitState &st = habitState();
  if (!st.day) return false;
  if (st.day != w.day) {  // a new day: yesterday's allowance stays paid
    w.day = st.day;
    w.habitPaid = 0;
    w.bonusPaid = 0;
    save();
  }
  int owed = habitCoinsToday();
  bool full = habitDayComplete();
  int d = owed - w.habitPaid + (full ? HABIT_FULL_DAY_COINS : 0) - (w.bonusPaid ? HABIT_FULL_DAY_COINS : 0);
  if (!d) return false;
  if (full && !w.bonusPaid) { bonusNew = true; bonusMs = hal_millis(); }
  change(d);
  w.habitPaid = owed;
  w.bonusPaid = full;
  save();
  hal_log("[coins] habits %+d%s: %lu\n", d, full ? " (full day!)" : "", (unsigned long)w.coins);
  return true;
}

int walletLastChange(uint32_t &ms) {
  ms = lastChangeMs;
  return lastChange;
}

bool walletFullDayJustNow(uint32_t &ms) {
  ms = bonusMs;
  return bonusNew;
}
