// The pet and its 30-day cycle.
//
//   day 1-10 cub, 11-20 juvenile, 21-30 adult (day 1 = the day it hatched)
//   after day 30 it moves out (step 7 will score it and file it in the Bestiary;
//   for now the next pet simply hatches)
//
// A new pet is a random animal, preferring one never raised before. Needs come
// only from Ber's habits (step 4), so the mood is "fine" until then. The pet
// sleeps at night (22:00-07:00).
#pragma once
#include <stdint.h>
#include "clock.h"
#include "sprite.h"
#include "species.h"

#define CYCLE_DAYS 30

enum PetMood : uint8_t { MOOD_FINE, MOOD_HAPPY, MOOD_SAD, MOOD_TIRED, MOOD_HUNGRY, MOOD_DIRTY, MOOD_SICK, MOOD_COUNT };
extern const char *const MOOD_NAMES[];
extern const char *const STAGE_NAMES[];  // "Cub", "Juvenile", "Adult"

struct PetSave {
  uint8_t version;
  uint8_t alive;            // 0 = no pet yet (the clock was never set)
  int16_t species;          // 1..SPECIES_COUNT
  int32_t bornDay;          // dayNumber() of day 1
  uint16_t cycles;          // pets raised so far, this one included
  uint8_t raised[(SPECIES_COUNT + 8) / 8];  // species raised before (bit per dex number)
};

void petBegin();                          // load the saved pet
void petUpdate(const DateTime &now, bool timeOk);  // hatch, grow, move out; call every second or so
bool petAlive();
int petSpecies();
const char *petName();
int petDay();                             // 1..30
uint8_t petStage();                       // 0 cub, 1 juvenile, 2 adult
PetMood petMood();
bool petAsleep();                         // night time
uint16_t petCycles();
bool petRaised(int dex);
Sprite &petSprite();                      // loaded for the current species and stage

// for testing and the serial console
void petSetMood(PetMood m);
void petJumpToDay(int day, const DateTime &now);  // pretend it hatched day-1 days ago
void petNewCycle(const DateTime &now);            // the next pet hatches now
