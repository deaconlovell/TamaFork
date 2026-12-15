// The nightly music sync (spec 20.4): brings the card's /music up to date with Ber's music server
// (the tama-music app on the NAS), whose public/ folder has the same layout.
//
//   1. Wi-Fi on, GET manifest.json. Same version as the card's: done.
//   2. Download tracks.tsv beside the card's copy and walk the two together (both sorted by id):
//      new or changed songs are to get, songs no longer listed are deleted (with art no song uses).
//   3. Download each song (and its album art) to a .part file, resuming one left from before with a
//      Range request, check its size and CRC32, then rename it. A 404 is skipped.
//   4. Playlists whose snapshot changed, then playlists.json, then tracks.tsv (only the songs the card
//      really has), then manifest.json last: a night cut short looks unfinished and carries on the next.
//
// Off until Ber switches it on (Settings > Music sync). Then it runs about 00:30 with the screen off,
// only if charging or the battery is at least the threshold, and never while music plays.
// "Check" does steps 1 and 2 without changing anything: it says what a sync would do.
// Pure C++ behind hal.h: tested on the desktop against a pretend server.
#pragma once
#include <stdint.h>
#include "clock.h"

struct MusicSyncCfg {
  uint8_t version;
  uint8_t nightly;         // 0 = off (the default)
  uint8_t minBattery;      // %, when not charging (default 50)
  uint8_t pad;
  char url[64];            // the server's public folder, ending in '/'
};

enum MSyncResult : uint8_t {
  MS_NEVER, MS_UP_TO_DATE, MS_DONE, MS_PARTLY, MS_STOPPED, MS_CHECKED,
  MS_NO_WIFI, MS_NO_SERVER, MS_NO_CARD, MS_BAD_DATA, MS_COUNT
};

struct MusicSyncReport {
  uint8_t version;
  uint8_t result;          // MSyncResult
  uint8_t pad[2];
  uint32_t at;             // dtSecs() when it ran
  int32_t serverVersion, cardVersion;
  int32_t toGet, toDelete; // what the walk found
  uint64_t bytesToGet;
  int32_t got, deleted, failed, art, playlists;
  uint64_t bytesGot;
};

typedef bool (*MSyncProgress)(const char *what, uint64_t done, uint64_t total);   // false = stop

void musicSyncBegin();
const MusicSyncCfg &musicSyncCfg();
void musicSyncSetNightly(bool on);
void musicSyncSetUrl(const char *url);
void musicSyncSetMinBattery(int pct);

// Blocks while it runs (minutes, for a big night); progress is called often and may stop it.
MusicSyncReport musicSyncRun(bool checkOnly, const DateTime &now, MSyncProgress progress);
// Time for the nightly one: on, a network saved, 00:30-05:00, not done tonight, enough battery.
bool musicSyncDue(const DateTime &now, bool timeOk, uint32_t ms);
const MusicSyncReport &musicSyncLast();
const char *musicSyncResultText(uint8_t r);
int musicSyncTakeNews();   // songs added since this was last asked (for "+N new songs"), then 0
// Checks each song the card's tracks.tsv lists: there, the right size and (crc) the right CRC32.
// Reads nothing from the network. progress counts songs.
struct MusicVerify { int32_t songs, missing, wrongSize, badCrc; bool stopped, noList; };
MusicVerify musicSyncVerify(bool crc, MSyncProgress progress);
uint32_t musicCrc32(uint32_t crc, const void *buf, int n);   // zlib's CRC-32 (the server's crc32 column)
