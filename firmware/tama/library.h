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
