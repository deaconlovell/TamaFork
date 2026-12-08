#include "clock.h"
#include <stdio.h>

bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int daysInMonth(int y, int m) {
  static const int8_t dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m < 1 || m > 12) return 31;
  return (m == 2 && isLeap(y)) ? 29 : dm[m - 1];
}

int dayOfWeek(int y, int m, int d) {  // Sakamoto's method
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y--;
  return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

int32_t dayNumber(int y, int m, int d) {
  int32_t n = 0;
  for (int yy = 2000; yy < y; yy++) n += isLeap(yy) ? 366 : 365;
  for (int mm = 1; mm < m; mm++) n += daysInMonth(y, mm);
  return n + d - 1;
}

int32_t tamaDay(const DateTime &t) {
  return dayNumber(t.y, t.mo, t.d) - (t.h < DAY_START_HOUR ? 1 : 0);
}

uint32_t dtSecs(const DateTime &t) {
  return (uint32_t)dayNumber(t.y, t.mo, t.d) * 86400u + t.h * 3600u + t.mi * 60u + t.s;
}

bool dtValid(const DateTime &t) {
  return t.y >= 2000 && t.y <= 2099 && t.mo >= 1 && t.mo <= 12 && t.d >= 1 &&
         t.d <= daysInMonth(t.y, t.mo) && t.h >= 0 && t.h <= 23 && t.mi >= 0 && t.mi <= 59 &&
         t.s >= 0 && t.s <= 59;
}

const char *weekdayName(int wd) {
  static const char *n[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  return (wd >= 0 && wd < 7) ? n[wd] : "???";
}

const char *monthName(int m) {
  static const char *n[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  return (m >= 1 && m <= 12) ? n[m - 1] : "???";
}

void dtFormatTime(const DateTime &t, bool h24, char *out, size_t n, bool secs) {
  if (h24) {
    if (secs) snprintf(out, n, "%02d:%02d:%02d", t.h, t.mi, t.s);
    else snprintf(out, n, "%02d:%02d", t.h, t.mi);
  } else {
    int h = t.h % 12 == 0 ? 12 : t.h % 12;
    const char *ap = t.h < 12 ? "AM" : "PM";
    if (secs) snprintf(out, n, "%d:%02d:%02d %s", h, t.mi, t.s, ap);
    else snprintf(out, n, "%d:%02d %s", h, t.mi, ap);
  }
}

void dtFormatDate(const DateTime &t, char *out, size_t n) {
  snprintf(out, n, "%s %d %s", weekdayName(dayOfWeek(t.y, t.mo, t.d)), t.d, monthName(t.mo));
}
