#include "batlog.h"
#include <string.h>
#include "hal.h"

static const char *const PATH = "/batlog.bin";
static const int MAX = 120;   // five days of hours
static struct { uint32_t version, n; BatEntry e[MAX]; } book;
static bool boot, wasOn, usb;
static uint32_t lastMs, awakeMs;
static uint16_t wakes;

void batLogBegin() {
  if (hal_data_read(PATH, &book, sizeof book) != sizeof book || book.version != 1 || book.n > MAX) batLogClear();
  boot = true;
  wasOn = true;
  usb = hal_charging();
  lastMs = hal_millis();
  awakeMs = 0;
  wakes = 0;
}

void batLogTick(const DateTime &now, bool timeOk, bool screenOn) {
  uint32_t ms = hal_millis();
  if (wasOn) awakeMs += ms - lastMs;
  if (screenOn && !wasOn) wakes++;
  wasOn = screenOn;
  lastMs = ms;
  if (!timeOk || hal_practice) return;
  uint32_t t = dtSecs(now);
  bool in = hal_charging();
  uint32_t was = book.n ? book.e[book.n - 1].at : 0;
  bool hour = !book.n || t / 3600 != was / 3600;
  bool plug = in != usb && (t < was || t - was >= 30);   // a wobbly plug doesn't fill the diary
  if (!boot && !hour && !plug) return;
  if (book.n == MAX) memmove(book.e, book.e + 1, sizeof(BatEntry) * --book.n);
  int mv = hal_battery_mv(), pct = hal_battery_pct();
  uint32_t s = awakeMs / 1000;
  book.e[book.n++] = {t, (uint16_t)(mv < 0 ? 0 : mv), (uint8_t)(pct < 0 ? 0 : pct),
                      (uint8_t)((in ? BAT_USB : 0) | (boot ? BAT_BOOT : 0)), (uint16_t)(s > 65535 ? 65535 : s), wakes};
  boot = false;
  usb = in;
  awakeMs = 0;
  wakes = 0;
  hal_data_write(PATH, &book, sizeof book);
}

int batLogCount() { return (int)book.n; }
const BatEntry &batLogAt(int i) { return book.e[i]; }
void batLogClear() { memset(&book, 0, sizeof book); book.version = 1; }

void batLogPrint() {
  for (uint32_t i = 0; i < book.n; i++) {
    const BatEntry &b = book.e[i];
    // (dtSecs counts from its own year 0: the hour and minute, and hours since the first line, say enough)
    hal_log("[bat] %02d:%02d  +%.1f h  %3d%%  %d mV  screen on %d s, %d wakes%s%s\n", (int)(b.at / 3600 % 24),
            (int)(b.at / 60 % 60), (b.at - book.e[0].at) / 3600.f, b.pct, b.mv, b.awakeS, b.wakes,
            b.flags & BAT_USB ? ", USB" : "", b.flags & BAT_BOOT ? ", STARTED UP" : "");
  }
  hal_log("[bat] %d lines\n", (int)book.n);
}
