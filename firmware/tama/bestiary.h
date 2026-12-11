// The Bestiary's files (spec 19.4, 24): every pet that moved out, kept in the board's flash with
// Ber's other data (it must outlive the SD card). Pure C++: tested on the desktop.
//
//   /bestiary/NNN.json   the full CycleRecord (spec 24, schema 2), written once when the pet moves out
//   /bestiary/index.bin  one BestiaryEntry per pet, oldest first: what the list needs without
//                        reading every record (decision 90: binary, not index.json)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "habits.h"
#include "pet.h"

struct BestiaryEntry {
  uint8_t version;
  uint8_t days;                  // days lived
  uint8_t mood;                  // PetMood: dominant
  uint8_t nOverlays;
  uint16_t id;                   // 1, 2, 3 ... (its record is /bestiary/<id, 3 digits>.json)
  int16_t species;
  int32_t born;                  // tamaDay() of day 1
  uint8_t overlay[4];            // cycle_score.h ids
  int8_t score[HABIT_COUNT];     // 0..100, -1 not scored
  char name[NAME_MAX + 1];
  uint8_t spare[2];
};
static_assert(sizeof(BestiaryEntry) == 36, "BestiaryEntry is saved as-is");

// What only the pet knows; everything else (habits, check-ins, games, coins, items) is gathered
// from the other modules as they stand.
struct BestiaryPet {
  const char *name;
  int species;
  int32_t born;
  int days;
};

// Scores it, writes its record and adds it to the index. Returns its id, or 0 if a write failed.
int bestiaryFile(const BestiaryPet &p);
int bestiaryCount();
bool bestiaryAt(int i, BestiaryEntry &out);   // 0 = the oldest
// Its record's JSON, read whole (free with free()); nullptr if missing.
char *bestiaryRecord(int id, size_t *len = nullptr);
void bestiaryRecordPath(int id, char *buf, size_t n);
void bestiaryClearAll();                      // tests (memory and files)
// Everything the Bestiary's pet overview shows (spec 19.2), read back from a pet's record.
#define SUMMARY_DAYS 30
struct PetSummary {
  BestiaryEntry e;                          // name, species, dates, scores, overlays, dominant mood
  bool live;                                // the pet being raised: so far
  uint16_t daily[HABIT_COUNT][SUMMARY_DAYS];  // each day's count
  uint16_t goal[HABIT_COUNT][SUMMARY_DAYS];   // and goal (0 = off that day)
  uint8_t moodDay[SUMMARY_DAYS];            // the day's feeling, MOOD_COUNT: no check-in
  uint8_t flow[SUMMARY_DAYS];               // 0 none .. 5 flooding, 0xFF: no check-in
  uint8_t pain[SUMMARY_DAYS];               // the worst pain dial, 0 none
  uint8_t checkins;                         // days checked in
  uint8_t nSymptoms;
  uint8_t symptom[3], symptomDays[3];       // the most common (CK_ITEMS), most first
  int8_t bestGame;                          // GameID, -1 none
  int16_t bestScore;
  int32_t coins;                            // earned this cycle
  int32_t focusMin, steps, showers, tidies;
  int16_t bestWater;                        // most water in a day, and which day (index, -1 none)
  int8_t bestWaterDay;
  int16_t head, eyes, neck;                 // items worn (0 none)
  int16_t wallpaper, flooring;
};
// id 0: the pet being raised, as it stands. False if there's no such record (or no pet).
bool bestiarySummary(int id, PetSummary &out);

// "2026-12-08" for a tamaDay()
void dayIso(int32_t day, char *buf, size_t n);
