// Types used by bringup.ino. They live in a header because the Arduino builder writes
// function prototypes near the top of the .ino, before any type defined inside it.
#pragma once
#include <stdint.h>

// Input events: encoder turn, encoder click, button A (short / held 1 s), button B.
enum Ev : uint8_t { EV_NONE, EV_CW, EV_CCW, EV_CLICK, EV_A, EV_A_LONG, EV_B };

// A calendar date and 24-hour time, as read from or written to the DS3231.
struct DT { int y, mo, d, h, mi, s; };
