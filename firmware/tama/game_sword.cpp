// Sword Shoot (spec 17.3 #1): a wheel spins in the middle with coins round its rim. Click
// throws a sword up from the bottom; it sticks into the rim wherever the wheel is, and takes
// the nearest coin. A sword that hits one already there ends the game.
// Score = swords placed, 1 coin each.
#include "games.h"
#include <math.h>
#include <stdio.h>
#include "hal.h"
#include "ui.h"

struct SwordGame : Game {
  static const int CX = 120, CY = 128, R = 44, MAXS = 40, COINS = 8;
  static constexpr float PI_F = 3.14159265f;
  static constexpr float HIT = 0.21f;        // radians: closer than this to another sword = a hit
  static const uint32_t FLY_MS = 140, END_MS = 900;
  float angle = 0, speed = 0.0018f;          // the wheel, radians and radians per ms
  float swords[MAXS];                        // where each sword sits, in the wheel's own angle
  int n = 0;
  bool coin[COINS];
  float coinOff = 0;
  bool flying = false, dead = false;
  uint32_t flyAt = 0, deadAt = 0, lastT = 0;
  SwordGame() : Game("Sword Shoot", "swords", "Click to throw a sword") {}

  static float wrap(float a) {
    while (a < 0) a += 2 * PI_F;
    while (a >= 2 * PI_F) a -= 2 * PI_F;
    return a;
  }
  static float gap(float a, float b) {
    float d = fabsf(wrap(a) - wrap(b));
    return d > PI_F ? 2 * PI_F - d : d;
  }
  void refill() {
    for (bool &c : coin) c = true;
    coinOff = hal_random(628) / 100.0f;
  }

  void start(uint32_t t) override {
    angle = 0;
    speed = 0.0018f;
    n = 0;
    flying = dead = false;
    lastT = t;
    refill();
    // two swords to begin with, so there's something to miss
    swords[n++] = 0.6f;
    swords[n++] = 3.6f;
  }

  void input(Ev e, uint32_t t) override {
    if (e == EV_CLICK && !flying && !dead) { flying = true; flyAt = t; }
  }

  void land(uint32_t t) {
    flying = false;
    float local = wrap(PI_F / 2 - angle);   // the bottom of the wheel, in the wheel's angle
    for (int i = 0; i < n; i++)
      if (gap(local, swords[i]) < HIT) { dead = true; deadAt = t; return; }
    if (n < MAXS) swords[n++] = local;
    score++;
    coins++;
    int best = -1;
    float bd = 99;
    for (int i = 0; i < COINS; i++) {
      float d = gap(local, coinOff + i * 2 * PI_F / COINS);
      if (coin[i] && d < bd) { bd = d; best = i; }
    }
    if (best >= 0) coin[best] = false;
    bool any = false;
    for (bool c : coin) any |= c;
    if (!any) refill();
    if (score % 6 == 0) speed = -speed * 1.08f;   // now and then it turns round, a little faster
  }

  bool update(uint32_t t) override {
    uint32_t dt = t - lastT;
    lastT = t;
    if (dead) {
      if (t - deadAt >= END_MS) over = true;
      return true;
    }
    angle = wrap(angle + speed * dt);
    if (flying && t - flyAt >= FLY_MS) land(t);
    return true;
  }

  // a sword stuck in the rim at world angle a: its point in the wood, its handle outward
  void sword(Canvas &g, float a, int len, uint16_t blade) {
    float c = cosf(a), s = sinf(a), nx = -s, ny = c;   // along it, and across it
    auto P = [&](float along, float across, int &x, int &y) {
      x = CX + (int)(c * along + nx * across);
      y = CY + (int)(s * along + ny * across);
    };
    int x0, y0, x1, y1, x2, y2, x3, y3;
    P(R - 8, 0, x0, y0);                    // the point
    P(R + 2, -3, x1, y1);
    P(R + 2, 3, x2, y2);
    g.fillTriangle(x0, y0, x1, y1, x2, y2, blade);
    P(R + len - 12, -3, x3, y3);
    int x4, y4;
    P(R + len - 12, 3, x4, y4);
    g.fillTriangle(x1, y1, x2, y2, x3, y3, blade);
    g.fillTriangle(x2, y2, x3, y3, x4, y4, blade);
    P(R + len - 12, -8, x1, y1);            // the guard
    P(R + len - 12, 8, x2, y2);
    for (int k = 0; k < 3; k++) g.drawLine(x1 + (int)(c * k), y1 + (int)(s * k), x2 + (int)(c * k), y2 + (int)(s * k), col::GOLD_DK);
    P(R + len - 9, 0, x1, y1);              // the handle
    P(R + len, 0, x2, y2);
    for (int k = -1; k <= 1; k++) g.drawLine(x1 + (int)(nx * k), y1 + (int)(ny * k), x2 + (int)(nx * k), y2 + (int)(ny * k), 0x8A22);
    g.fillCircle(x2, y2, 3, col::GOLD);
  }

  void draw(Canvas &g, uint32_t t) override {
    g.fillScreen(dead ? 0x6086 : 0x2A4B);
    for (int y = 230; y < SCREEN_H; y += 8) g.fillRect(0, y, SCREEN_W, 4, 0x2209);
    // swords already in
    for (int i = 0; i < n; i++) sword(g, swords[i] + angle, 34, 0xCE79);
    // the wheel
    g.fillCircle(CX, CY, R, 0x8A22);
    g.fillCircle(CX, CY, R - 5, 0xB3A6);
    for (int k = 0; k < 8; k++) {
      float a = angle + k * PI_F / 4;
      g.drawLine(CX, CY, CX + (int)(cosf(a) * (R - 6)), CY + (int)(sinf(a) * (R - 6)), 0x8A22);
    }
    g.fillCircle(CX, CY, 10, col::GOLD);
    g.fillCircle(CX, CY, 5, col::GOLD_DK);
    for (int i = 0; i < COINS; i++) {
      if (!coin[i]) continue;
      float a = angle + coinOff + i * 2 * PI_F / COINS;
      int x = CX + (int)(cosf(a) * (R + 10)), y = CY + (int)(sinf(a) * (R + 10));
      g.fillCircle(x, y, 6, col::GOLD_DK);
      g.fillCircle(x, y, 4, col::GOLD);
    }
    // the sword on its way, or waiting at the bottom
    int top = CY + R + 34;
    int y = flying ? 280 - (int)((280 - top) * (float)(t - flyAt) / FLY_MS) : 280;
    if (!dead) {
      g.fillRect(CX - 1, y, 3, 22, 0xCE79);
      g.fillRect(CX - 6, y + 22, 13, 3, col::GOLD_DK);
      g.fillRect(CX - 1, y + 25, 3, 9, 0x8A22);
      g.fillTriangle(CX - 1, y, CX + 1, y, CX, y - 4, 0xCE79);
    }
    char buf[24];
    snprintf(buf, sizeof buf, "%d", score);
    textCentreOutlined(g, 18, 2, col::WHITE, 0x3007, buf);
    textCentre(g, 306, 1, 0x8410, dead ? "Clang!" : "A: pause");
  }
};

static SwordGame sword;
Game *gameSword() { return &sword; }
