// Quick Maths (spec 17.3 #7): 60 seconds of sums. Each has four answers: turn to pick one,
// click to answer. Right = a green flash, wrong = a shake; either way the next one comes.
// Two levels, picked before starting (decision 147): single digits, a point and a coin for each right
// answer, or double digits, two of each.
#include "games.h"
#include "sound.h"
#include <stdio.h>
#include <math.h>
#include "hal.h"
#include "ui.h"

struct MathsGame : Game {
  static const uint32_t SESSION_MS = 60000, FEEDBACK_MS = 450;
  int a = 0, b = 0, answer = 0;
  char op = '+';
  int choices[4];
  int sel = 0;
  uint32_t fbAt = 0;
  bool fbRight = false, fb = false;
  int lastSec = -1;
  MathsGame() : Game("Quick Maths", "points", "Turn to pick, click to answer") {}
  int8_t lvl = -1;           // 0 single digits, 1 double; -1 not read yet
  int levels() const override { return 2; }
  int level() const override {
    uint8_t v = 0;
    if (lvl < 0) const_cast<MathsGame *>(this)->lvl = hal_load("mathslvl", &v, 1) == 1 && v == 1 ? 1 : 0;
    return lvl;
  }
  void setLevel(int l) override {
    lvl = l ? 1 : 0;
    uint8_t v = (uint8_t)lvl;
    hal_save("mathslvl", &v, 1);
  }
  const char *levelName(int l) const override { return l ? "Double digits" : "Single digits"; }
  const char *levelNote(int l) const override { return l ? "2 points for each right answer" : "1 point for each right answer"; }

  void next() {
    int kind = hal_random(3);
    bool two = level() == 1;
    auto number = [two] { return two ? 10 + hal_random(90) : 1 + hal_random(9); };
    if (kind == 0) { a = number(); b = number(); op = '+'; answer = a + b; }
    else if (kind == 1) {
      a = number(); b = number();
      if (b > a) { int t = a; a = b; b = t; }
      op = '-'; answer = a - b;
    } else { a = two ? number() : 2 + hal_random(8); b = 2 + hal_random(8); op = 'x'; answer = a * b; }
    // three near misses, all different and not below zero
    // (sums: off by one, two or ten; times: one row out, or off by one or two)
    const int OFF[] = {1, -1, 2, -2, 10, -10, 9, 11, -9, -11, 3, -3};
    const int XOFF[] = {two ? 10 : a, two ? -10 : -a, b, -b, 1, -1, 2, -2};
    int n = 0;
    choices[n++] = answer;
    while (n < 4) {
      int c = answer + (op == 'x' ? XOFF[hal_random(8)] : OFF[hal_random(12)]);
      bool dup = c < 0;
      for (int i = 0; i < n; i++) dup |= choices[i] == c;
      if (!dup) choices[n++] = c;
    }
    for (int i = 3; i > 0; i--) {   // shuffle
      int j = hal_random(i + 1), t = choices[i];
      choices[i] = choices[j];
      choices[j] = t;
    }
    sel = 0;
  }

  void start(uint32_t t) override {
    (void)t;
    fb = false;
    lastSec = -1;
    next();
  }

  void input(Ev e, uint32_t t) override {
    if (fb) return;   // showing the last answer
    if (e == EV_CW) sel = (sel + 1) % 4;
    else if (e == EV_CCW) sel = (sel + 3) % 4;
    else if (e == EV_CLICK) {
      fbRight = choices[sel] == answer;
      if (fbRight) { int won = level() == 1 ? 2 : 1; score += won; coins += won; }
      soundPlay(fbRight ? SFX_G_RIGHT : SFX_G_WRONG);
      fb = true;
      fbAt = t;
    }
  }

  bool update(uint32_t t) override {
    if (t >= SESSION_MS && !fb) { over = true; return true; }
    bool d = false;
    if (fb && t - fbAt >= FEEDBACK_MS) {
      fb = false;
      if (t >= SESSION_MS) { over = true; return true; }
      next();
      d = true;
    }
    int sec = (int)(t / 100);   // the timer bar moves smoothly enough at 10 a second
    if (sec != lastSec) { lastSec = sec; d = true; }
    return d || fb;
  }

  // A candy classroom (Ber: "more visually appealing"): a pastel wall with drifting polka dots,
  // the sum chalked on a little blackboard, the answers as four gumdrop buttons that bob when
  // chosen. A right answer bursts into stars; a wrong one shakes with a cross.
  void draw(Canvas &g, uint32_t t) override {
    for (int y = 0; y < SCREEN_H; y++) {   // lavender to pink
      int k = y * 32 / SCREEN_H;
      uint16_t top = 0xD5DF, bot = 0xFE59;
      int r = ((top >> 11) * (32 - k) + (bot >> 11) * k) >> 5, gg = (((top >> 5) & 63) * (32 - k) + ((bot >> 5) & 63) * k) >> 5,
          bl = ((top & 31) * (32 - k) + (bot & 31) * k) >> 5;
      g.drawFastHLine(0, y, SCREEN_W, (uint16_t)(r << 11 | gg << 5 | bl));
    }
    // the dots drift one diagonal step of the pattern and start over; the pattern repeats every 80 px
    // down (its rows are staggered), so the drift is 80 long and loops without a jump (Ber)
    int drift = (int)(t / 60) % 80;
    for (int y = -80; y < SCREEN_H; y += 40)
      for (int x = 0; x < SCREEN_W + 80; x += 40) {
        int px = x + ((y / 40) & 1) * 20 - drift, py = y + drift;
        g.fillCircle(px, py, 4, 0xFFBF);
      }
    if (fb) {   // the whole room flushes green or red for a moment
      uint16_t *fbuf = g.getFramebuffer();
      uint16_t tint = fbRight ? 0x5FCC : 0xFA8A;
      for (int i = 0; i < SCREEN_W * SCREEN_H; i++) fbuf[i] = mix565(fbuf[i], tint);
    }
    char buf[24];
    // time left, as a candy-striped bar; the score in a star
    uint32_t left = t < SESSION_MS ? SESSION_MS - t : 0;
    int bw = (int)((SCREEN_W - 70) * left / SESSION_MS);
    g.fillRoundRect(10, 12, SCREEN_W - 68, 14, 7, 0x6A0F);
    g.fillRoundRect(12, 14, SCREEN_W - 72, 10, 5, 0xFFDF);
    for (int x = 0; x < bw - 4; x += 8) {
      uint16_t c = left < 10000 ? ((x / 8) & 1 ? 0xFB08 : 0xFD20) : ((x / 8) & 1 ? 0xFB56 : 0xFFFF);
      g.fillRect(12 + x + 2, 15, x + 8 < bw - 4 ? 8 : bw - 4 - x, 8, c);
    }
    snprintf(buf, sizeof buf, "%lu", (unsigned long)((left + 999) / 1000));
    textCentreOutlined(g, 32, 1, col::WHITE, 0x6A0F, buf);
    int sx = SCREEN_W - 30, sy = 20;
    for (int k = 0; k < 5; k++) {   // a five-point star
      float a0 = -1.5708f + k * 1.2566f, a1 = a0 + 0.6283f, a2 = a0 + 1.2566f;
      g.fillTriangle(sx, sy, sx + (int)(cosf(a0) * 17), sy + (int)(sinf(a0) * 17), sx + (int)(cosf(a1) * 7), sy + (int)(sinf(a1) * 7), 0xFEA0);
      g.fillTriangle(sx, sy, sx + (int)(cosf(a1) * 7), sy + (int)(sinf(a1) * 7), sx + (int)(cosf(a2) * 17), sy + (int)(sinf(a2) * 17), 0xFEA0);
    }
    snprintf(buf, sizeof buf, "%d", score);
    textMid(g, sx, sy + 1, 1, 0x6A0F, buf);
    // the blackboard
    int shake = fb && !fbRight ? ((t - fbAt) / 40 % 2 ? 6 : -6) : 0;
    int bx = 18 + shake, by = 50;
    g.fillRoundRect(bx, by, SCREEN_W - 36, 84, 10, 0x8A22);        // the wooden frame
    g.fillRoundRect(bx + 2, by + 2, SCREEN_W - 40, 80, 9, 0xB3A6);
    g.fillRoundRect(bx + 8, by + 8, SCREEN_W - 52, 68, 6, 0x2B2A);  // the board
    g.fillRect(bx + 30, by + 80, SCREEN_W - 96, 5, 0x8A22);         // its chalk ledge
    g.fillRect(bx + 44, by + 77, 12, 3, 0xFFFF);                    // a stick of chalk
    snprintf(buf, sizeof buf, "%d %c %d", a, op, b);
    textMid(g, SCREEN_W / 2 + shake, by + 36, 3, 0xF7BE, buf);
    textAt(g, bx + 14, by + 12, 1, 0x7D2F, "= ?");
    // the answers: gumdrops in four candy colours
    static const uint16_t FILL[4] = {0xFC59, 0x6F7A, 0x8E3F, 0xFF4E}, DARK[4] = {0xC1CF, 0x2C71, 0x435C, 0xCD02};
    for (int i = 0; i < 4; i++) {
      bool on = i == sel;
      int x = 18 + (i % 2) * 108, y = 154 + (i / 2) * 70;
      if (on && !fb) y -= 3 + (int)(3 * sinf(t * 0.008f));      // the chosen one bobs
      uint16_t fill = FILL[i], dark = DARK[i];
      if (fb && choices[i] == answer) { fill = 0x7FCE; dark = 0x2DA6; }
      else if (fb && on && !fbRight) { fill = 0xFAAA; dark = 0xB800; }
      if (on) g.fillRoundRect(x - 4, y - 4, 104, 66, 16, 0xFFE0);  // a gold glow
      g.fillRoundRect(x, y + 4, 96, 54, 14, dark);                  // its shadow side
      g.fillRoundRect(x, y, 96, 54, 14, 0x6A0F);
      g.fillRoundRect(x + 2, y + 2, 92, 48, 12, fill);
      g.fillRoundRect(x + 10, y + 6, 40, 6, 3, mix565(fill, 0xFFFF));   // shine
      snprintf(buf, sizeof buf, "%d", choices[i]);
      textMid(g, x + 48, y + 28, 2, 0x6A0F, buf);
      if (fb && on && !fbRight) {   // a cross
        for (int d = -1; d <= 1; d++) {
          g.drawLine(x + 76 + d, y + 8, x + 88 + d, y + 20, col::WHITE);
          g.drawLine(x + 88 + d, y + 8, x + 76 + d, y + 20, col::WHITE);
        }
      }
      if (fb && fbRight && choices[i] == answer) {   // stars burst out of it
        float k = (t - fbAt) / (float)FEEDBACK_MS;
        for (int s2 = 0; s2 < 8; s2++) {
          float a2 = s2 * 0.785f + 0.3f;
          int r2 = 20 + (int)(k * 50);
          int px = x + 48 + (int)(cosf(a2) * r2), py = y + 27 + (int)(sinf(a2) * r2 * 0.8f);
          g.fillCircle(px, py, 3 - (int)(k * 2), s2 & 1 ? 0xFEA0 : 0xFFFF);
        }
      }
    }
    textCentreOutlined(g, 304, 1, col::WHITE, 0x6A0F, "turn: pick  click: answer  A: pause");
  }
};

static MathsGame maths;
Game *gameMaths() { return &maths; }
