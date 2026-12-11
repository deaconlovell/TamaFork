// The pet and its 30-day cycle.
//
//   day 1-10 baby, 11-20 little guy, 21-30 adult (day 1 = the day it hatched; days start at 04:00)
//   after day 30 it moves out (step 7 will score it and file it in the Bestiary;
//   for now the next pet simply hatches)
//
// A new pet is a random creature (real animal or fantasy legend), preferring one never
// raised before. It hatches from an egg, gets a name, and shows an animation when it grows.
//
// The pet has no needs of its own: its look reflects only the mood Ber last logged and
// (step 4) any habits not yet met. It sleeps only when put to bed, and the waking hours
// are learned from those nights.
#pragma once
#include <stdint.h>
#include "clock.h"
#include "sprite.h"
#include "species.h"

#define CYCLE_DAYS 30
#define NAME_MAX 8

// The 12 moods Ber can log (spec section 12). MOOD_NONE = nothing logged yet this pet.
enum PetMood : uint8_t {
  MOOD_HAPPY, MOOD_SAD, MOOD_ANGRY, MOOD_ANXIOUS, MOOD_CALM, MOOD_EXCITED,
  MOOD_TIRED, MOOD_BORED, MOOD_GRATEFUL, MOOD_STRESSED, MOOD_LOVED, MOOD_MEH,
  MOOD_COUNT, MOOD_NONE = 0xFF
};
extern const char *const MOOD_NAMES[];   // "happy" ... "meh"
extern const char *const MOOD_LABELS[];  // "Happy" ... "Meh"
extern const char *const STAGE_NAMES[];  // "Baby", "Little guy", "Adult"
uint8_t moodAction(PetMood m);           // the sprite action that shows a mood

struct PetSave {
  uint8_t version;
  uint8_t alive;            // 0 = no pet yet (the clock was never set)
  int16_t species;          // 1..SPECIES_COUNT
  int32_t bornDay;          // tamaDay() of day 1
  uint16_t cycles;          // pets raised so far, this one included
  uint8_t raised[(SPECIES_COUNT + 8) / 8];  // species raised before (bit per dex number)
  char name[NAME_MAX + 1];  // "" until named
  uint8_t hatched;          // the hatch animation has been seen
  uint8_t shownStage;       // the stage the last evolution animation showed (0 baby)
  uint8_t mood;             // last logged PetMood, MOOD_NONE if none
  uint8_t asleep;           // put to bed
  uint32_t wakeAt;          // dtSecs() when bedroom sleep ends
};

// Waking hours, learned from bedroom sleep (spec 6.2). Kept across pets.
struct Schedule {
  uint8_t version;
  uint8_t n;                // nights recorded (up to 7)
  uint16_t wakeMin[7];      // minute of day, newest first
  uint16_t sleepMin[7];
  uint16_t lastSleepDurMin; // the bedroom picker's starting value
};

void petBegin();                          // load the saved pet
void petUpdate(const DateTime &now, bool timeOk);  // hatch, grow, wake, move out; call every second or so
bool petAlive();
int petSpecies();
const char *petName();                    // its name, or the species until it has one
const char *petSpeciesName();
bool petNamed();
void petSetName(const char *name);
int petDay();                             // 1..30
int32_t petBornDay();                     // tamaDay() of day 1
int petFarewell();                        // a pet that moved out (its Bestiary id) waiting for its goodbye, else 0
void petFarewellShown();
uint8_t petStage();                       // 0 baby, 1 little guy, 2 adult
bool petNeedsHatch();                     // a new pet whose hatch hasn't been shown yet
void petHatchShown();
bool petNeedsEvolve();                    // grew since the last evolution animation
void petEvolveShown();
PetMood petMood();
void petLogMood(PetMood m);               // the mood form (step 5) and the serial console
bool petAsleep();                         // put to bed and not woken yet
void petPutToBed(const DateTime &now, int minutes);
void petWake(const DateTime &now);        // the timer ran out, or Ber woke it early
uint16_t petCycles();
bool petRaised(int dex);
Sprite &petSprite();                      // loaded for the current species and stage
const Schedule &petSchedule();
uint16_t petWakeMinute();                 // learned (average of the last 7), default 07:00
uint16_t petSleepMinute();                // default 23:00

// for testing and the serial console
void petJumpToDay(int day, const DateTime &now);  // pretend it hatched day-1 days ago
void petNewCycle(const DateTime &now);            // the next pet hatches now
uint16_t circularMean(const uint16_t *mins, int n);  // average of times of day, across midnight
