// The battery's diary (decision 137): a line an hour, and one when it's plugged in, unplugged or starts up,
// kept in the board's flash. The serial command `batlog` prints it: how long a charge lasts, and whether the
// Tama restarted by itself on the way.
#pragma once
#include <stdint.h>
#include "clock.h"

struct BatEntry {
  uint32_t at;       // dtSecs
  uint16_t mv;
  uint8_t pct;
  uint8_t flags;     // BAT_*
  uint16_t awakeS;   // seconds with the screen on since the entry before
  uint16_t wakes;    // times the screen came on since then
};
enum : uint8_t { BAT_USB = 1, BAT_BOOT = 2 };

void batLogBegin();                       // at start-up
void batLogTick(const DateTime &now, bool timeOk, bool screenOn);
int batLogCount();
const BatEntry &batLogAt(int i);          // 0 = the oldest
void batLogClear();
void batLogPrint();
