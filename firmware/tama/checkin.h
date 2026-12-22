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

// The answers to an item's follow-up questions (CK_ITEM_QS): its strength (1..3, or 1..10 on a
// dial, 0 = not said) and its pick-one / pick-any answers as bits, question after question.
// Kept beside the day's record in its own file, /checkin/YYYYm.bin (124 bytes a day).
struct CkDetail { uint8_t item, sev; uint16_t bits; };
struct CheckInMore {
  uint8_t n, spare[3];
  CkDetail e[30];
};
static_assert(sizeof(CheckInMore) == 124, "CheckInMore is saved as-is");
CkDetail *ckDetail(CheckInMore &m, int item, bool make);  // nullptr if not there (or full)
const CkDetail *ckDetail(const CheckInMore &m, int item);
void ckDetailDrop(CheckInMore &m, int item);
int ckQBit0(int item, int q);   // the first bit of item's q-th question (one / many kinds)
int ckScale(int item);          // the item's strength question: 10 (pain dial), 3 (how bad / strong), 0 (none)
bool ckStrong(int item, int sev);   // 7+ on the dial, or the top of three

void checkinLoad();                                   // at start-up: every saved year into memory
bool checkinGet(int32_t day, CheckIn &out);           // day = tamaDay(); false (and zeroed) if none
void checkinPut(int32_t day, const CheckIn &c, const CheckInMore *more = nullptr);  // stores and saves that year
bool checkinGetMore(int32_t day, CheckInMore &out);   // the follow-up answers; false (and zeroed) if none
void checkinClearAll();                               // tests (memory only)
void checkinErase(int32_t day);                       // as if that day was never checked in (serial console)
// the strongest feeling (spec 12.3), MOOD_NONE if none; with answers, a strong item counts more than a slight one
PetMood checkinFeeling(const CheckIn &c, const CheckInMore *more = nullptr);
// Bringing in days from another app (decision 133): only ever adds. A day already checked in keeps its own
// bleeding, discharge and answers, and gains the items it didn't have. Returns 0 = nothing new, 1 = a new day, 2 = added to.
int checkinMerge(int32_t day, const CheckIn &c, const CheckInMore *more);
// One line of an import: "2026-10-06 FLOW DISCHARGE ITEM[:STRENGTH],ITEM..." (item numbers, or - for none).
// As checkinMerge, or -1 if the line isn't right (nothing is saved). No days after `today`.
int checkinImportLine(const char *line, int32_t today);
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
  // what the symptoms say (spec 13.2, "symptom model"): every check-in item, discharge and spotting is
  // learned against the days before each past period; the last 10 days' check-ins then place today
  bool bySymptoms;     // the symptoms moved the estimate (periodIn and the phases include them)
  int calIn;           // days until the period by the calendar alone
  int signals;         // signals learned well enough to use (seen on 3+ days)
  int clues;           // of those, how many showed up in the last 10 days
  int sure;            // 0..100: how sure the estimate is (the share of belief within ±2 days of it)
};
// the model's belief for one day: how likely a period starts `in` days from today (in = 1..CYCLE_H), sums to 1
#define CYCLE_H 50
const float *cycleBelief(int32_t today);   // nullptr until there are 2 cycles to learn from
const CycleInfo &cycleInfo(int32_t today);

// ------------------------------------------------------------- patterns (spec 13.3)
#define PAT_FEELING 200   // Pattern::item >= this: a feeling (item - PAT_FEELING = PetMood)
struct Pattern {
  uint8_t item;        // CK_* item, or PAT_FEELING + mood
  bool fromEnd;        // counted back from the next period (else from the period start)
  int8_t lo, hi;       // days: from the start (1 = first day) or before the period (1 = the day before)
  uint8_t hits, of;    // cycles it happened in, out of
  uint8_t sev10;       // its usual strength in those days, x10 (65 = 6.5 of 10, 25 = 2.5 of 3); 0 = not asked
  uint8_t peak;        // the day in lo..hi it was strongest on average (0 = unknown)
};
int cyclePatterns(int32_t today, const Pattern *&out);       // every pattern learned
int cycleComingUp(int32_t today, Pattern *out, int max);     // patterns due today .. today+3
const char *patternName(const Pattern &p);                   // "Headache", "Feeling sad"
void patternText(const Pattern &p, char *buf, int n);        // "2-4 days before your period: 3 of 4 cycles"
void patternWhen(const Pattern &p, char *buf, int n);        // "2-4 days before period" / "Cycle days 3-5"
bool patternStrength(const Pattern &p, char *buf, int n);    // "~7/10", "severe", "moderate"; false if unknown

// ------------------------------------------------------------- Attic -> Cycle (spec 12.3, 13.1)
struct CycleCfg {
  uint8_t version;
  uint8_t fertility;     // show the fertile window (default off)
  uint16_t remindMin;    // nudge from this minute of the day if not checked in (0xFFFF = off); default 18:30
};
CycleCfg &cycleCfg();
void cycleCfgSave();
bool checkinNudgeDue();  // now past the reminder time and today has no check-in
