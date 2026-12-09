// The daily check-in (spec 12) and what the device learns from it (spec 13).
// Pure C++ on top of hal_data_*: the tests drive it directly.
#pragma once
#include <stdint.h>
#include "checkin_items.h"
#include "pet.h"

// One day's check-in. Saved as-is: the layout never changes (40 bytes).
struct CheckIn {
  uint8_t logged;      // 1 = checked in that day
  uint8_t flow;        // 0 None .. 5 Flooding (CK_FLOW)
  uint8_t discharge;   // 0 None .. 5 Egg-white (CK_DIS)
  uint8_t spare;
  uint32_t cats;       // bit per CK_CAT_*: the categories picked
  uint8_t items[32];   // bit per CK_* item
};
static_assert(sizeof(CheckIn) == 40, "CheckIn is saved as-is");

inline bool ckHas(const CheckIn &c, int i) { return c.items[i >> 3] >> (i & 7) & 1; }
inline void ckSet(CheckIn &c, int i, bool on) {
  if (on) c.items[i >> 3] |= 1 << (i & 7);
  else c.items[i >> 3] &= ~(1 << (i & 7));
}
inline bool ckCat(const CheckIn &c, int k) { return c.cats >> k & 1; }

void checkinLoad();                                   // at start-up: every saved year into memory
bool checkinGet(int32_t day, CheckIn &out);           // day = tamaDay(); false (and zeroed) if none
void checkinPut(int32_t day, const CheckIn &c);       // stores and saves that year's file
void checkinClearAll();                               // tests (memory only)
void checkinErase(int32_t day);                       // as if that day was never checked in (serial console)
PetMood checkinFeeling(const CheckIn &c);             // the strongest feeling (spec 12.3), MOOD_NONE if none
uint32_t checkinVersion();                            // changes whenever any check-in is saved

// ------------------------------------------------------------- learning (spec 13.2)
enum CyclePhase : uint8_t { PH_NONE, PH_MENSTRUAL, PH_FOLLICULAR, PH_OVULATORY, PH_LUTEAL };
extern const char *const PHASE_NAMES[];               // "", "Menstrual", "Follicular", "Ovulatory", "Luteal"

struct CycleInfo {
  bool known;          // at least one period logged
  int cycles;          // complete cycles learned from
  int cycleDay;        // 1 = the first day of the last period
  int cycleLen, periodLen, luteal, spread;   // learned (or the defaults 28 / 5 / 14)
  int ovDay;           // cycle day of ovulation (predicted or detected)
  bool ovSeen;         // ovulation was spotted from the signs this cycle
  uint8_t phase;       // CyclePhase today
  int phaseDay, phaseLen;   // "day 3 of ~5"
  uint8_t nextPhase;
  int nextIn;          // days until the next phase starts
  int periodIn, periodLo, periodHi;  // days until the next period (and its range)
  int lateBy;          // > 0: the period is this many days later than predicted
  int fertileFrom, fertileTo;        // days from today (can be negative)
  int ring[4];         // cycle days where follicular, ovulatory and luteal start, and the length (for the ring)
};
const CycleInfo &cycleInfo(int32_t today);

// ------------------------------------------------------------- patterns (spec 13.3)
#define PAT_FEELING 200   // Pattern::item >= this: a feeling (item - PAT_FEELING = PetMood)
struct Pattern {
  uint8_t item;        // CK_* item, or PAT_FEELING + mood
  bool fromEnd;        // counted back from the next period (else from the period start)
  int8_t lo, hi;       // days: from the start (1 = first day) or before the period (1 = the day before)
  uint8_t hits, of;    // cycles it happened in, out of
};
int cyclePatterns(int32_t today, const Pattern *&out);       // every pattern learned
int cycleComingUp(int32_t today, Pattern *out, int max);     // patterns due today .. today+3
const char *patternName(const Pattern &p);                   // "Headache", "Feeling sad"
void patternText(const Pattern &p, char *buf, int n);        // "2-4 days before your period: 3 of 4 cycles"
void patternWhen(const Pattern &p, char *buf, int n);        // "2-4 days before period" / "Cycle days 3-5"

// ------------------------------------------------------------- Attic -> Cycle (spec 12.3, 13.1)
struct CycleCfg {
  uint8_t version;
  uint8_t fertility;     // show the fertile window (default off)
  uint16_t remindMin;    // nudge from this minute of the day if not checked in (0xFFFF = off); default 18:30
};
CycleCfg &cycleCfg();
void cycleCfgSave();
bool checkinNudgeDue();  // now past the reminder time and today has no check-in
