#include "ui.h"
#include "icons_data.h"
#include "app.h"
#include "settings.h"
#include "habits.h"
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
  textAt(g, CORNER, HINT_Y + 3, 1, col::GREY, line1);
  if (line2) textAt(g, CORNER, HINT_Y + 13, 1, col::GREY, line2);
}

// A battery outline, 22x11 with a nub, filled to the level; a "+" over it while charging.
static void drawBattery(Canvas &g, int x, int y) {
  int pct = hal_battery_pct();
  g.drawRect(x, y, 22, 11, col::WHITE);
  g.fillRect(x + 22, y + 3, 2, 5, col::WHITE);
  if (pct >= 0) {
    uint16_t c = pct > 40 ? col::GOOD : pct > 15 ? col::WARN : col::BAD;
    g.fillRect(x + 2, y + 2, 18 * pct / 100, 7, c);
  }
  if (hal_charging()) {
    g.fillRect(x + 7, y + 5, 9, 1, col::WHITE);
    g.fillRect(x + 11, y + 2, 1, 7, col::WHITE);
  }
}

void drawCoin(Canvas &g, int cx, int cy, int r) {
  g.fillCircle(cx, cy, r, col::GOLD);
  g.drawCircle(cx, cy, r, col::GOLD_DK);
  g.drawFastVLine(cx, cy - r / 2, r, col::GOLD_DK);
}

// Placeholder habit icons until the art pass: a coloured disc with a letter.
// The habit icons (tools/art/icons, made with PixelLab): 32 px where r >= 10, else 16 px.
void drawHabitIcon(Canvas &g, uint8_t h, int cx, int cy, int r) {
  if (h >= HABIT_COUNT) return;
  bool big = r >= 10;
  int n = big ? ICON_BIG : ICON_SMALL;
  const uint16_t *src = big ? ICONS_BIG[h] : ICONS_SMALL[h];
  uint16_t *fb = g.getFramebuffer();
  int W = g.width(), H = g.height(), x0 = cx - n / 2, y0 = cy - n / 2;
  for (int y = 0; y < n; y++) {
    int sy = y0 + y;
    if (sy < 0 || sy >= H) continue;
    for (int x = 0; x < n; x++) {
      uint16_t c = src[y * n + x];
      int sx = x0 + x;
      if (c != ICON_KEY && sx >= 0 && sx < W) fb[sy * W + sx] = c;
    }
  }
}

// The HUD (spec 5.2): coins on the left, the most pressing need in the middle,
// time and date on the right. The battery only shows when it's low or charging.
void drawHud(Canvas &g) {
  g.fillRect(0, 0, SCREEN_W, HUD_H, col::HUD);
  char s[24];
  drawCoin(g, CORNER + 5, 10, 5);
  snprintf(s, sizeof s, "%lu", (unsigned long)app_coins());
  textAt(g, CORNER + 14, 6, 1, col::WHITE, s);
  int pct = hal_battery_pct();
  if (hal_charging() || (pct >= 0 && pct < 20)) drawBattery(g, CORNER + 44, 4);
  // centre: the most pressing need (then the date makes room, spec 5.2)
  HabitID need = habitTopNeed();
  if (need != HABIT_NONE) {
    int w = 20 + textW(HABIT_NEED[need], 1);
    int x = (SCREEN_W - w) / 2;
    drawHabitIcon(g, need, x + 8, 10, 5);
    textAt(g, x + 20, 6, 1, col::WARN, HABIT_NEED[need]);
  }
  if (app_time_ok()) {
    const DateTime &t = app_now();
    int h = t.h;
    if (!settings.clock24) h = h % 12 ? h % 12 : 12;
    if (need != HABIT_NONE) snprintf(s, sizeof s, settings.clock24 ? "%02d:%02d" : "%d:%02d", h, t.mi);
    else snprintf(s, sizeof s, settings.clock24 ? "%02d:%02d %02d/%02d" : "%d:%02d %02d/%02d", h, t.mi, t.mo, t.d);
    textRight(g, SCREEN_W - CORNER, 6, 1, col::WHITE, s);
  } else {
    textRight(g, SCREEN_W - CORNER, 6, 1, col::WARN, "set clock");
  }
}

void drawRow(Canvas &g, int y, bool selected, bool editing, const char *label, const char *value) {
  uint16_t fg = (selected || editing) ? col::BLACK : col::WHITE;
  if (selected || editing) g.fillRect(0, y, SCREEN_W, ROW_H - 2, editing ? col::WARN : col::ACCENT);  // else see-through
  textAt(g, 8, y + 6, 2, fg, label);
  if (value) {
    char v[24];
    snprintf(v, sizeof v, editing ? "<%s>" : "%s", value);
    textRight(g, SCREEN_W - 8, y + 10, 1, fg, v);
  }
}

void textOutlined(Canvas &g, int x, int y, int size, uint16_t c, uint16_t outline, const char *s) {
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++)
      if (dx || dy) textAt(g, x + dx, y + dy, size, outline, s);
  textAt(g, x, y, size, c, s);
}

void textCentreOutlined(Canvas &g, int y, int size, uint16_t c, uint16_t outline, const char *s) {
  textOutlined(g, (SCREEN_W - textW(s, size)) / 2, y, size, c, outline, s);
}
