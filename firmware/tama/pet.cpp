#include "pet.h"
#include "hal.h"
#include <stdio.h>
#include <string.h>

static const uint8_t PET_VERSION = 1;
static const char *KEY = "pet";

const char *const MOOD_NAMES[] = {"fine", "happy", "sad", "tired", "hungry", "dirty", "sick"};
const char *const STAGE_NAMES[] = {"Cub", "Juvenile", "Adult"};

static PetSave pet;
static Sprite sprite;
static int day = 1;
static PetMood mood = MOOD_FINE;
static bool asleep = false;
static int16_t triedDex = 0;   // the sprite we last tried to load, so a missing file
static int8_t triedStage = -1; // isn't looked for again every second

static void save() { hal_save(KEY, &pet, sizeof pet); }
static void setRaised(int d) { if (d >= 1 && d <= SPECIES_COUNT) pet.raised[d / 8] |= 1 << (d % 8); }
bool petRaised(int d) { return d >= 1 && d <= SPECIES_COUNT && (pet.raised[d / 8] >> (d % 8)) & 1; }

static bool hasArt(int d) {
  if (!hal_sd_ok()) return true;  // no card: any animal (it shows as a placeholder)
  char path[32];
  snprintf(path, sizeof path, "/animals/c%03d.bin", d);
  return hal_file_exists(path);
}

// A random animal with art on the card, never raised before if there's any left.
static int pickSpecies() {
  static int16_t cand[SPECIES_COUNT];
  for (int pass = 0; pass < 2; pass++) {
    int n = 0;
    for (int d = 1; d <= SPECIES_COUNT; d++)
      if (d != pet.species && !petRaised(d) && hasArt(d)) cand[n++] = d;
    if (n) return cand[hal_random(n)];
    // every animal has been raised: start the "not yet" list over (keep the one just gone)
    hal_log("[pet] every animal has been raised once; starting over\n");
    memset(pet.raised, 0, sizeof pet.raised);
  }
  return 1 + hal_random(SPECIES_COUNT);  // no art at all: still give a pet
}

void petNewCycle(const DateTime &now) {
  if (pet.alive) hal_log("[pet] %s moved out after %d days\n", SPECIES_NAME[pet.species], CYCLE_DAYS);
  pet.species = pickSpecies();
  pet.bornDay = dayNumber(now.y, now.mo, now.d);
  pet.alive = 1;
  pet.cycles++;
  setRaised(pet.species);
  save();
  day = 1;
  triedDex = 0;
  hal_log("[pet] a %s hatched (pet #%d)\n", SPECIES_NAME[pet.species], pet.cycles);
}

void petBegin() {
  memset(&pet, 0, sizeof pet);
  PetSave s;
  if (hal_load(KEY, &s, sizeof s) == sizeof s && s.version == PET_VERSION &&
      (!s.alive || (s.species >= 1 && s.species <= SPECIES_COUNT)))
    pet = s;
  pet.version = PET_VERSION;
  if (pet.alive) hal_log("[pet] %s, pet #%d\n", SPECIES_NAME[pet.species], pet.cycles);
  else hal_log("[pet] no pet yet: one hatches once the clock is set\n");
}

void petUpdate(const DateTime &now, bool timeOk) {
  if (!timeOk) return;  // can't count days without a clock
  if (!pet.alive) petNewCycle(now);
  int32_t today = dayNumber(now.y, now.mo, now.d);
  day = (int)(today - pet.bornDay) + 1;
  if (day > CYCLE_DAYS) { petNewCycle(now); day = 1; }
  if (day < 1) day = 1;  // the clock went backwards
  asleep = now.h >= 22 || now.h < 7;

  uint8_t st = petStage();
  if ((!sprite.loaded || sprite.dex != pet.species || sprite.stage != st) &&
      (triedDex != pet.species || triedStage != st)) {
    triedDex = pet.species;
    triedStage = st;
    sprite.load(pet.species, st);
  }
}

bool petAlive() { return pet.alive; }
int petSpecies() { return pet.species; }
const char *petName() { return pet.alive ? SPECIES_NAME[pet.species] : "Egg"; }
int petDay() { return day; }
uint8_t petStage() { return day <= 10 ? 0 : day <= 20 ? 1 : 2; }
PetMood petMood() { return mood; }
bool petAsleep() { return asleep; }
uint16_t petCycles() { return pet.cycles; }
Sprite &petSprite() { return sprite; }
void petSetMood(PetMood m) { mood = m < MOOD_COUNT ? m : MOOD_FINE; }

void petJumpToDay(int d, const DateTime &now) {
  if (!pet.alive) return;
  pet.bornDay = dayNumber(now.y, now.mo, now.d) - (d - 1);
  save();
}
