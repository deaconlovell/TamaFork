// Oh Flip (spec 17.3 #2): a little block bounces by itself. Each take-off knocks it over
// (a quarter, half or three-quarter turn); hold the click to spin it, let go to stop, and it
// must come down upright. A good landing is a coin and another bounce; a bad one ends it.
#include "games.h"
#include <math.h>
#include <stdio.h>
#include "hal.h"
#include "ui.h"

struct FlipGame : Game {
  static const int X = 120, FLOOR = 250, S = 30;     // the block's middle x, the floor, its size
  static const uint32_t AIR_MS = 1150, SPLAT_MS = 900;
  static constexpr float SPIN = 0.42f;               // degrees per ms while held
  static constexpr float OK_DEG = 22.0f;             // this close to upright still lands
  float rot = 0;                                     // degrees, clockwise
  uint32_t upAt = 0, lastT = 0, endAt = 0;
  bool held = false, splat = false, landedOk = false;
  uint32_t okAt = 0;
  FlipGame() : Game("Oh Flip", "landings", "Hold to spin, land it upright") {}
  bool clickHeld() const override { return true; }

  void takeOff(uint32_t t) {
    upAt = t;
    rot = 90.0f * (1 + hal_random(3));
  }
  void start(uint32_t t) override {
    splat = landedOk = false;
    lastT = t;
    takeOff(t);
  }
  void input(Ev e, uint32_t t) override { (void)e; (void)t; }   // it reads the button itself

  float height(uint32_t t) const {   // above the floor, a parabola over AIR_MS
    float p = (float)(t - upAt) / AIR_MS;
    if (p > 1) p = 1;
    return 150.0f * 4 * p * (1 - p);
  }

  bool update(uint32_t t) override {
    uint32_t dt = t - lastT;
    lastT = t;
    if (splat) {
      if (t - endAt >= SPLAT_MS) over = true;
      return true;
    }
    held = (hal_buttons() & BTN_PUSH) != 0;
    if (held) rot = fmodf(rot + SPIN * dt, 360.0f);
    if (t - upAt >= AIR_MS) {
      float off = fmodf(rot, 360.0f);
      if (off > 180) off -= 360;
      if (fabsf(off) <= OK_DEG) {
        score++;
        coins++;
        landedOk = true;
        okAt = t;
        takeOff(t);
      } else {
        splat = true;
        endAt = t;
      }
    }
    return true;
  }

  void quad(Canvas &g, float cx, float cy, float half, float deg, uint16_t c) {
    float a = deg * 3.14159265f / 180, cs = cosf(a), sn = sinf(a);
    int px[4], py[4];
    const float CX[4] = {-1, 1, 1, -1}, CY[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; i++) {
      px[i] = (int)(cx + (CX[i] * cs - CY[i] * sn) * half);
      py[i] = (int)(cy + (CX[i] * sn + CY[i] * cs) * half);
    }
    g.fillTriangle(px[0], py[0], px[1], py[1], px[2], py[2], c);
    g.fillTriangle(px[0], py[0], px[2], py[2], px[3], py[3], c);
  }
  void dot(Canvas &g, float cx, float cy, float dx, float dy, float deg, int r, uint16_t c) {
    float a = deg * 3.14159265f / 180, cs = cosf(a), sn = sinf(a);
    g.fillCircle((int)(cx + dx * cs - dy * sn), (int)(cy + dx * sn + dy * cs), r, c);
  }

  void draw(Canvas &g, uint32_t t) override {
    g.fillScreen(0x5D7F);
    for (int i = 0; i < 4; i++) g.fillCircle(30 + i * 62, 60 + (i % 2) * 24, 14, 0xDF1F);   // clouds
    g.fillRect(0, FLOOR, SCREEN_W, SCREEN_H - FLOOR, 0x4C25);
    g.fillRect(0, FLOOR, SCREEN_W, 6, 0x6E0A);
    // the springy pad
    g.fillRoundRect(X - 34, FLOOR - 6, 68, 10, 4, 0xF2A8);
    if (splat) {
      for (int k = 0; k < 7; k++) g.fillCircle(X - 30 + k * 10, FLOOR - 4 - (k % 2) * 3, 7, 0xFB56);
      g.fillCircle(X, FLOOR - 10, 14, 0xFB56);
    } else {
      float cy = FLOOR - 6 - S / 2 - height(t);
      quad(g, X, cy, S / 2 + 2, rot, 0x3007);
      quad(g, X, cy, S / 2, rot, 0xFB56);
      dot(g, X, cy, -6, -4, rot, 3, col::WHITE);
      dot(g, X, cy, 6, -4, rot, 3, col::WHITE);
      dot(g, X, cy, -6, -4, rot, 1, 0x3007);
      dot(g, X, cy, 6, -4, rot, 1, 0x3007);
      dot(g, X, cy, 0, 6, rot, 3, 0x3007);
      dot(g, X, cy, 0, -15, rot, 3, col::GOLD);   // its hat: the way up
    }
    if (landedOk && t - okAt < 400) textMid(g, X + 50, FLOOR - 40, 2, col::GOLD, "+1");
    char buf[16];
    snprintf(buf, sizeof buf, "%d", score);
    textCentreOutlined(g, 22, 2, col::WHITE, 0x3007, buf);
    textCentre(g, 306, 1, col::WHITE, splat ? "Splat!" : held ? "spinning..." : "hold to spin  A: pause");
  }
};

static FlipGame flip;
Game *gameFlip() { return &flip; }
