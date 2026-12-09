// The coin wallet (spec 16.1, decision 25). Coins are permanent: they carry over from pet to
// pet and are only spent in the Market. They come from carnival games, the habit allowance
// and the full-day bonus. Pure C++: tested on the desktop.
#pragma once
#include <stdint.h>

struct Wallet {
  uint8_t version;
  uint32_t coins;              // to spend
  uint32_t lifetimeEarned, lifetimeSpent;
  uint32_t earnedThisCycle;    // for the Bestiary
  int32_t day;                 // the habit day the allowance below belongs to
  uint16_t habitPaid;          // allowance paid today
  uint8_t bonusPaid;           // full-day bonus paid today
};

void walletBegin();
const Wallet &wallet();
uint32_t walletCoins();
void walletEarn(uint32_t n, const char *why);   // games
bool walletSpend(uint32_t n, const char *what);  // false (and nothing spent) if there aren't enough
void walletNewCycle();                           // a new pet: earnedThisCycle starts again
// Pays (or takes back) today's habit allowance and full-day bonus so they match today's logs.
// Call after the habits update. Returns true if the balance changed.
bool walletHabitsUpdate();
// The last change, for the HUD's "+3" (amount 0 = none yet; ms = hal_millis() then).
int walletLastChange(uint32_t &ms);
bool walletFullDayJustNow(uint32_t &ms);         // the bonus was paid at ms (for a cheer)
void walletReset();                              // tests
