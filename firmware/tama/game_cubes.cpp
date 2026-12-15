// Cube Count (spec 17.3 #9): a pile of stacked cubes, some hidden behind or under others.
// Turn to set how many there are, click to answer. Right = a green flash, wrong = a shake,
// then the next pile. 25 seconds; 2 coins for each right answer.
#include "games.h"
#include "sound.h"
#include <stdio.h>
#include "hal.h"
#include "ui.h"

struct CubeGame : Game {
  static const uint32_t SESSION_MS = 25000, FEEDBACK_MS = 600;   // 25 s: a minute dragged (Ber)
  static const int G = 3, MAXH = 4, CW = 22, CH = 13, CZ = 24;   // a cube's half-width, half-height of its top, its side
  uint8_t h[G][G];
  int answer = 0, guess = 1, lastSec = -1;
  bool fb = false, fbRight = false;
  uint32_t fbAt = 0;
  CubeGame() : Game("Cube Count", "correct", "Count every cube, even hidden ones") {}

  void next() {
    // stacks get lower toward the front, so each cube rests on something
    int total;
    do {
      total = 0;
      for (int y = 0; y < G; y++)
        for (int x = 0; x < G; x++) {
          int cap = MAXH - (x + y) / 2;
          int v = hal_random(cap + 1);
          if (x > 0 && v > h[y][x - 1]) v = h[y][x - 1];   // nothing floats over a hole
          if (y > 0 && v > h[y - 1][x]) v = h[y - 1][x];
          h[y][x] = (uint8_t)v;
          total += v;
        }
    } while (total < 3);
    answer = total;
    guess = 1;
  }

  void start(uint32_t t) override {
    (void)t;
    fb = false;
    lastSec = -1;
    next();
  }

  void input(Ev e, uint32_t t) override {
    if (fb) return;
    if (e == EV_CW && guess < 36) guess++;
    else if (e == EV_CCW && guess > 1) guess--;
    else if (e == EV_CLICK) {
      fbRight = guess == answer;
      if (fbRight) { score++; coins += 2; }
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
    int sec = (int)(t / 100);
    if (sec != lastSec) { lastSec = sec; d = true; }
    return d || fb;
  }

  void cube(Canvas &g, int cx, int cy) {   // (cx, cy) = the middle of its top
    const uint16_t TOP = 0xFE19, LEFT = 0xFB56, RIGHT = 0xB0CC, EDGE = 0x3007;
    g.fillTriangle(cx, cy - CH, cx + CW, cy, cx - CW, cy, TOP);
    g.fillTriangle(cx, cy + CH, cx + CW, cy, cx - CW, cy, TOP);
    g.fillTriangle(cx - CW, cy, cx, cy + CH, cx - CW, cy + CZ, LEFT);
    g.fillTriangle(cx, cy + CH, cx, cy + CH + CZ, cx - CW, cy + CZ, LEFT);
    g.fillTriangle(cx + CW, cy, cx, cy + CH, cx + CW, cy + CZ, RIGHT);
    g.fillTriangle(cx, cy + CH, cx, cy + CH + CZ, cx + CW, cy + CZ, RIGHT);
    g.drawLine(cx, cy - CH, cx + CW, cy, EDGE);
    g.drawLine(cx + CW, cy, cx, cy + CH, EDGE);
    g.drawLine(cx, cy + CH, cx - CW, cy, EDGE);
    g.drawLine(cx - CW, cy, cx, cy - CH, EDGE);
    g.drawLine(cx - CW, cy, cx - CW, cy + CZ, EDGE);
    g.drawLine(cx + CW, cy, cx + CW, cy + CZ, EDGE);
    g.drawLine(cx, cy + CH, cx, cy + CH + CZ, EDGE);
    g.drawLine(cx - CW, cy + CZ, cx, cy + CH + CZ, EDGE);
    g.drawLine(cx + CW, cy + CZ, cx, cy + CH + CZ, EDGE);
  }

  void draw(Canvas &g, uint32_t t) override {
    gameBg(g, GBG_CUBES, 0, fb ? (fbRight ? 0x07E0 : 0xF800) : 0);
    g.fillRoundRect(6, 4, SCREEN_W - 12, 33, 8, 0x3186);   // so the top line reads over the toys
    uint32_t left = t < SESSION_MS ? SESSION_MS - t : 0;
    g.fillRoundRect(12, 10, SCREEN_W - 24, 8, 4, 0x2945);
    g.fillRoundRect(12, 10, (int)((SCREEN_W - 24) * left / SESSION_MS), 8, 4, left < 7000 ? col::WARN : 0x5E7F);
    char buf[24];
    snprintf(buf, sizeof buf, "%d right", score);
    textRight(g, SCREEN_W - 12, 26, 1, col::GOLD, buf);
    // back to front, bottom to top
    int shake = fb && !fbRight ? ((t - fbAt) / 40 % 2 ? 5 : -5) : 0;
    const int OX = 120 + shake, OY = 172;
    for (int s = 0; s <= 2 * (G - 1); s++)
      for (int y = 0; y < G; y++) {
        int x = s - y;
        if (x < 0 || x >= G) continue;
        for (int z = 0; z < h[y][x]; z++) cube(g, OX + (x - y) * CW, OY + (x + y) * CH - z * CZ - 60);
      }
    // the answer
    g.fillRoundRect(70, 236, 100, 52, 12, col::WHITE);
    g.fillRoundRect(73, 239, 94, 46, 10, fb ? (fbRight ? col::GOOD : col::BAD) : col::GOLD);
    snprintf(buf, sizeof buf, "%d", guess);
    textMid(g, 120, 262, 3, 0x3007, buf);
    textMid(g, 52, 262, 2, col::WHITE, "<");
    textMid(g, 188, 262, 2, col::WHITE, ">");
    if (fb && !fbRight) {
      snprintf(buf, sizeof buf, "It was %d", answer);
      textCentreOutlined(g, 222, 1, col::WHITE, 0x3007, buf);
    }
    textCentreOutlined(g, 306, 1, col::WHITE, 0x3007, "turn: count  click: answer");
  }
};

static CubeGame cubes;
Game *gameCubes() { return &cubes; }
