// Running Man (spec 17.3 #8; was Dino Run, renamed by Ber): the pet runs along at a steady speed; click to jump. Each obstacle
// is a point; every other one has a coin over it, collected by jumping it. Running into one ends the game.
// Score = obstacles cleared. The pet runs at half size. The jumps are forgiving
// (decision 147): high and floaty, a press a while before landing jumps again as soon as it lands, only the
// middle of the pet and of the obstacle can touch, and a press just after they do still saves it.
// The look (Ber picked it, 2026-12-10): a PixelLab candy desert that loops (it alternates with its own
// mirror image), the far scenery drifting slowly and the sand moving with the runner, and five
// PixelLab obstacles (hurdle, cone, rock, cactus, gumdrop) in two sizes.
#include "games.h"
#include "sound.h"
#include <stdio.h>
#include "hal.h"
#include "ui.h"
#include "pet.h"
#include "sprite.h"
#include "run_art_data.h"

struct DinoGame : Game {
  static const int GROUND = 250, RX = 56, RH = 30;   // the runner's feet are at x RX
  static constexpr float SIZE = 0.5f;          // the pet's picture, scaled: full size was too big (Ber)
  static const uint32_t BUFFER_MS = 300;       // a press this soon before landing still jumps
  static const uint32_t SAVE_MS = 80;         // touching one this long is a crash; jumping before that is a save
  static const int LOW = 6;                    // feet this far below its top still clear it
  int hl = -13, hr = 13;     // the runner's left and right edge (from the pet's own pixels)
  uint8_t runAct = ACT_IDLE;
  bool flip = false;         // its art faces left: mirror it so it faces the way it runs
  static const int MAXOBS = 4;
  static constexpr float SPEED = 0.15f;        // px per ms (150 px/s)
  static constexpr float JUMP_V = -0.62f;       // px per ms, up
  static constexpr float GRAV_UP = 0.0022f;    // px per ms per ms, rising
  static constexpr float GRAV_DOWN = 0.0034f;  // and falling: about 0.5 s in the air
  struct Obs { bool on; float x; uint8_t w, h; bool cleared; uint8_t kind, big; bool coin; uint32_t hitAt; bool saved; };
  Obs obs[MAXOBS];
  float y = 0, vy = 0;       // the runner's height above the ground (0 = on it; up is negative)
  uint32_t lastT = 0, nextAt = 0, deadAt = 0, wantAt = 0;
  bool want = false;         // a jump pressed in the air, waiting to land
  bool dead = false;
  float scroll = 0;
  DinoGame() : Game("Running Man", "jumps", "Click to jump the hurdles") {}
  int per() const override { return 2; }   // a coin for every other one: the 1st, 3rd, 5th ...

  void start(uint32_t t) override {
    for (Obs &o : obs) o.on = false;
    spawned = 0;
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
    if (y == 0 && vy == 0) {
      vy = JUMP_V;
      soundPlay(SFX_G_JUMP);
      for (Obs &o : obs) if (o.on && o.hitAt) o.saved = true;   // just in time
    }
    else { want = true; wantAt = t; }
  }

  uint32_t spawned = 0;
  void spawn(uint32_t t) {
    for (Obs &o : obs)
      if (!o.on) {
        uint8_t big = hal_random(3) == 0, kind = (uint8_t)hal_random(RUN_OBS);
        const RunOb &a = RUN_OB[kind][big];
        o = {true, (float)SCREEN_W + 10, a.w, a.h, false, kind, big, (spawned++ & 1) == 0, 0, false};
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
        if (want && t - wantAt <= BUFFER_MS) { vy = JUMP_V; soundPlay(SFX_G_JUMP); }   // pressed just before landing
        want = false;
      }
    }
    if (t >= nextAt) spawn(t);
    for (Obs &o : obs) {
      if (!o.on) continue;
      o.x -= SPEED * dt;
      // the middle half of the runner against the middle of the obstacle
      int mid = RX + (hl + hr) / 2, half = (hr - hl) / 4, in = o.w / 5;
      int rx0 = mid - half, rx1 = mid + half, ry1 = GROUND + (int)y;
      bool touch = o.x + in < rx1 && o.x + o.w - in > rx0 && ry1 > GROUND - o.h + LOW;
      if (!touch) o.hitAt = 0;
      else if (!o.saved) {
        if (!o.hitAt) o.hitAt = t ? t : 1;
        if (y < 0 && vy > 0 && o.x + o.w / 2 < mid) o.saved = true;   // only brushed coming down, past its middle
        else if (t - o.hitAt >= SAVE_MS) { dead = true; deadAt = t; soundPlay(SFX_G_CRASH); return true; }
      }
      if (!o.cleared && o.x + o.w < rx0) { o.cleared = true; score++; coins += o.coin; soundPlay(SFX_G_POINT); }
      if (o.x + o.w < -10) o.on = false;
    }
    return true;
  }

  void draw(Canvas &g, uint32_t t) override {
    // the desert: the panorama's ground row on the game's; the sky above it carries on up, the track below repeats
    uint16_t *fb = g.getFramebuffer();
    const int top = GROUND - RUN_PAN_GROUND;
    int far = (int)(scroll * 0.15f), near = (int)scroll;
    for (int y = 0; y < SCREEN_H; y++) {
      int py = y - top;
      if (py < 0) py = 0;
      if (py >= RUN_PAN_H) py = RUN_PAN_H - 15 + (py - RUN_PAN_H) % 15;
      const uint8_t *row = RUN_PAN + py * RUN_PAN_W;
      int off = py >= RUN_PAN_NEAR ? near : far;
      uint16_t *out = fb + y * SCREEN_W;
      int sx = off % (2 * RUN_PAN_W);
      for (int x = 0; x < SCREEN_W; x++, sx++) {
        if (sx >= 2 * RUN_PAN_W) sx = 0;
        out[x] = RUN_PAN_PAL[row[sx < RUN_PAN_W ? sx : 2 * RUN_PAN_W - 1 - sx]];
      }
    }
    // the obstacles and their coins
    for (const Obs &o : obs) {
      if (!o.on) continue;
      int x = (int)o.x;
      const RunOb &a = RUN_OB[o.kind][o.big];
      int y0 = GROUND - a.h + 2;
      for (int j = 0; j < a.h; j++) {
        int yy = y0 + j;
        if (yy < 0 || yy >= SCREEN_H) continue;
        for (int i = 0; i < a.w; i++) {
          int xx = x + i;
          uint16_t c = a.px[j * a.w + i];
          if (c != 0xF81F && xx >= 0 && xx < SCREEN_W) fb[yy * SCREEN_W + xx] = c;
        }
      }
      if (!o.cleared && o.coin) drawCoin(g, x + o.w / 2, GROUND - o.h - 22, 6);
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
    textOutlined(g, 12, 14, 2, col::WHITE, 0x3007, buf);
    drawCoin(g, SCREEN_W - 50, 22, 6);
    snprintf(buf, sizeof buf, "%d", coins);
    textOutlined(g, SCREEN_W - 40, 16, 1, col::WHITE, 0x3007, buf);
    if (dead) textCentreOutlined(g, 120, 2, col::WHITE, 0x3007, "Cringe!");
    textCentreOutlined(g, 300, 1, col::WHITE, 0x6008, "click: jump   A: pause");
  }
};

static DinoGame dino;
Game *gameDino() { return &dino; }
