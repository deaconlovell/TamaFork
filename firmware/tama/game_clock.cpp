// Clock Game (spec 17.3 #10): set the clock to the time shown. Every time starts at 12:00; turning
// moves the minute hand 5 minutes a click and the hour hand follows it, as on a real clock
// (turning fast moves 15 minutes a click, since 6:30 is 78 clicks away). Click to answer: right
// or wrong, the next time comes straight away. As many as you can in 40 s; 3 coins each right.
#include "games.h"
#include "sound.h"
#include <math.h>
#include <stdio.h>
#include "hal.h"
#include "ui.h"

struct ClockGame : Game {
  static const uint32_t SESSION_MS = 40000, RESULT_MS = 700, FAST_MS = 70;
  static const int CX = SCREEN_W / 2, CY = 186, R = 76;
  int target = 0;              // the time to set, in 5-minute steps from 12:00 (0..143)
  int pos = 0;                 // where the hands are, in 5-minute steps (any whole number)
  uint32_t resultAt = 0, lastTurn = 0;
  bool showing = false, right = false;
  int lastTenth = -1, tries = 0;
  ClockGame() : Game("Clock Game", "correct", "Set the clock: as many as you can") {}

  void newTime() {
    do target = hal_random(144); while (target == 0);   // not 12:00 itself
    pos = 0;
    showing = false;
  }
  void start(uint32_t t) override {
    (void)t;
    tries = 0;
    lastTenth = -1;
    lastTurn = 0;
    newTime();
  }
  static int hourOf(int steps) { int h = ((steps / 12) % 12 + 12) % 12; return h ? h : 12; }
  void input(Ev e, uint32_t t) override {
    if (showing) return;
    if (e == EV_CW || e == EV_CCW) {
      int step = lastTurn && t - lastTurn < FAST_MS ? 3 : 1;   // spun fast: 15 minutes a click
      lastTurn = t;
      pos += e == EV_CW ? step : -step;
    } else if (e == EV_CLICK) {
      tries++;
      right = ((pos % 144) + 144) % 144 == target;
      if (right) { score++; coins += 3; }
      soundPlay(right ? SFX_G_RIGHT : SFX_G_WRONG);
      showing = true;
      resultAt = t;
    }
  }
  bool update(uint32_t t) override {
    if (showing && t - resultAt >= RESULT_MS) {
      if (t >= SESSION_MS) { over = true; return true; }
      newTime();
      return true;
    }
    if (!showing && t >= SESSION_MS) { over = true; return true; }
    int s = (int)(t / 100);
    if (s != lastTenth) { lastTenth = s; return true; }
    return false;
  }

  static void hand(Canvas &g, float ang, int len, int w, uint16_t c, uint16_t edge) {
    float dx = sinf(ang), dy = -cosf(ang), px = -dy, py = dx;
    int tx = CX + (int)(dx * len), ty = CY + (int)(dy * len);
    for (int pass = 0; pass < 2; pass++) {   // a dark edge, then the hand
      int ww = w + (pass ? 0 : 1);
      uint16_t cc = pass ? c : edge;
      g.fillTriangle(CX + (int)(px * ww), CY + (int)(py * ww), CX - (int)(px * ww), CY - (int)(py * ww), tx, ty, cc);
      g.fillCircle(tx, ty, pass ? 1 : 2, cc);
    }
  }

  void draw(Canvas &g, uint32_t t) override {
    // a candy-striped wall
    for (int y = 0; y < SCREEN_H; y++) g.fillRect(0, y, SCREEN_W, 1, ((y / 16) & 1) ? 0xFE19 : 0xFDB8);
    char buf[32];
    // time left
    uint32_t left = t < SESSION_MS ? SESSION_MS - t : 0;
    g.fillRoundRect(12, 10, SCREEN_W - 24, 8, 4, 0xB410);
    g.fillRoundRect(12, 10, (int)((SCREEN_W - 24) * left / SESSION_MS), 8, 4, left < 8000 ? col::WARN : 0x4C9F);
    // the time to set, on a little sign
    g.fillRoundRect(54, 26, SCREEN_W - 108, 44, 10, 0x6A0F);
    g.fillRoundRect(57, 29, SCREEN_W - 114, 38, 8, 0xFFDF);
    snprintf(buf, sizeof buf, "%d:%02d", hourOf(target), (target % 12) * 5);
    textMid(g, SCREEN_W / 2, 48, 3, 0x6A0F, buf);
    snprintf(buf, sizeof buf, "%d right", score);
    textCentreOutlined(g, 76, 1, col::WHITE, 0x6A0F, buf);
    // the alarm clock: bells, legs, a rim that flashes green or red
    uint16_t rim = showing ? (right ? 0x2E8A : col::BAD) : 0xF9D3;
    for (int s = -1; s <= 1; s += 2) {
      g.fillCircle(CX + s * 58, CY - 70, 20, 0x6A0F);
      g.fillCircle(CX + s * 58, CY - 70, 17, rim);
      g.fillCircle(CX + s * 62, CY - 74, 5, 0xFF7D);   // shine
      g.fillTriangle(CX + s * 50, CY + 64, CX + s * 64, CY + 64, CX + s * 70, CY + 90, 0x6A0F);
    }
    g.fillRect(CX - 3, CY - R - 18, 7, 12, 0x6A0F);
    g.fillCircle(CX, CY - R - 20, 6, 0x6A0F);
    g.fillCircle(CX, CY, R + 12, 0x6A0F);
    g.fillCircle(CX, CY, R + 9, rim);
    g.fillCircle(CX - 30, CY - 50, 8, 0xFF7D);           // shine on the rim
    g.fillCircle(CX, CY, R, 0x6A0F);
    g.fillCircle(CX, CY, R - 2, 0xFFFF);
    for (int i = 0; i < 12; i++) {
      float a = i * 3.14159265f / 6;
      int x = CX + (int)(sinf(a) * (R - 16)), y = CY - (int)(cosf(a) * (R - 16));
      snprintf(buf, sizeof buf, "%d", i ? i : 12);
      textMid(g, x, y, i % 3 ? 1 : 2, i % 3 ? 0x8A52 : 0x6A0F, buf);
      for (int m = 1; m < 5; m++) {
        float b = (i * 5 + m) * 3.14159265f / 30;
        g.fillCircle(CX + (int)(sinf(b) * (R - 5)), CY - (int)(cosf(b) * (R - 5)), 1, 0xDD5A);
      }
    }
    // the hands: the hour hand follows the minutes (a twelfth of the way round an hour)
    int shown = showing && !right ? target : pos;
    float minA = shown * 3.14159265f / 6, hourA = shown * 3.14159265f / 72;
    if (showing && !right) {   // where they were left, faintly
      hand(g, pos * 3.14159265f / 72, R - 40, 3, 0xD69A, 0xD69A);
      hand(g, pos * 3.14159265f / 6, R - 14, 2, 0xD69A, 0xD69A);
    }
    hand(g, hourA, R - 40, 4, 0xF2B2, 0x6A0F);
    hand(g, minA, R - 14, 3, 0x4C9F, 0x6A0F);
    g.fillCircle(CX, CY, 6, 0x6A0F);
    g.fillCircle(CX, CY, 3, 0xFEA0);
    if (showing) {
      if (right) textCentreOutlined(g, 290, 2, col::WHITE, 0x2E8A, "Right!");
      else textCentreOutlined(g, 290, 2, col::WHITE, col::BAD, "Not quite");
    }
    textCentreOutlined(g, 310, 1, col::WHITE, 0x6A0F, "turn: hands  click: set  A: pause");
  }
};

static ClockGame clockGame;
Game *gameClock() { return &clockGame; }
