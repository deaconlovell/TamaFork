// Calendar helpers. Pure C++: no hardware, so the tests can check them.
#pragma once
#include <stdint.h>
#include <stddef.h>

struct DateTime {
  int16_t y;           // 2000..2099
  int8_t mo, d;        // 1..12, 1..31
  int8_t h, mi, s;     // 24-hour
};

bool dtValid(const DateTime &t);
bool isLeap(int y);
int daysInMonth(int y, int m);
int dayOfWeek(int y, int m, int d);              // 0 = Sunday
int32_t dayNumber(int y, int m, int d);         // days since 2000-01-01 (that day = 0)

// The habit day and the day of the cycle start at 04:00, not midnight (Ber is often up
// until 2-3 am): before 4 am still counts as the day before.
#define DAY_START_HOUR 4
int32_t tamaDay(const DateTime &t);             // dayNumber() of the day t belongs to
uint32_t dtSecs(const DateTime &t);             // seconds since 2000-01-01 00:00
DateTime dtFromSecs(uint32_t secs);             // and back
const char *weekdayName(int wd);                 // "Sun".."Sat"
const char *monthName(int m);                    // "Jan".."Dec"
// "14:05" / "2:05 PM" (secs adds ":ss")
void dtFormatTime(const DateTime &t, bool h24, char *out, size_t n, bool secs = false);
// "Mon 7 Dec"
void dtFormatDate(const DateTime &t, char *out, size_t n);
