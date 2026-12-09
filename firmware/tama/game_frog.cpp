// Flip the Frog (spec 17.3 #3): a frog bounces up a tall well. Hold the click to charge
// (the meter swings up and down), turn while holding to aim, let go to jump with the meter's
// power. The frog bounces off the walls; spikes and spiky balls finish it, and coins sit next
// to them. Time runs at a tenth while aiming. It can jump again in the air once the meter has
// refilled. Falling off the bottom ends it too. Score = coins, 1 each.
#include "games.h"
#include <math.h>
#include <stdio.h>
#include "hal.h"
#include "ui.h"

struct FrogGame : Game {
  static const int WALL_L = 14, WALL_R = 226, FR = 9;   // the frog's radius
  static const int ROWS = 24, ROW_H = 110;              // a hazard every ROW_H up the well
  static constexpr float GRAV = 0.0009f;                // px per ms per ms (world y grows upward)
  static const uint32_t REFILL_MS = 700, CHARGE_MS = 1100, END_MS = 900;
  // world: y grows upward, 0 is the floor
  float x = 120, y = FR, vx = 0, vy = 0;
  float aim = 90;              // degrees: 90 straight up, 0 to the right
  float camY = 0;              // the world y at the bottom of the screen
  bool held = false, dead = false, onFloor = true;
  uint32_t holdAt = 0, jumpAt = 0, endAt = 0, lastT = 0, simT = 0;
  // one hazard per row, made as the frog climbs
  struct Row { int8_t kind; int16_t a, b; bool coin; int16_t cx, cy; };   // kind: 0 spikes left, 1 right, 2 ball
  Row rows[ROWS];
  int made = 0;                // rows made so far (row k sits at y = 200 + k * ROW_H)
  FrogGame() : Game("Flip the Frog", "coins", "Hold to charge, turn to aim, let go") {}
  bool clickHeld() const override { return true; }

  Row &row(int k) { return rows[k % ROWS]; }
  void make(int k) {
    Row &r = row(k);
    int base = 200 + k * ROW_H;
    r.kind = (int8_t)hal_random(3);
    if (r.kind < 2) {   // a strip of spikes on one wall, the coin just off it
      r.a = (int16_t)base;
      r.b = (int16_t)(base + 30 + hal_random(30));
      r.cx = (int16_t)(r.kind == 0 ? WALL_L + 30 : WALL_R - 30);
      r.cy = (int16_t)((r.a + r.b) / 2);
    } else {            // a spiky ball, sliding side to side; the coin under it
      r.a = (int16_t)base;
      r.b = (int16_t)(40 + hal_random(160));   // its middle x
      r.cx = r.b;
      r.cy = (int16_t)(base - 26);
    }
    r.coin = true;
  }
  float ballX(const Row &r, uint32_t t) const {
    return r.b + 50 * sinf(t * 0.0012f + r.a);
  }

  void start(uint32_t t) override {
    x = 120; y = FR; vx = vy = 0; aim = 90; camY = 0;
    held = dead = false;
    onFloor = true;
    lastT = simT = t;
    jumpAt = 0;
    made = 0;
    for (int k = 0; k < 6; k++) make(made++);
  }

  void input(Ev e, uint32_t t) override {
    (void)t;
    if (!held || dead) return;
    if (e == EV_CW) aim = aim - 6 < 20 ? 20 : aim - 6;      // the frame reads the turn while held
    else if (e == EV_CCW) aim = aim + 6 > 160 ? 160 : aim + 6;
  }

  float power(uint32_t t) const {   // 0.25..1, swinging while charging
    float p = (float)((t - holdAt) % (2 * CHARGE_MS)) / CHARGE_MS;
    if (p > 1) p = 2 - p;
    return 0.25f + 0.75f * p;
  }
  bool ready(uint32_t t) const { return onFloor || t - jumpAt >= REFILL_MS; }

  void die(uint32_t t) { dead = true; endAt = t; }

  bool update(uint32_t t) override {
    uint32_t dt = t - lastT;
    lastT = t;
    if (dead) {
      if (t - endAt >= END_MS) over = true;
      return true;
    }
    bool down = (hal_buttons() & BTN_PUSH) != 0;
    if (down && !held && ready(t)) { held = true; holdAt = t; }
    if (!down && held) {   // let go: jump
      held = false;
      float p = power(t), a = aim * 3.14159265f / 180;
      vx = cosf(a) * 0.62f * p;
      vy = sinf(a) * 0.62f * p;
      onFloor = false;
      jumpAt = t;
    }
    float sdt = held ? dt / 10.0f : (float)dt;   // slow motion while aiming
    simT += (uint32_t)sdt;
    if (!onFloor) {
      vy -= GRAV * sdt;
      x += vx * sdt;
      y += vy * sdt;
      if (x < WALL_L + FR) { x = WALL_L + FR; vx = -vx * 0.85f; }
      if (x > WALL_R - FR) { x = WALL_R - FR; vx = -vx * 0.85f; }
      if (y <= FR) { y = FR; vx = vy = 0; onFloor = true; }
    }
    // the camera follows the frog up, never down
    if (y - 150 > camY) camY = y - 150;
    if (y < camY - 20) { die(t); return true; }
    while (200 + made * ROW_H < camY + SCREEN_H + ROW_H) make(made++);
    // hazards and coins nearby
    for (int k = made - ROWS < 0 ? 0 : made - ROWS; k < made; k++) {
      Row &r = row(k);
      if (r.coin && fabsf(x - r.cx) < FR + 6 && fabsf(y - r.cy) < FR + 6) {
        r.coin = false;
        score++;
        coins++;
      }
      if (r.kind == 0 && x - FR < WALL_L + 14 && y > r.a - FR && y < r.b + FR) die(t);
      if (r.kind == 1 && x + FR > WALL_R - 14 && y > r.a - FR && y < r.b + FR) die(t);
      if (r.kind == 2) {
        float bx = ballX(r, simT);
        if ((x - bx) * (x - bx) + (y - r.a) * (y - r.a) < (FR + 11) * (FR + 11)) die(t);
      }
    }
    return true;
  }

  int sy(float wy) const { return (int)(SCREEN_H - 20 - (wy - camY)); }

  void draw(Canvas &g, uint32_t t) override {
    g.fillScreen(dead ? 0x6086 : 0x1A69);
    // the walls, with bricks that scroll
    int off = (int)camY % 20;
    for (int y0 = -20; y0 < SCREEN_H; y0 += 20) {
      g.fillRect(0, y0 + off, WALL_L, 18, 0x5A8A);
      g.fillRect(WALL_R, y0 + off, SCREEN_W - WALL_R, 18, 0x5A8A);
    }
    if (camY < 30) g.fillRect(0, sy(0), SCREEN_W, SCREEN_H, 0x3A26);   // the floor
    for (int k = made - ROWS < 0 ? 0 : made - ROWS; k < made; k++) {
      Row &r = row(k);
      if (r.kind < 2) {
        int x0 = r.kind == 0 ? WALL_L : WALL_R;
        int dir = r.kind == 0 ? 1 : -1;
        for (int yy = r.a; yy < r.b; yy += 10)
          g.fillTriangle(x0, sy(yy), x0, sy(yy + 10), x0 + dir * 14, sy(yy + 5), 0xCE79);
      } else {
        int bx = (int)ballX(r, simT), by = sy(r.a);
        for (int s = 0; s < 8; s++) {
          float a = s * 0.785f;
          g.fillTriangle(bx + (int)(cosf(a) * 15), by + (int)(sinf(a) * 15), bx + (int)(cosf(a + 0.4f) * 8),
                         by + (int)(sinf(a + 0.4f) * 8), bx + (int)(cosf(a - 0.4f) * 8), by + (int)(sinf(a - 0.4f) * 8), 0xCE79);
        }
        g.fillCircle(bx, by, 9, 0x8C51);
      }
      if (r.coin) {
        g.fillCircle(r.cx, sy(r.cy), 6, col::GOLD_DK);
        g.fillCircle(r.cx, sy(r.cy), 4, col::GOLD);
      }
    }
    // the frog
    int fx = (int)x, fy = sy(y);
    g.fillCircle(fx, fy, FR, 0x3007);
    g.fillCircle(fx, fy, FR - 1, 0x4E8A);
    g.fillCircle(fx - 4, fy - 6, 3, col::WHITE);
    g.fillCircle(fx + 4, fy - 6, 3, col::WHITE);
    g.fillCircle(fx - 4, fy - 6, 1, 0x3007);
    g.fillCircle(fx + 4, fy - 6, 1, 0x3007);
    if (held) {   // the aim, as dots, and the meter
      float a = aim * 3.14159265f / 180, p = power(t);
      for (int k = 1; k <= 5; k++)
        g.fillCircle(fx + (int)(cosf(a) * k * 12 * (0.5f + p)), fy - (int)(sinf(a) * k * 12 * (0.5f + p)), 2, col::WHITE);
      g.fillRoundRect(60, 290, 120, 10, 4, 0x4208);
      g.fillRoundRect(60, 290, (int)(120 * p), 10, 4, p > 0.8f ? col::WARN : col::GOOD);
    } else if (!ready(t)) {
      g.fillRoundRect(60, 290, (int)(120 * (t - jumpAt) / REFILL_MS), 10, 4, 0x4208);
    }
    char buf[16];
    snprintf(buf, sizeof buf, "%d", score);
    textCentreOutlined(g, 18, 2, col::WHITE, 0x3007, buf);
    if (dead) textCentre(g, 306, 1, col::WHITE, "Ouch!");
    else if (!held) textCentre(g, 306, 1, 0x8410, "hold: charge, turn: aim");
  }
};

static FrogGame frog;
Game *gameFrog() { return &frog; }
