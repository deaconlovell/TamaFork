#include "pet.h"
#include "bestiary.h"
#include "habits.h"
#include "wallet.h"
#include "items.h"
#include "games.h"
#include "species_pool.h"
#include "hal.h"
#include <stdio.h>
#include <string.h>

static const uint8_t PET_VERSION = 2;
static const uint8_t SCHED_VERSION = 1;
static const char *KEY = "pet";
static const char *SCHED_KEY = "sched";
static const char *BYE_KEY = "bye";   // the Bestiary id of a pet that moved out and hasn't said goodbye yet
static uint16_t farewell = 0;

const char *const MOOD_NAMES[] = {"happy", "sad", "angry", "anxious", "calm", "excited",
                                  "tired", "bored", "grateful", "stressed", "loved", "meh"};
const char *const MOOD_LABELS[] = {"Happy", "Sad", "Angry", "Anxious", "Calm", "Excited",
                                   "Tired", "Bored", "Grateful", "Stressed", "Loved", "Meh"};
const char *const STAGE_NAMES[] = {"Baby", "Little guy", "Adult"};

uint8_t moodAction(PetMood m) {
  static const uint8_t a[MOOD_COUNT] = {
      ACT_HAPPY, ACT_SAD,   ACT_ATTACK, ACT_HURT, ACT_BREATH, ACT_HOP,
      ACT_TIRED, ACT_SIT,   ACT_NOD,    ACT_HURT, ACT_HAPPY,  ACT_IDLE};
  return m < MOOD_COUNT ? a[m] : ACT_IDLE;
}

static PetSave pet;
static Schedule sched;
static Sprite sprite;
static int day = 1;
static int16_t triedDex = 0;   // the sprite we last tried to load, so a missing file
static int8_t triedStage = -1; // isn't looked for again every second

static void save() { hal_save(KEY, &pet, sizeof pet); }
static void saveSched() { hal_save(SCHED_KEY, &sched, sizeof sched); }
static void setRaised(int d) { if (d >= 1 && d <= SPECIES_COUNT) pet.raised[d / 8] |= 1 << (d % 8); }
bool petRaised(int d) { return d >= 1 && d <= SPECIES_COUNT && (pet.raised[d / 8] >> (d % 8)) & 1; }

static bool hasArt(int d) {
  if (!hal_sd_ok()) return true;  // no card: any creature (it shows as a placeholder)
  char path[32];
  snprintf(path, sizeof path, "/animals/c%03d.bin", d);
  return hal_file_exists(path);
}

// A random creature with art on the card, never raised before if there's any left.
static int pickSpecies() {
  static int16_t cand[SPECIES_COUNT];
  for (int pass = 0; pass < 2; pass++) {
    int n = 0;
    for (int d = 1; d <= SPECIES_COUNT; d++)
      if (d != pet.species && !petRaised(d) && !speciesRetired(d) && hasArt(d)) cand[n++] = d;
    if (n) return cand[hal_random(n)];
    // every creature has been raised: start the "not yet" list over (keep the one just gone)
    hal_log("[pet] every creature has been raised once; starting over\n");
    memset(pet.raised, 0, sizeof pet.raised);
  }
  return 1 + hal_random(SPECIES_COUNT);  // no art at all: still give a pet
}

void petNewCycle(const DateTime &now) {
  if (pet.alive) {   // it moves into the Bestiary, scored, before its logs are wiped (spec 11.5)
    int lived = (int)(tamaDay(now) - pet.bornDay) + 1;
    habitsCatchUp(now, lived, petWakeMinute(), petSleepMinute());   // its last day's counts, into its log
    if (lived > CYCLE_DAYS) lived = CYCLE_DAYS;
    if (lived < 1) lived = 1;
    hal_log("[pet] %s moved out after %d days\n", petName(), lived);
    BestiaryPet b = {petName(), pet.species, pet.bornDay, lived};
    int id = bestiaryFile(b);
    if (id) { farewell = (uint16_t)id; hal_save(BYE_KEY, &farewell, sizeof farewell); }   // spec 11.6, at the next screen-on
  }
  pet.species = pickSpecies();
  pet.bornDay = tamaDay(now);
  pet.alive = 1;
  pet.cycles++;
  pet.name[0] = 0;
  pet.hatched = 0;
  pet.shownStage = 0;
  pet.mood = MOOD_NONE;
  pet.asleep = 0;
  setRaised(pet.species);
  habitsNewCycle();  // the new pet starts its own 30-day habit log
  walletNewCycle();
  itemsNewPet();
  scoresNewPet();   // each pet has its own bests
  save();
  day = 1;
  triedDex = 0;
  hal_log("[pet] a %s hatched (pet #%d)\n", SPECIES_NAME[pet.species], pet.cycles);
}

// The step 3 save (before names, moods and bedtime), so the pet being raised isn't lost.
struct PetSaveV1 {
  uint8_t version, alive;
  int16_t species;
  int32_t bornDay;
  uint16_t cycles;
  uint8_t raised[41];
};

void petBegin() {
  memset(&pet, 0, sizeof pet);
  pet.mood = MOOD_NONE;
  PetSave s;
  PetSaveV1 v1;
  size_t got = hal_load(KEY, &s, sizeof s);
  if (got == sizeof s && s.version == PET_VERSION && (!s.alive || (s.species >= 1 && s.species <= SPECIES_COUNT))) {
    pet = s;
    pet.name[NAME_MAX] = 0;
  } else if (hal_load(KEY, &v1, sizeof v1) == sizeof v1 && v1.version == 1) {
    pet.alive = v1.alive;
    pet.species = v1.species;
    pet.bornDay = v1.bornDay;
    pet.cycles = v1.cycles;
    memcpy(pet.raised, v1.raised, sizeof v1.raised);
    pet.hatched = 1;  // it already hatched; it only needs a name
    pet.shownStage = 0xFF;  // set from the day on the first update, so no animation for the past
    hal_log("[pet] brought the pet over from the old save\n");
  }
  pet.version = PET_VERSION;
  if (pet.alive) hal_log("[pet] %s (%s), pet #%d\n", petName(), SPECIES_NAME[pet.species], pet.cycles);
  else hal_log("[pet] no pet yet: one hatches once the clock is set\n");

  farewell = 0;
  if (hal_load(BYE_KEY, &farewell, sizeof farewell) != sizeof farewell) farewell = 0;
  memset(&sched, 0, sizeof sched);
  Schedule sc;
  if (hal_load(SCHED_KEY, &sc, sizeof sc) == sizeof sc && sc.version == SCHED_VERSION && sc.n <= 7) sched = sc;
  sched.version = SCHED_VERSION;
  if (!sched.lastSleepDurMin) sched.lastSleepDurMin = 8 * 60;
}

void petUpdate(const DateTime &now, bool timeOk) {
  if (!timeOk) return;  // can't count days without a clock
  if (pet.asleep && dtSecs(now) >= pet.wakeAt) petWake(now);  // before a move-out can clear it
  if (!pet.alive) petNewCycle(now);
  day = (int)(tamaDay(now) - pet.bornDay) + 1;
  if (day > CYCLE_DAYS) { petNewCycle(now); day = 1; }
  if (day < 1) day = 1;  // the clock went backwards
  if (pet.shownStage == 0xFF) { pet.shownStage = petStage(); save(); }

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
const char *petSpeciesName() { return pet.alive ? SPECIES_NAME[pet.species] : "Egg"; }
const char *petName() { return pet.name[0] ? pet.name : petSpeciesName(); }
bool petNamed() { return pet.name[0] != 0; }
void petSetName(const char *n) {
  strncpy(pet.name, n, NAME_MAX);
  pet.name[NAME_MAX] = 0;
  save();
  hal_log("[pet] named %s\n", pet.name);
}
int petDay() { return day; }
int32_t petBornDay() { return pet.bornDay; }
int petFarewell() { return farewell; }
void petFarewellShown() { farewell = 0; hal_save(BYE_KEY, &farewell, sizeof farewell); }
uint8_t petStage() { return day <= 10 ? 0 : day <= 20 ? 1 : 2; }
bool petNeedsHatch() { return pet.alive && !pet.hatched; }
void petHatchShown() { pet.hatched = 1; save(); }
bool petNeedsEvolve() { return pet.alive && pet.hatched && pet.shownStage != 0xFF && petStage() > pet.shownStage; }
void petEvolveShown() { pet.shownStage = petStage(); save(); }
PetMood petMood() { return (PetMood)pet.mood; }
void petLogMood(PetMood m) {
  pet.mood = m < MOOD_COUNT ? m : MOOD_NONE;
  save();
}
bool petAsleep() { return pet.asleep; }
uint16_t petCycles() { return pet.cycles; }
Sprite &petSprite() { return sprite; }
const Schedule &petSchedule() { return sched; }

static void remember(uint16_t *list, uint16_t minute) {
  memmove(list + 1, list, 6 * sizeof *list);
  list[0] = minute;
}

void petPutToBed(const DateTime &now, int minutes) {
  if (!pet.alive) return;
  pet.asleep = 1;
  pet.wakeAt = dtSecs(now) + (uint32_t)minutes * 60;
  save();
  remember(sched.sleepMin, now.h * 60 + now.mi);
  sched.lastSleepDurMin = minutes;
  saveSched();
  hal_log("[pet] put to bed for %d min\n", minutes);
}

void petWake(const DateTime &now) {
  if (!pet.asleep) return;
  pet.asleep = 0;
  save();
  remember(sched.wakeMin, now.h * 60 + now.mi);
  if (sched.n < 7) sched.n++;
  saveSched();
  hal_log("[pet] woke up; waking hours now %02d:%02d-%02d:%02d\n", petWakeMinute() / 60, petWakeMinute() % 60,
          petSleepMinute() / 60, petSleepMinute() % 60);
}

// Average of times of day that may straddle midnight (23:30 and 00:30 average to 00:00).
uint16_t circularMean(const uint16_t *m, int n) {
  if (n <= 0) return 0;
  int32_t sum = 0;
  for (int i = 0; i < n; i++) {
    int d = ((int)m[i] - m[0] + 1440 + 720) % 1440 - 720;  // -720..719 from the first one
    sum += d;
  }
  int mean = m[0] + (int)(sum / n);
  return (uint16_t)((mean % 1440 + 1440) % 1440);
}

uint16_t petWakeMinute() { return sched.n ? circularMean(sched.wakeMin, sched.n) : 7 * 60; }
uint16_t petSleepMinute() { return sched.n ? circularMean(sched.sleepMin, sched.n) : 23 * 60; }

void petJumpToDay(int d, const DateTime &now) {
  if (!pet.alive) return;
  pet.bornDay = tamaDay(now) - (d - 1);
  save();
}
