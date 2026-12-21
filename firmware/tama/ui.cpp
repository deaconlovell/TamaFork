#include "ui.h"
#include "music.h"
#include "wallet.h"
#include "checkin_ui.h"
#include "fonts_data.h"
#include "icons_data.h"
#include "app.h"
#include "settings.h"
#include "habits.h"
#include "emoji.h"
#include <string.h>
#include <stdio.h>

// ---- text: the classic 5x7 font, or pixel fonts (UiFont) for small (size 1) and big (size 2+) text
static const UiFont *fontSmall = &FONT_SMALL, *fontBig = &FONT_BIG;
static int scaleSmall = 1, scaleBig = 2;
void uiSetFonts(const UiFont *small, int smallScale, const UiFont *big, int bigScale) {
  fontSmall = small; scaleSmall = smallScale;
  fontBig = big; scaleBig = bigScale;
}
// The font and scale that text of this size uses (null: the classic font).
static const UiFont *fontFor(int size, int &scale) {
  if (size <= 1) { scale = scaleSmall; return fontSmall; }
  scale = (scaleBig * size + 1) / 2;  // size 2 is the big font as set; 3 and 4 grow from there
  return fontBig;
}

// Emoji (decision 126) are a square a little taller than the capitals: 12 px with the small font,
// 16 with the big one doubled. Other characters above 127 take no room.
static int emojiPx(const UiFont *f, int sc) { return (f->cap + 1) * sc; }
static bool outlinePass = false;   // textOutlined's outline: emoji as solid shapes in its colour

int textW(const char *s, int size) {
  int sc;
  const UiFont *f = fontFor(size, sc);
  if (!f) return (int)strlen(s) * 6 * size;
  int w = 0;
  while (*s) {
    if (emojiMaybe(s)) {
      int len;
      if (emojiAt(s, len) >= 0) w += emojiPx(f, sc) + sc;
      s += len;
      continue;
    }
    w += (*s >= 32 && *s < 127 ? f->widths[*s - 32] : f->widths[0]) * sc;
    s++;
  }
  return w;
}

void textAt(Canvas &g, int x, int y, int size, uint16_t c, const char *s) {
  int sc;
  const UiFont *f = fontFor(size, sc);
  if (!f) {
    g.setTextSize(size);
    g.setTextColor(c);
    g.setCursor(x, y);
    g.print(s);
    return;
  }
  // the capitals centred on the classic font's (7 rows per size, from y)
  int top = y + (7 * size - f->cap * sc) / 2 - (f->base - f->cap) * sc;
  while (*s) {
    if (emojiMaybe(s)) {
      int len, e = emojiAt(s, len), px = emojiPx(f, sc);
      if (e >= 0) {
        emojiDraw(g, e, x, top + (f->base - f->cap) * sc + (f->cap * sc - px) / 2, px, outlinePass, c);
        x += px + sc;
      }
      s += len;
      continue;
    }
    int i = *s >= 32 && *s < 127 ? *s - 32 : 0, w = f->widths[i];
    const uint8_t *b = f->bits + f->offsets[i];
    int bit = 0;
    for (int r = 0; r < f->rows; r++)
      for (int k = 0; k < w; k++, bit++)
        if (b[bit >> 3] & (0x80 >> (bit & 7))) g.fillRect(x + k * sc, top + r * sc, sc, sc, c);
    x += w * sc;
    s++;
  }
}

int textCapH(int size) {
  int sc;
  const UiFont *f = fontFor(size, sc);
  return f ? f->cap * sc : 7 * size;
}

void textMid(Canvas &g, int cx, int cy, int size, uint16_t c, const char *s) {
  // y such that the capitals' middle lands on cy (they're centred on 7 * size rows from y)
  textAt(g, cx - (textW(s, size) - 1) / 2, cy - 7 * size / 2, size, c, s);
}

static int fitSize(const char *s, int size, int &y);
void textCentre(Canvas &g, int y, int size, uint16_t c, const char *s) {
  size = fitSize(s, size, y);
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
  if (!line2) { textAt(g, CORNER, HINT_Y + 9, 1, col::GREY, line1); return; }  // one line, in the middle
  textAt(g, CORNER, HINT_Y + 3, 1, col::GREY, line1);
  textAt(g, CORNER, HINT_Y + 13, 1, col::GREY, line2);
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

bool hudAnimating(uint32_t t) {
  uint32_t at;
  return walletLastChange(at) && t - at < HUD_GAIN_MS + 100;
}

// The HUD (spec 5.2): coins on the left, the most pressing need in the middle,
// time and date on the right. The battery only shows when it's low or charging.
void drawHud(Canvas &g) {
  g.fillRect(0, 0, SCREEN_W, HUD_H, col::HUD);
  char s[24];
  drawCoin(g, CORNER + 5, 10, 5);
  snprintf(s, sizeof s, "%lu", (unsigned long)app_coins());
  textAt(g, CORNER + 14, 6, 1, col::WHITE, s);
  // a coin change floats down under the counter for a moment
  uint32_t at;
  int ch = walletLastChange(at);
  uint32_t age = hal_millis() - at;
  if (ch && age < HUD_GAIN_MS) {
    char d[12];
    snprintf(d, sizeof d, "%+d", ch);
    int y = HUD_H + 2 + (int)(age * 10 / HUD_GAIN_MS);
    textOutlined(g, CORNER + 14, y, 1, ch > 0 ? col::GOLD : col::WARN, col::BLACK, d);
  }
  int pct = hal_battery_pct();
  if (hal_charging() || (pct >= 0 && pct < 20)) drawBattery(g, CORNER + 44, 4);
  if (playerActive()) {   // music on: a little note (grey while paused)
    int nx = CORNER + 68;
    uint16_t c = playerPlaying() ? col::GOLD : 0x8410;
    g.fillCircle(nx - 2, 13, 2, c);
    g.fillRect(nx, 4, 1, 9, c);
    g.fillRect(nx + 1, 4, 3, 2, c);
    g.fillRect(nx + 3, 6, 1, 2, c);
  }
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
    // the phase ring, for those in the know (spec 13.4)
    int32_t today = checkinTodayDay();
    if (today >= 0) {
      const CycleInfo &ci = cycleInfo(today);
      if (ci.known) drawPhaseRing(g, SCREEN_W - CORNER - textW(s, 1) - 12, 10, 7, 3, ci);
    }
  } else {
    textRight(g, SCREEN_W - CORNER, 6, 1, col::WARN, "set clock");
  }
}

void drawRow(Canvas &g, int y, bool selected, bool editing, const char *label, const char *value) {
  uint16_t fg = (selected || editing) ? col::BLACK : col::WHITE;
  if (selected || editing) g.fillRect(0, y, SCREEN_W, ROW_H - 2, editing ? col::WARN : col::ACCENT);  // else see-through
  char v[24] = "";
  if (value) snprintf(v, sizeof v, editing ? "<%s>" : "%s", value);
  textAt(g, 8, y + 9, 1, fg, label);
  if (value) textRight(g, SCREEN_W - 8, y + 9, 1, fg, v);
}

void textOutlined(Canvas &g, int x, int y, int size, uint16_t c, uint16_t outline, const char *s) {
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++)
      if (dx || dy) {
        outlinePass = true;
        textAt(g, x + dx, y + dy, size, outline, s);
        outlinePass = false;
      }
  textAt(g, x, y, size, c, s);
}

// Centred text a size smaller (and kept on the same middle) when it wouldn't fit across the screen.
static int fitSize(const char *s, int size, int &y) {
  while (size > 1 && textW(s, size) > SCREEN_W - 6) { size--; y += 2; }
  return size;
}

void textCentreOutlined(Canvas &g, int y, int size, uint16_t c, uint16_t outline, const char *s) {
  size = fitSize(s, size, y);
  textOutlined(g, (SCREEN_W - textW(s, size)) / 2, y, size, c, outline, s);
}

// The hint bar as button pictures: the knob (turn), the knob pressed (click), A and B.
static void keyChip(Canvas &g, int &x, int y, const char *key, const char *label) {
  if (!key || !label) return;
  int cx = x + 6, cy = y + 6;
  if (!strcmp(key, "turn") || !strcmp(key, "click") || !strcmp(key, "hold")) {
    g.fillCircle(cx, cy, 6, col::WHITE);
    g.fillCircle(cx, cy, 4, 0x4A69);
    if (!strcmp(key, "turn")) g.fillRect(cx, cy - 6, 1, 4, col::WHITE);  // the knob's notch
    else if (!strcmp(key, "hold")) g.fillCircle(cx, cy, 3, col::GOLD);   // held down: a gold middle
    else g.fillCircle(cx, cy, 2, col::WHITE);                             // pressed in
  } else {
    g.fillCircle(cx, cy, 6, key[0] == 'A' ? 0xFB6F : 0x7E5F);
    g.drawCircle(cx, cy, 6, col::WHITE);
    textMid(g, cx + 1, cy, 1, col::BLACK, key);
  }
  x += 16;
  textAt(g, x, y + 3, 1, col::WHITE, label);
  x += textW(label, 1) + 9;
}

void drawKeys(Canvas &g, const char *k1, const char *l1, const char *k2, const char *l2, const char *k3,
              const char *l3, const char *k4, const char *l4) {
  g.fillRect(0, HINT_Y, SCREEN_W, SCREEN_H - HINT_Y, 0x18A5);
  g.fillRect(0, HINT_Y, SCREEN_W, 1, 0x39AB);
  int x = 5, y = HINT_Y + 6;
  keyChip(g, x, y, k1, l1);
  keyChip(g, x, y, k2, l2);
  keyChip(g, x, y, k3, l3);
  keyChip(g, x, y, k4, l4);
}
