// Emoji in UI text (decision 126): Twemoji at 12 and 16 px, read from /fonts/emoji.bin on the card
// (tools/fonts/make_emoji.py). Without the file, emoji take no room and draw nothing, as before.
#pragma once
#include "gfx.h"
#include <stdint.h>
#include <string.h>

#define EMOJI_PATH "/fonts/emoji.bin"

// Code points that may be part of an emoji: kept in UTF-8 when music names are tidied (musicAscii).
bool emojiCodepoint(uint32_t cp);
// Could an emoji start at s? (a byte above 127, or a keycap such as 1 followed by U+20E3)
inline bool emojiMaybe(const char *s) {
  unsigned char c = (unsigned char)s[0];
  if (c >= 0x80) return true;
  if ((c == '#' || c == '*' || (c >= '0' && c <= '9')) && (unsigned char)s[1] >= 0xE2) {
    const char *p = s + 1;
    if (!strncmp(p, "\xEF\xB8\x8F", 3)) p += 3;
    return !strncmp(p, "\xE2\x83\xA3", 3);
  }
  return false;
}
// The longest emoji at s: its number, and in len the bytes it takes (a U+FE0F after it included).
// -1 if none (or no file): then len is the bytes of the one character to leave out.
int emojiAt(const char *s, int &len);
// Draws emoji `idx` as a px x px square, top-left at (x, y). silhouette: every solid pixel in c
// instead (for outlined text's outline).
void emojiDraw(Canvas &g, int idx, int x, int y, int px, bool silhouette = false, uint16_t c = 0);
int emojiCount();      // 0 if the file isn't there
void emojiReset();     // forget the file (tests: another card)
