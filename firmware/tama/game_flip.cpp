// Oh Flip (spec 17.3 #2): a little block bounces by itself. Each take-off knocks it over
// (a quarter, half or three-quarter turn); hold the click to spin it, let go to stop, and it
// must come down upright. A good landing is another bounce, and every other one a coin; a bad one ends it.
#include "games.h"
#include "sound.h"
#include <math.h>
#include <stdio.h>
#include "hal.h"
#include "ui.h"
#include "wear.h"
#include "market_data.h"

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
  int per() const override { return 2; }   // a coin for every other one: the 1st, 3rd, 5th ...
  bool clickHeld() const override { return true; }

  void takeOff(uint32_t t) {
    upAt = t;
    soundPlay(SFX_G_BOUNCE);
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
    bool was = held;
    held = (hal_buttons() & BTN_PUSH) != 0;
    if (held && !was) soundPlay(SFX_G_SPIN);
    if (held) rot = fmodf(rot + SPIN * dt, 360.0f);
    if (t - upAt >= AIR_MS) {
      float off = fmodf(rot, 360.0f);
      if (off > 180) off -= 360;
      if (fabsf(off) <= OK_DEG) {
        score++;
        coins = (score + 1) / 2;
        landedOk = true;
        okAt = t;
        takeOff(t);
        soundPlay(SFX_G_POINT);   // over the bounce: the landing counted
      } else {
        splat = true;
        endAt = t;
        soundPlay(SFX_G_CRASH);
      }
    }
    return true;
  }

  void draw(Canvas &g, uint32_t t) override {
    gameBg(g, GBG_FLIP);
    // the springy pad
    g.fillRoundRect(X - 34, FLOOR - 6, 68, 10, 4, 0xF2A8);
    if (splat) {
      for (int k = 0; k < 7; k++) g.fillCircle(X - 30 + k * 10, FLOOR - 4 - (k % 2) * 3, 7, 0xFB56);
      g.fillCircle(X, FLOOR - 10, 14, 0xFB56);
    } else {
      // the jelly block: its body (rows 10-33 of the 24 x 34 picture, under its party hat, which
      // shows the way up) turns about its own middle, 5 picture pixels below the picture's
      float cy = FLOOR - 6 - S / 2 - height(t), sc = S / 24.0f, a = rot * 3.14159265f / 180, o = 5 * sc;
      marketArtDrawTurned(g, ART_GAME_JELLY, X + (int)(o * sinf(a)), (int)(cy - o * cosf(a)), sc, false, rot);
    }
    if (landedOk && t - okAt < 400) textMid(g, X + 50, FLOOR - 40, 2, col::GOLD, "+1");
    char buf[16];
    snprintf(buf, sizeof buf, "%d", score);
    textCentreOutlined(g, 22, 2, col::WHITE, 0x3007, buf);
    textCentreOutlined(g, 306, 1, col::WHITE, 0x3007, splat ? "Splat!" : held ? "spinning..." : "hold to spin  A: pause");
  }
};

static FlipGame flip;
Game *gameFlip() { return &flip; }
