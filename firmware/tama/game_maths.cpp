// Quick Maths (spec 17.3 #7): 60 seconds of sums. Each has four answers: turn to pick one,
// click to answer. Right = a green flash, wrong = a shake; either way the next one comes.
// 2 coins for each right answer.
#include "games.h"
#include <stdio.h>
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
  MathsGame() : Game("Quick Maths", "correct", "Turn to pick, click to answer") {}

  void next() {
    int kind = hal_random(3);
    if (kind == 0) { a = 10 + hal_random(90); b = 10 + hal_random(90); op = '+'; answer = a + b; }
    else if (kind == 1) {
      a = 10 + hal_random(90); b = 10 + hal_random(90);
      if (b > a) { int t = a; a = b; b = t; }
      op = '-'; answer = a - b;
    } else { a = 2 + hal_random(8); b = 2 + hal_random(8); op = 'x'; answer = a * b; }
    // three near misses, all different and not below zero
    // (sums: off by one, two or ten; times: one row out, or off by one or two)
    const int OFF[] = {1, -1, 2, -2, 10, -10, 9, 11, -9, -11, 3, -3};
    const int XOFF[] = {a, -a, b, -b, 1, -1, 2, -2};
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
      if (fbRight) { score++; coins += 2; }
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

  void draw(Canvas &g, uint32_t t) override {
    uint16_t bg = 0x2109;
    if (fb) bg = fbRight ? 0x1B44 : 0x6086;
    g.fillScreen(bg);
    // time left
    uint32_t left = t < SESSION_MS ? SESSION_MS - t : 0;
    g.fillRoundRect(12, 12, SCREEN_W - 24, 10, 5, 0x4208);
    g.fillRoundRect(12, 12, (int)((SCREEN_W - 24) * left / SESSION_MS), 10, 5, left < 10000 ? col::WARN : 0x4C9F);
    char buf[24];
    snprintf(buf, sizeof buf, "%lu s", (unsigned long)((left + 999) / 1000));
    textAt(g, 12, 30, 1, col::WHITE, buf);
    snprintf(buf, sizeof buf, "%d right", score);
    textRight(g, SCREEN_W - 12, 30, 1, col::GOLD, buf);
    // the sum
    int shake = fb && !fbRight ? ((t - fbAt) / 40 % 2 ? 6 : -6) : 0;
    snprintf(buf, sizeof buf, "%d %c %d", a, op, b);
    g.fillRoundRect(16 + shake, 60, SCREEN_W - 32, 70, 12, 0xFFBA);
    textMid(g, SCREEN_W / 2 + shake, 95, 3, 0x3007, buf);
    // the answers, 2 x 2
    for (int i = 0; i < 4; i++) {
      int x = 16 + (i % 2) * 108, y = 150 + (i / 2) * 76;
      bool on = i == sel;
      uint16_t fill = on ? col::GOLD : 0x4A69;
      if (fb && choices[i] == answer) fill = col::GOOD;
      else if (fb && on && !fbRight) fill = col::BAD;
      g.fillRoundRect(x, y, 100, 66, 10, on ? col::WHITE : 0x2945);
      g.fillRoundRect(x + 3, y + 3, 94, 60, 8, fill);
      snprintf(buf, sizeof buf, "%d", choices[i]);
      textMid(g, x + 50, y + 33, 2, on || fb ? 0x3007 : col::WHITE, buf);
    }
    textCentre(g, 306, 1, 0x8410, "A: pause");
  }
};

static MathsGame maths;
Game *gameMaths() { return &maths; }
