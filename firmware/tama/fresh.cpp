#include "fresh.h"
#include "hal.h"
#include "music.h"
#include <string.h>
#include <string>
#include <vector>

// what stays: the network and its weather place, the server and the music sync's own records
static const char *const KEEP[] = {"wifi", "net", "msync", "msyncr", "msyncn"};

static void collectNotes(const char *name, bool isDir, uint32_t, void *user) {
  if (!isDir && strstr(name, ".notes.json")) ((std::vector<std::string> *)user)->push_back(name);
}

void freshStartWipe() {
  playerStop();
  hal_saved_reset(KEEP, sizeof KEEP / sizeof KEEP[0]);   // settings, pet, coins, items, habits, scores, reading spots
  hal_data_wipe("/checkin");                              // the Bestiary; the check-ins stay (decision 134)
  // reading history on the card: progress and reader settings, sessions, paid-for books, notes
  static const char *const FILES[] = {"/books/state.json", "/books/state.json.part", "/books/sessions.json",
                                      "/books/sessions.json.part", "/books/rewarded.txt"};
  for (const char *f : FILES) hal_fremove(f);
  std::vector<std::string> notes;
  hal_list("/books/lib", collectNotes, &notes);
  for (auto &n : notes) hal_fremove(("/books/lib/" + n).c_str());
  hal_log("[fresh] wiped: kept the check-ins, Wi-Fi, the sync settings, the songs and the books\n");
}

void freshStart() {
  freshStartWipe();
  hal_restart();
}
