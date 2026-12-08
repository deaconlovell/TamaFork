#include "ui.h"
#include "app.h"
#include "settings.h"
#include <string.h>
#include <stdio.h>

int textW(const char *s, int size) { return (int)strlen(s) * 6 * size; }

void textAt(Canvas &g, int x, int y, int size, uint16_t c, const char *s) {
  g.setTextSize(size);
  g.setTextColor(c);
  g.setCursor(x, y);
  g.print(s);
}

void textCentre(Canvas &g, int y, int size, uint16_t c, const char *s) {
  // the last column of the last character is blank, so leave it out when centring
  textAt(g, (SCREEN_W - textW(s, size) + size) / 2, y, size, c, s);
}

void textRight(Canvas &g, int xRight, int y, int size, uint16_t c, const char *s) {
  textAt(g, xRight - textW(s, size) + size, y, size, c, s);
}

void drawTitle(Canvas &g, const char *title) {
  g.fillRect(0, HUD_H, SCREEN_W, TITLE_H, col::ACCENT_DK);
  textAt(g, 8, HUD_H + 6, 2, col::WHITE, title);
}

void drawHint(Canvas &g, const char *line1, const char *line2) {
  g.fillRect(0, HINT_Y, SCREEN_W, SCREEN_H - HINT_Y, col::DARK);
  textAt(g, 4, HINT_Y + 3, 1, col::GREY, line1);
  if (line2) textAt(g, 4, HINT_Y + 13, 1, col::GREY, line2);
}

static void drawBattery(Canvas &g, int xRight, int y) {
  int pct = hal_battery_pct();
  // the outline of a battery, 22x10, with a nub on the right
  int x = xRight - 24;
  g.drawRect(x, y, 22, 11, col::WHITE);
  g.fillRect(x + 22, y + 3, 2, 5, col::WHITE);
  if (pct >= 0) {
    uint16_t c = pct > 40 ? col::GOOD : pct > 15 ? col::WARN : col::BAD;
    g.fillRect(x + 2, y + 2, 18 * pct / 100, 7, c);
    char s[12];
    snprintf(s, sizeof s, "%d%%", pct);
    textRight(g, x - 4, y + 2, 1, col::WHITE, s);
  } else {
    textAt(g, x + 8, y + 2, 1, col::GREY, "?");
  }
}

void drawHud(Canvas &g) {
  g.fillRect(0, 0, SCREEN_W, HUD_H, col::HUD);
  char s[24];
  if (app_time_ok()) {
    dtFormatTime(app_now(), settings.clock24, s, sizeof s);
    textAt(g, 6, 6, 1, col::WHITE, s);
    dtFormatDate(app_now(), s, sizeof s);
    textCentre(g, 6, 1, col::WHITE, s);
  } else {
    textAt(g, 6, 6, 1, col::WARN, "--:--  set the clock");
  }
  drawBattery(g, SCREEN_W - 4, 4);
}

void drawRow(Canvas &g, int y, bool selected, bool editing, const char *label, const char *value) {
  uint16_t bg = editing ? col::WARN : selected ? col::ACCENT : col::BLACK;
  uint16_t fg = (selected || editing) ? col::BLACK : col::WHITE;
  g.fillRect(0, y, SCREEN_W, ROW_H - 2, bg);
  textAt(g, 8, y + 6, 2, fg, label);
  if (value) {
    char v[24];
    snprintf(v, sizeof v, editing ? "<%s>" : "%s", value);
    textRight(g, SCREEN_W - 8, y + 10, 1, fg, v);
  }
}
