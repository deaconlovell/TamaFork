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
// "2026-12-08" for a tamaDay()
void dayIso(int32_t day, char *buf, size_t n);
