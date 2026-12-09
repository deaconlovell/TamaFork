// Clock Game (spec 17.3 #10): set the minute hand to match the time shown. Turning moves it
// 5 minutes; the hour hand already points at the hour. Click to answer. Three rounds of 10 s;
// a right answer pays 5 + 2 for every whole second left. Score = the coins (most 75).
#include "games.h"
#include <math.h>
#include <stdio.h>
#include "hal.h"
#include "ui.h"

struct ClockGame : Game {
  static const uint32_t ROUND_MS = 10000, RESULT_MS = 1300;
  static const int ROUNDS = 3, CX = SCREEN_W / 2, CY = 168, R = 84;
  int round = 0, hour = 3, minute = 0, hand = 0;   // hand: 0..11 (x 5 minutes)
  uint32_t roundAt = 0, resultAt = 0;
  bool showing = false, right = false;
  int got = 0, lastSec = -1;
  ClockGame() : Game("Clock Game", "coins", "Turn the minute hand, click to set") {}

  void newRound(uint32_t t) {
    hour = 1 + hal_random(12);
    minute = hal_random(12);
    hand = (minute + 3 + hal_random(7)) % 12;   // never already right
    roundAt = t;
    showing = false;
  }
  void start(uint32_t t) override {
    round = 0;
    lastSec = -1;
    newRound(t);
  }
  void answer(uint32_t t, bool timedOut) {
    right = !timedOut && hand == minute;
    uint32_t left = t - roundAt < ROUND_MS ? ROUND_MS - (t - roundAt) : 0;
    got = right ? 5 + (int)(left / 1000) * 2 : 0;
    score += got;
    coins += got;
    showing = true;
    resultAt = t;
  }
  void input(Ev e, uint32_t t) override {
    if (showing) return;
    if (e == EV_CW) hand = (hand + 1) % 12;
    else if (e == EV_CCW) hand = (hand + 11) % 12;
    else if (e == EV_CLICK) answer(t, false);
  }
  bool update(uint32_t t) override {
    if (showing) {
      if (t - resultAt >= RESULT_MS) {
        if (++round >= ROUNDS) { over = true; return true; }
        newRound(t);
        return true;
      }
      return false;
    }
    if (t - roundAt >= ROUND_MS) { answer(t, true); return true; }
    int s = (int)((t - roundAt) / 100);
    if (s != lastSec) { lastSec = s; return true; }
    return false;
  }

  static void handLine(Canvas &g, float ang, int len, int thick, uint16_t c) {
    float dx = sinf(ang), dy = -cosf(ang);
    for (int k = -thick; k <= thick; k++)
      for (int j = -thick; j <= thick; j++)
        g.drawLine(CX + j, CY + k, CX + j + (int)(dx * len), CY + k + (int)(dy * len), c);
  }

  void draw(Canvas &g, uint32_t t) override {
    g.fillScreen(0x2109);
    char buf[32];
    // the target, as a digital clock
    g.fillRoundRect(50, 18, SCREEN_W - 100, 46, 10, 0x0841);
    g.drawRoundRect(50, 18, SCREEN_W - 100, 46, 10, 0x4C9F);
    snprintf(buf, sizeof buf, "%d:%02d", hour, minute * 5);
    textMid(g, SCREEN_W / 2, 41, 3, 0x67FC, buf);
    snprintf(buf, sizeof buf, "Round %d of %d", round + 1, ROUNDS);
    textAt(g, 12, 70, 1, col::GREY, buf);
    snprintf(buf, sizeof buf, "%d coins", score);
    textRight(g, SCREEN_W - 12, 70, 1, col::GOLD, buf);
    // the face
    uint16_t rim = showing ? (right ? col::GOOD : col::BAD) : 0xFC60;
    g.fillCircle(CX, CY, R + 6, rim);
    g.fillCircle(CX, CY, R, 0xFFBA);
    for (int i = 0; i < 12; i++) {
      float a = i * 3.14159265f / 6;
      int x = CX + (int)(sinf(a) * (R - 14)), y = CY - (int)(cosf(a) * (R - 14));
      snprintf(buf, sizeof buf, "%d", i ? i : 12);
      textMid(g, x, y, 1, 0x3007, buf);
      for (int m = 1; m < 5; m++) {
        float b = (i * 5 + m) * 3.14159265f / 30;
        g.fillCircle(CX + (int)(sinf(b) * (R - 4)), CY - (int)(cosf(b) * (R - 4)), 1, 0x9CD3);
      }
    }
    // the hour hand points straight at the hour; the minute hand is the player's
    handLine(g, (hour % 12) * 3.14159265f / 6, R - 42, 2, 0x3007);
    int shownHand = showing && !right ? minute : hand;
    if (showing && !right)   // where it was left, faintly
      handLine(g, hand * 3.14159265f / 6, R - 18, 0, 0xBDF7);
    handLine(g, shownHand * 3.14159265f / 6, R - 18, 1, showing ? (right ? 0x1B44 : col::BAD) : 0x2C85);
    g.fillCircle(CX, CY, 5, 0x3007);
    // time left, or how the round went
    if (showing) {
      if (right) snprintf(buf, sizeof buf, "Right! +%d", got);
      else snprintf(buf, sizeof buf, "It was %d:%02d", hour, minute * 5);
      textCentreOutlined(g, 268, 2, right ? col::GOOD : col::WARN, col::BLACK, buf);
    } else {
      uint32_t left = ROUND_MS - (t - roundAt);
      g.fillRoundRect(20, 270, SCREEN_W - 40, 10, 5, 0x4208);
      g.fillRoundRect(20, 270, (int)((SCREEN_W - 40) * left / ROUND_MS), 10, 5, left < 3000 ? col::WARN : 0x4C9F);
    }
    textCentre(g, 300, 1, 0x8410, "turn: hand  click: set  A: pause");
  }
};

static ClockGame clockGame;
Game *gameClock() { return &clockGame; }
