// Ber's habits: what's been logged today, and which ones are due (spec 9, 10; SPEC v1.1).
//
//   Water, Food, Coffee, Teeth   a daily goal spread over the waking hours ("slots"): due when
//                                today's count is behind where it should be by now
//   Shower, Tidy                 due 36 h / 72 h (settable) after the last one
//   Focus                        due once, at the middle of the waking hours, if none today
//   Entertainment                1..N random times a day (N settable, 2); a carnival game clears it
//   Steps                        counted only (no reminder); off by default
//
// Every habit can be turned off (no need, no scoring) or have its reminders turned off
// (still logged, never due). The day rolls over at 04:00; each day's counts go into the
// pet's 30-day log. Pure C++: tested on the desktop.
#pragma once
#include <stdint.h>
#include "clock.h"

enum HabitID : uint8_t {
  HABIT_WATER, HABIT_FOOD, HABIT_COFFEE, HABIT_TEETH, HABIT_SHOWER, HABIT_TIDY,
  HABIT_FOCUS, HABIT_ENTERTAIN, HABIT_STEPS, HABIT_COUNT, HABIT_NONE = 0xFF
};
extern const char *const HABIT_NAMES[];    // "Water" ...
extern const char *const HABIT_NEED[];     // one word for the HUD: "Thirsty", "Hungry" ...
extern const HabitID HABIT_PRIORITY[];     // the order needs are shown in (HABIT_COUNT - 1 entries)

// What each habit's goal means, for the settings screen.
struct HabitGoalRange { uint16_t min, max, step; const char *unit; bool every; };
const HabitGoalRange &habitGoalRange(HabitID h);
void habitGoalText(HabitID h, uint16_t goal, char *out, int n);  // "9 a day", "every 36 h", "30 min a day"

struct HabitConfig {
  uint8_t enabled;
  uint8_t reminders;
  uint16_t goal;             // per day: count (water food coffee teeth), minutes (focus), steps;
                             // shower / tidy: every this many hours; entertainment: up to this many times a day
};

#define HABIT_LOG_DAYS 30
struct HabitState {
  uint8_t version;
  int32_t day;               // tamaDay() that `today` belongs to
  uint16_t today[HABIT_COUNT];
  uint32_t lastShower, lastTidy;   // dtSecs()
  uint16_t boredAt[3];       // today's entertainment times, minutes after waking (0xFFFF = none)
  uint8_t bored;             // an entertainment time has passed and no game since
  uint8_t boredDone;         // how many of today's times have gone off
  uint16_t log[HABIT_LOG_DAYS][HABIT_COUNT];   // the pet's days so far (index 0 = day 1)
  uint16_t goalLog[HABIT_LOG_DAYS][HABIT_COUNT];  // the goal that day (0 = habit off)
};

void habitsBegin(const DateTime &now, bool timeOk);
// Files the days since the last update in the log, numbered for a pet on `petDay` today: the
// pet moving out calls it first, so its last day is in its record.
void habitsCatchUp(const DateTime &now, int petDay, uint16_t wakeMin, uint16_t sleepMin);
void habitsNewCycle();                     // a new pet: its 30-day log starts empty
// Call every second or so. petDay = the pet's day of its cycle (1..30), for the log.
// Returns true if anything a screen shows changed (a need, a count, the day).
bool habitsUpdate(const DateTime &now, bool timeOk, int petDay, uint16_t wakeMin, uint16_t sleepMin,
                  bool asleep);

const HabitConfig &habitConfig(HabitID h);
void habitSetConfig(HabitID h, const HabitConfig &c);
uint16_t habitToday(HabitID h);
uint32_t habitLastTs(HabitID h);           // shower / tidy: dtSecs() of the last one (0 = never)
const HabitState &habitState();

void habitLog(HabitID h, const DateTime &now, uint16_t amount = 1);   // +1 (or minutes / steps)
bool habitUndo();                          // take back the last habitLog (true if there was one)
void habitSetToday(HabitID h, uint16_t count);  // edit today's count by hand
void habitSetLast(HabitID h, uint32_t ts);       // shower / tidy: when the last one was, by hand

bool habitDue(HabitID h);                  // needs doing now (reminders on, awake, in waking hours)
HabitID habitTopNeed();                    // the most pressing due habit, or HABIT_NONE
int habitDueCount();
uint8_t habitFaceAction();                 // the pet's face for a due need (ACT_*), or 0xFF for none
HabitID habitFaceNeed();                  // the need behind that face, or HABIT_NONE
bool habitMessy();                         // tidy is overdue (the room looks messy even at night)
bool habitSmelly();                        // shower is overdue (stink lines even at night)

// Coins (decision 25): what today's logs are worth, and whether today is a full day.
// Both follow today's counts, so an undo or an edit takes coins back.
int habitCoinsToday();                     // the allowance, without the full-day bonus
bool habitDayComplete();                   // every habit that's on is met: the full-day bonus
#define HABIT_FULL_DAY_COINS 10

// The slot rule, exposed for the tests: how many should be done by `minutesAwake` into a
// waking day `wakingMins` long, for a goal of `goal`.
int habitExpected(int goal, int minutesAwake, int wakingMins);
