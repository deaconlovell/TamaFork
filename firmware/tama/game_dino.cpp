// Running Man (spec 17.3 #8; was Dino Run, renamed by Ber): the pet runs along at a steady speed; click to jump. Each obstacle
// has a coin over it, collected by jumping it. Running into one ends the game.
// Score = obstacles cleared, 1 coin each. The pet runs at half size; the jump rises quickly and
// falls faster still, and a press just before landing jumps again as soon as it lands.
#include "games.h"
#include <stdio.h>
#include "hal.h"
#include "ui.h"
#include "pet.h"
#include "sprite.h"

struct DinoGame : Game {
  static const int GROUND = 250, RX = 56, RH = 30;   // the runner's feet are at x RX
  static constexpr float SIZE = 0.5f;          // the pet's picture, scaled: full size was too big (Ber)
  static const uint32_t BUFFER_MS = 150;       // a press this soon before landing still jumps
  int hl = -13, hr = 13;     // the runner's left and right edge (from the pet's own pixels)
  uint8_t runAct = ACT_IDLE;
  bool flip = false;         // its art faces left: mirror it so it faces the way it runs
  static const int MAXOBS = 4;
  static constexpr float SPEED = 0.15f;        // px per ms (150 px/s)
  static constexpr float JUMP_V = -0.62f;       // px per ms, up
  static constexpr float GRAV_UP = 0.0024f;    // px per ms per ms, rising
  static constexpr float GRAV_DOWN = 0.0042f;  // and falling: a snappier landing
  struct Obs { bool on; float x; uint8_t w, h; bool cleared; };
  Obs obs[MAXOBS];
  float y = 0, vy = 0;       // the runner's height above the ground (0 = on it; up is negative)
  uint32_t lastT = 0, nextAt = 0, deadAt = 0, wantAt = 0;
  bool want = false;         // a jump pressed in the air, waiting to land
  bool dead = false;
  float scroll = 0;
  DinoGame() : Game("Running Man", "jumps", "Click to jump the hurdles") {}

  void start(uint32_t t) override {
    for (Obs &o : obs) o.on = false;
    y = vy = 0;
    lastT = t;
    nextAt = t + 1200;
    dead = false;
    want = false;
    scroll = 0;
    hl = -13; hr = 13;
    Sprite &s = petSprite();
    int l, r, lift;
    uint8_t a = ACT_IDLE;   // a walk that faces right, else any walk or the idle, mirrored if need be
    if (s.has(ACT_WALKR) && !spriteFacesLeft(s, ACT_WALKR)) a = ACT_WALKR;
    else if (s.has(ACT_WALKL) && !spriteFacesLeft(s, ACT_WALKL)) a = ACT_WALKL;
    else if (s.has(ACT_WALKR)) a = ACT_WALKR;
    runAct = a;
    flip = s.loaded && spriteFacesLeft(s, a);
    if (s.loaded && spriteFootprint(s, a, 0, l, r, lift) && r - l > 8) {
      if (flip) { int t = l; l = -r; r = -t; }
      l = (int)(l * SIZE); r = (int)(r * SIZE);
      hl = l > -30 ? l : -30;
      hr = r < 30 ? r : 30;
    }
  }

  void input(Ev e, uint32_t t) override {
    if (e != EV_CLICK || dead) return;
    if (y == 0 && vy == 0) vy = JUMP_V;
    else { want = true; wantAt = t; }
  }

  void spawn(uint32_t t) {
    for (Obs &o : obs)
      if (!o.on) {
        bool big = hal_random(3) == 0;
        o = {true, (float)SCREEN_W + 10, (uint8_t)(big ? 22 : 14), (uint8_t)(big ? 34 : 22), false};
        break;
      }
    nextAt = t + 900 + hal_random(1300);
  }

  bool update(uint32_t t) override {
    uint32_t dt = t - lastT;
    if (dt > 50) dt = 50;   // a slow frame: don't jump through a hurdle
    lastT = t;
    if (dead) {
      if (t - deadAt > 900) over = true;
      return true;
    }
    scroll += SPEED * dt;
    // jumping
    if (y < 0 || vy < 0) {
      vy += (vy < 0 ? GRAV_UP : GRAV_DOWN) * dt;
      y += vy * dt;
      if (y >= 0) {
        y = 0;
        vy = 0;
        if (want && t - wantAt <= BUFFER_MS) vy = JUMP_V;   // pressed just before landing
        want = false;
      }
    }
    if (t >= nextAt) spawn(t);
    for (Obs &o : obs) {
      if (!o.on) continue;
      o.x -= SPEED * dt;
      // the runner's box against the hurdle's (a little forgiving)
      int rx0 = RX + hl + 3, rx1 = RX + hr - 3, ry1 = GROUND + (int)y;
      bool overlapX = o.x < rx1 && o.x + o.w > rx0;
      if (overlapX && ry1 > GROUND - o.h + 2) { dead = true; deadAt = t; return true; }
      if (!o.cleared && o.x + o.w < rx0) { o.cleared = true; score++; coins++; }
      if (o.x + o.w < -10) o.on = false;
    }
    return true;
  }

  void draw(Canvas &g, uint32_t t) override {
    // sky and far hills
    g.fillRect(0, 0, SCREEN_W, GROUND, 0x9E9F);
    for (int i = 0; i < 4; i++) g.fillCircle(i * 90 - 30, GROUND + 10, 50, 0x8EB4);   // far away: they stay put
    for (int i = 0; i < 3; i++) {   // clouds
      int cx = (int)(i * 100 + 40 - (int)(scroll * 0.15f) % 300 + 300) % 300 - 30;
      g.fillRoundRect(cx, 50 + i * 30, 40, 12, 6, col::WHITE);
    }
    g.fillRect(0, GROUND, SCREEN_W, SCREEN_H - GROUND, 0xC4E9);
    g.fillRect(0, GROUND, SCREEN_W, 4, 0x6B44);
    for (int x = -(int)scroll % 24; x < SCREEN_W; x += 24) g.fillRect(x, GROUND + 14, 10, 2, 0x9367);
    // hurdles and their coins
    for (const Obs &o : obs) {
      if (!o.on) continue;
      int x = (int)o.x;
      g.fillRoundRect(x, GROUND - o.h, o.w, o.h + 2, 3, 0x2C85);
      g.fillRect(x + 3, GROUND - o.h + 4, 2, o.h - 6, 0x5E8A);
      if (!o.cleared) drawCoin(g, x + o.w / 2, GROUND - o.h - 22, 6);
    }
    // the runner: the pet at half size, or a plain shape when its art isn't there
    Sprite &s = petSprite();
    int feet = GROUND + (int)y + 2;
    if (s.loaded) {
      uint8_t a = dead && s.has(ACT_HURT) ? ACT_HURT : runAct;
      bool fl = a == runAct ? flip : spriteFacesLeft(s, a);
      uint8_t f = s.frameAt(a, t);
      spriteDrawScaled(g, s, a, f, RX, feet, fl ? -SIZE : SIZE, 0, 0, SCREEN_W, SCREEN_H);
    } else {
      g.fillRoundRect(RX + hl, feet - RH, hr - hl, RH, 6, dead ? col::BAD : 0xFC60);
      g.fillCircle(RX + 5, feet - RH + 9, 3, col::BLACK);
    }
    char buf[24];
    snprintf(buf, sizeof buf, "%d", score);
    textAt(g, 12, 14, 2, 0x3007, buf);
    drawCoin(g, SCREEN_W - 50, 22, 6);
    snprintf(buf, sizeof buf, "%d", coins);
    textAt(g, SCREEN_W - 40, 16, 1, 0x3007, buf);
    if (dead) textCentreOutlined(g, 120, 2, col::WHITE, 0x3007, "Cringe!");
    textCentre(g, 300, 1, 0x6B44, "click: jump   A: pause");
  }
};

static DinoGame dino;
Game *gameDino() { return &dino; }
