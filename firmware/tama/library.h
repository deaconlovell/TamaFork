// Borrowing and returning books (docs/ereader.md §7.2, §9): Tama Helper's /api/tama/books/... calls.
// The caller joins Wi-Fi first (netJoin) and turns it off after. Pure C++ behind hal.h: tested on the
// desktop against a pretend server.
#pragma once
#include <stdint.h>

enum LibResult : uint8_t {
  LIB_OK, LIB_NO_WIFI, LIB_NO_SERVER, LIB_REFUSED, LIB_BAD_TOKEN, LIB_DOWNLOAD, LIB_BAD_FILE, LIB_NO_CARD, LIB_STOPPED
};

struct LibReply {
  LibResult result;
  char message[120];   // what to show (the server's own words when it refused)
  char title[96];
  uint32_t position;   // where to open a borrowed book
};

// done/total bytes of the download; false = stop
typedef bool (*LibProgress)(uint32_t done, uint32_t total);

LibReply libCheckout(const char *id, LibProgress progress);
LibReply libReturn(const char *id);
int libBooksOnCard(char ids[][13], int max);   // the .tbk files in /books/lib
const char *libDevice();                       // "tama"

// The books part of the nightly sync (docs/ereader.md §9.1), also Browse's "Refresh catalog". Joins Wi-Fi
// itself and turns it off after (unless keepWifi). In order:
//   1. progress: every book on the card (page, anchor, %, finished, notes) and the unsent reading sessions,
//      which are deleted after the server's ok
//   2. status with `have` (the server marks books not on the card as returned)
//   3. books/catalog.json: a new version brings catalog.tsv, thumbnails for books without one, and drops
//      the thumbnails of books that left
//   4. books/dict/dict.json: a new or missing dictionary is downloaded (19 MB, resumed) only if dictOk
//      (the nightly run passes "charging")
enum LibDict : uint8_t { DICT_SAME, DICT_GOT, DICT_WAITING, DICT_FAILED, DICT_NONE };
struct LibSyncReport {
  LibResult result;      // LIB_OK if the server was reached
  char message[120];
  int books, sessions;   // sent
  int catalogVersion;    // the server's (-1: didn't get it)
  bool catalogChanged;
  int newBooks, thumbsGot, thumbsGone;
  LibDict dict;
};
LibSyncReport libSync(bool dictOk, LibProgress progress, bool keepWifi = false);
int libSyncTakeNews();   // books added since this was last asked ("12 new books in the library"), then 0
