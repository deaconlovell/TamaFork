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

// While a textBox slides, glyphs are cut to its box (columns clipX0..clipX1-1).
static int clipX0 = -32768, clipX1 = 32767;
// The safety net (decision 132): text that would run off the screen's edge slides inside it instead.
// inBox: already placed by textBox (or being outlined, which checks for itself).
static bool inBox = false;
static bool offEdge(int x, int w) { return !inBox && x < SCREEN_W && x + w > 0 && (x < 0 || x + w > SCREEN_W); }
static void edgeBox(Canvas &g, int x, int y, int size, uint16_t c, const char *s, int outline);

#ifdef TAMA_EMU
#include <string>
#include <vector>
#include <set>
#include "hal.h"
struct TextRun { int x0, x1; std::string s; };
static std::vector<TextRun> runs;
static bool checking = false;
static int forcedRun = 0;   // textOutlined: its outline and its letters are one run
static std::set<std::string> reported;
static const char *checkScreen = "";
static void report(const std::string &what) {
  std::string k = std::string(checkScreen) + "|" + what;
  if (reported.insert(k).second) printf("TEXTCHECK [%s] %s\n", checkScreen, what.c_str());
}
#include <map>
static std::map<std::pair<int, int>, int> hits;   // letter pixels one run drew over another's
static void onOverlap(int was, int now) {
  if (was < 1 || now < 1 || was > (int)runs.size() || now > (int)runs.size()) return;
  hits[{was, now}]++;
}
static int textNote(int x0, int x1, const char *s) {
  if (!checking) return 0;
  if (forcedRun) return forcedRun;
  if (clipX0 > -32768) { if (x0 < clipX0) x0 = clipX0; if (x1 > clipX1) x1 = clipX1; }
  runs.push_back({x0, x1, s});
  return (int)runs.size();
}
void textCheckBegin() {
  runs.clear(); hits.clear(); checking = true;
  Canvas &g = hal_canvas();
  g.ownerClear(); g.onOverlap = onOverlap;
}
void textCheckEnd(const char *screen) {
  checking = false;
  checkScreen = screen;
  for (const TextRun &a : runs)
    if (a.x0 < 0 || a.x1 > SCREEN_W) report("off screen: \"" + a.s + "\"");
  for (auto &h : hits) {   // a pixel or two is lines touching (a tail on the line below): fine
    const TextRun &a = runs[h.first.first - 1], &b = runs[h.first.second - 1];
    if (h.second > 4 && a.s != b.s) report("overlap: \"" + a.s + "\" / \"" + b.s + "\"");
  }
  hal_canvas().onOverlap = nullptr;
}
#define TEXT_RUN_BEGIN(g, id) int runWas_ = g.textRun; g.textRun = (id) ? (id) * 2 + (outlinePass ? 0 : 1) : 0
#define TEXT_RUN_END(g) g.textRun = runWas_
#else
static inline int textNote(int, int, const char *) { return 0; }
static int forcedRun = 0;
void textCheckBegin() {}
void textCheckEnd(const char *) {}
#define TEXT_RUN_BEGIN(g, id) (void)(id)
#define TEXT_RUN_END(g)
#endif

void textAt(Canvas &g, int x, int y, int size, uint16_t c, const char *s) {
  if (!outlinePass && offEdge(x, textW(s, size))) { edgeBox(g, x, y, size, c, s, -1); return; }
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
  int run = *s ? textNote(x, x + textW(s, size) - sc, s) : 0;
  TEXT_RUN_BEGIN(g, run);
  while (*s) {
    if (emojiMaybe(s)) {
      int len, e = emojiAt(s, len), px = emojiPx(f, sc);
      if (e >= 0) {
        if (x >= clipX0 && x + px <= clipX1)   // (an emoji half in the box is left out)
          emojiDraw(g, e, x, top + (f->base - f->cap) * sc + (f->cap * sc - px) / 2, px, outlinePass, c);
        x += px + sc;
      }
      s += len;
      continue;
    }
    int i = *s >= 32 && *s < 127 ? *s - 32 : 0, w = f->widths[i];
    const uint8_t *b = f->bits + f->offsets[i];
    int bit = 0;
    if (x + w * sc > clipX0 && x < clipX1) {
      bool clipped = x < clipX0 || x + w * sc > clipX1;
      for (int r = 0; r < f->rows; r++)
        for (int k = 0; k < w; k++, bit++)
          if (b[bit >> 3] & (0x80 >> (bit & 7))) {
            int px = x + k * sc;
            if (clipped && (px < clipX0 || px + sc > clipX1)) continue;
            g.fillRect(px, top + r * sc, sc, sc, c);
          }
    }
    x += w * sc;
    s++;
  }
  TEXT_RUN_END(g);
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
  if (textW(s, size) > SCREEN_W - 2 * CORNER) { textBox(g, CORNER, y, SCREEN_W - 2 * CORNER, size, c, s, true, TA_CENTRE); return; }
  // the last column of the last character is blank, so leave it out when centring
  textAt(g, (SCREEN_W - textW(s, size) + size) / 2, y, size, c, s);
}

void textRight(Canvas &g, int xRight, int y, int size, uint16_t c, const char *s) {
  textAt(g, xRight - textW(s, size) + size, y, size, c, s);
}

// ---- text in a box (decision 132)
void textShorten(char *out, int cap, const char *s, int maxW, int size) {
  snprintf(out, cap, "%s", s);
  int n = (int)strlen(out);
  if (textW(out, size) <= maxW) return;
  int dots = textW("..", size);
  while (n > 0) {
    do out[--n] = 0; while (n > 0 && ((unsigned char)out[n] & 0xC0) == 0x80);   // a whole character at a time
    while (n > 0 && out[n - 1] == ' ') out[--n] = 0;                              // no "word .."
    if (textW(out, size) + dots <= maxW) { snprintf(out + n, cap - n, ".."); return; }
  }
  snprintf(out, cap, "..");
}

// Each sliding text remembers when it was first drawn, so it starts from its beginning when picked.
struct Slide { uint32_t key, t0, seen; };
static Slide slides[6];
static uint32_t slideWanted = 0;
static uint32_t slideKey(const char *s, int x, int y) {
  uint32_t h = 2166136261u ^ (uint32_t)(x * 31 + y * 7919);
  while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
  return h;
}
// How far along (px) a text overflow px too long is, ms after it was picked: a pause, then 30 px
// a second to its end, a pause there, and back to the start.
static int slideOffset(int overflow, uint32_t ms) {
  const uint32_t HOLD0 = 1200, HOLD1 = 1400;
  uint32_t move = (uint32_t)overflow * 1000 / 30, cycle = HOLD0 + move + HOLD1;
  uint32_t t = ms % cycle;
  if (t < HOLD0) return 0;
  if (t < HOLD0 + move) return (int)((t - HOLD0) * 30 / 1000);
  return overflow;
}
int textSlide(const char *s, int x, int y, int overflow) {
  uint32_t now = hal_millis(), key = slideKey(s, x, y);
  Slide *sl = nullptr, *oldest = &slides[0];
  for (Slide &e : slides) {
    if (e.key == key && now - e.seen < 400) { sl = &e; break; }
    if (e.seen < oldest->seen) oldest = &e;
  }
  if (!sl) { sl = oldest; sl->key = key; sl->t0 = now; }
  sl->seen = now;
  slideWanted = now + 300;
  return slideOffset(overflow, now - sl->t0);
}
bool textSliding(uint32_t now) { return slideWanted && (int32_t)(slideWanted - now) > 0; }

static void textDraw(Canvas &g, int x, int y, int size, uint16_t c, const char *s, int outline) {
  if (outline >= 0) textOutlined(g, x, y, size, c, (uint16_t)outline, s);
  else textAt(g, x, y, size, c, s);
}

static void textBoxIn(Canvas &g, int x, int y, int w, int size, uint16_t c, const char *s, bool live, TextAlign align,
                      int outline);
void textBox(Canvas &g, int x, int y, int w, int size, uint16_t c, const char *s, bool live, TextAlign align,
             int outline) {
  if (!s || !*s || w <= 0) return;
  if (x < 2) { w -= 2 - x; x = 2; }                       // and the box itself stays on the screen
  if (x + w > SCREEN_W - 2) w = SCREEN_W - 2 - x;
  bool was = inBox;
  inBox = true;
  textBoxIn(g, x, y, w, size, c, s, live, align, outline);
  inBox = was;
}
// Off the edge: the part of the screen it was going to cross, with the text sliding in it.
static void edgeBox(Canvas &g, int x, int y, int size, uint16_t c, const char *s, int outline) {
  int tw = textW(s, size);
  int x0 = x < 2 ? 2 : x, x1 = x + tw > SCREEN_W - 2 ? SCREEN_W - 2 : x + tw;
  if (x1 - x0 < 24) { x0 = x1 - 24 < 2 ? 2 : x1 - 24; }   // too little left: a little room at least
  textBox(g, x0, y, x1 - x0, size, c, s, true, x < 2 ? TA_RIGHT : TA_LEFT, outline);
}
static void textBoxIn(Canvas &g, int x, int y, int w, int size, uint16_t c, const char *s, bool live, TextAlign align,
                      int outline) {
  int tw = textW(s, size);
  if (tw <= w) {
    int dx = align == TA_CENTRE ? (w - tw + size) / 2 : align == TA_RIGHT ? w - tw + size : 0;
    textDraw(g, x + dx, y, size, c, s, outline);
    return;
  }
  if (!live) {
    char t[160];
    textShorten(t, sizeof t, s, w, size);
    int sw = textW(t, size);
    int dx = align == TA_CENTRE ? (w - sw + size) / 2 : align == TA_RIGHT ? w - sw + size : 0;
    textDraw(g, x + dx, y, size, c, t, outline);
    return;
  }
  int off = textSlide(s, x, y, tw - w + size);
  int o = outline >= 0 ? 1 : 0;
  clipX0 = x - o; clipX1 = x + w + o;
  textDraw(g, x - off, y, size, c, s, outline);
  clipX0 = -32768; clipX1 = 32767;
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
  if (offEdge(x, textW(s, size))) { edgeBox(g, x, y, size, c, s, outline); return; }
  bool boxWas = inBox;
  inBox = true;
  int was = forcedRun;
  if (!forcedRun) forcedRun = textNote(x - 1, x + textW(s, size), s);
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++)
      if (dx || dy) {
        outlinePass = true;
        textAt(g, x + dx, y + dy, size, outline, s);
        outlinePass = false;
      }
  textAt(g, x, y, size, c, s);
  forcedRun = was;
  inBox = boxWas;
}

// Centred text a size smaller (and kept on the same middle) when it wouldn't fit across the screen.
static int fitSize(const char *s, int size, int &y) {
  while (size > 1 && textW(s, size) > SCREEN_W - 6) { size--; y += 2; }
  return size;
}

void textCentreOutlined(Canvas &g, int y, int size, uint16_t c, uint16_t outline, const char *s) {
  size = fitSize(s, size, y);
  if (textW(s, size) > SCREEN_W - 2 * CORNER) { textBox(g, CORNER, y, SCREEN_W - 2 * CORNER, size, c, s, true, TA_CENTRE, outline); return; }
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
