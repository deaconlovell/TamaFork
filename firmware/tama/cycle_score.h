// The end of a pet's 30 days (spec 11.1-11.4): how well each habit was kept, the overlays that
// earns, and the mood it showed most. Pure C++: tested on the desktop.
//
//   counted habits (water, food, coffee, teeth, focus, steps): done / goal, over the days the habit was on
//   shower, tidy: done / expected, expected = 24 / the hours between them, each day it was on
//   entertainment: not scored
//
// Overlays: up to two habits scored 80% or more (best first), and up to two at 40% or less (worst
// first). The dominant mood is the feeling the check-ins showed on most days (a tie goes to the
// one shown most recently); none: meh.
#pragma once
#include <stdint.h>
#include "habits.h"
#include "pet.h"

#define SCORE_NONE (-1)        // not scored (off all cycle, or entertainment)
#define OVERLAY_MAX 4
#define OVERLAY_GOOD_AT 80
#define OVERLAY_BAD_AT 40

// An overlay is a habit and a side: id = habit * 2 + (bad ? 1 : 0).
uint8_t overlayId(HabitID h, bool bad);
HabitID overlayHabit(uint8_t id);
bool overlayBad(uint8_t id);
const char *overlayName(uint8_t id);   // "Hydration Glow", "Stink Lines" ...

struct CycleScores {
  int8_t score[HABIT_COUNT];   // 0..100, or SCORE_NONE
  uint8_t nOverlays;
  uint8_t overlay[OVERLAY_MAX];   // good ones first (best first), then bad ones (worst first)
  uint8_t mood;                // PetMood: the dominant mood
  uint8_t moodDays;            // days it was the feeling
  uint8_t days;                // days lived (scored over)
};

// One habit's score over the first `days` days of the log; SCORE_NONE if it was never on.
int habitScore(const HabitState &st, HabitID h, int days);
// The dominant mood over the check-ins from bornDay for `days` days (spec 11.4); MOOD_MEH if none.
PetMood dominantMood(int32_t bornDay, int days, int *count = nullptr);
// Everything at once.
void cycleScore(const HabitState &st, int32_t bornDay, int days, CycleScores &out);
