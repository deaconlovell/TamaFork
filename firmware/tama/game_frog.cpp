// Flip the Frog (spec 17.3 #3): a frog leaps up a tall well. The knob turns its aim at any time.
// Hold A to get ready: time slows right down and the power meter swings; let go to leap with
// the meter's power. B pauses. The frog bounces off the walls and lands on platforms (it jumps up
// through them from below); some platforms slide side to side, and some carry spikes. Spikes on
// the walls or platforms and the spiky balls finish it; falling off the bottom too. It can leap
// again in the air once the meter has refilled. Coins sit by the hazards: score = coins, 1 each.
#include "games.h"
#include <math.h>
#include <stdio.h>
#include "hal.h"
#include "ui.h"
#include "wear.h"
#include "market_data.h"

struct FrogGame : Game {
  static const int WALL_L = 14, WALL_R = 226, FR = 9;   // the frog's radius
  static const int WELL_DROP = 20;   // the well picture sits this much below the screen's rows
  static const int ROWS = 24, ROW_H = 100, FIRST = 140; // a row every ROW_H up the well
  static constexpr float GRAV = 0.00055f;               // px per ms per ms (world y grows upward): floaty
  static constexpr float LEAP = 0.50f;                  // px per ms at full power
  static constexpr float FALL_MAX = 0.30f;              // it drifts down, never plummets
  static const int SLOW = 8;                            // time runs this many times slower while A is held
  static const uint32_t REFILL_MS = 900, CHARGE_MS = 1100, END_MS = 900;
  enum : int8_t { K_SPIKE_L, K_SPIKE_R, K_BALL, K_PLAT, K_SLIDE };
  // world: y grows upward, 0 is the floor
  float x = 120, y = FR, vx = 0, vy = 0;
  float aim = 90;              // degrees: 90 straight up, 0 to the right
  float camY = 0;              // the world y at the bottom of the screen
  bool held = false, dead = false;
  int stand = -1;              // the row of the platform it stands on (-1: none; the floor is y == FR)
  float standOff = 0;          // where on that platform, from its middle
  uint32_t holdAt = 0, jumpAt = 0, endAt = 0, lastT = 0;
  float simT = 0;              // the well's own clock: it slows down with the frog
  struct Row {
    int8_t kind;
    int16_t a;                 // its height: the platform's top, the strip's bottom, the ball's middle
    int16_t b;                 // spikes: the strip's top; ball and platforms: their middle x
    int16_t w;                 // a platform's half width
    int16_t s0, s1;            // a platform's spikes, from its left end (s1 <= s0: none)
    int16_t cx, cy;            // the coin (on a platform cx is from its middle)
    bool coin;
  };
  Row rows[ROWS];
  int made = 0;
  FrogGame() : Game("Flip the Frog", "coins", "Turn to aim, hold A, let go to leap") {}
  bool clickHeld() const override { return true; }   // turning with the knob pressed still aims
  bool usesA() const override { return true; }

  Row &row(int k) { return rows[k % ROWS]; }
  const Row &row(int k) const { return rows[k % ROWS]; }
  void make(int k) {
    Row &r = row(k);
    int base = FIRST + k * ROW_H;
    int pick = k < 2 ? 3 : hal_random(10);   // the first two are plain platforms
    r.coin = true;
    r.s0 = r.s1 = 0;
    if (pick <= 1) {          // a strip of spikes on one wall, the coin just off it
      r.kind = pick ? K_SPIKE_R : K_SPIKE_L;
      r.a = (int16_t)base;
      r.b = (int16_t)(base + 30 + hal_random(30));
      r.cx = (int16_t)(pick ? WALL_R - 32 : WALL_L + 32);
      r.cy = (int16_t)((r.a + r.b) / 2);
    } else if (pick == 2) {   // a spiky ball, sliding side to side; the coin under it
      r.kind = K_BALL;
      r.a = (int16_t)base;
      r.b = (int16_t)(70 + hal_random(100));
      r.cx = r.b;
      r.cy = (int16_t)(base - 28);
    } else {                  // a platform, maybe sliding, maybe with spikes on half of it
      bool slide = pick >= 7;
      r.kind = slide ? K_SLIDE : K_PLAT;
      r.w = (int16_t)(26 + hal_random(16));
      int room = (WALL_R - WALL_L) / 2 - r.w - 8 - (slide ? 45 : 0);
      r.a = (int16_t)base;
      r.b = (int16_t)((WALL_L + WALL_R) / 2 - room + hal_random(2 * room + 1));
      r.cx = 0;
      if (k >= 2 && hal_random(5) < 2) {   // spikes on one half; the coin over the other
        bool leftHalf = hal_random(2);
        r.s0 = (int16_t)(leftHalf ? 0 : r.w);
        r.s1 = (int16_t)(leftHalf ? r.w : 2 * r.w);
        r.cx = (int16_t)(leftHalf ? r.w / 2 : -r.w / 2);
      }
      r.cy = (int16_t)(base + 22);
    }
  }
  float ballX(const Row &r) const { return r.b + 50 * sinf(simT * 0.0012f + r.a); }
  float platX(const Row &r) const {   // a platform's middle
    return r.kind == K_SLIDE ? r.b + 45 * sinf(simT * 0.0009f + r.a * 0.37f) : (float)r.b;
  }
  float coinX(const Row &r) const { return r.kind >= K_PLAT ? platX(r) + r.cx : (float)r.cx; }

  void start(uint32_t t) override {
    x = 120; y = FR; vx = vy = 0; aim = 90; camY = 0;
    held = dead = false;
    stand = -1;
    lastT = t;
    simT = 0;
    jumpAt = 0;
    made = 0;
    for (int k = 0; k < 6; k++) make(made++);
  }

  void input(Ev e, uint32_t t) override {
    (void)t;
    if (dead) return;
    if (e == EV_CW) aim = aim - 8 < 15 ? 15 : aim - 8;
    else if (e == EV_CCW) aim = aim + 8 > 165 ? 165 : aim + 8;
  }

  float power(uint32_t t) const {   // 0.3..1, swinging while A is held
    float p = (float)((t - holdAt) % (2 * CHARGE_MS)) / CHARGE_MS;
    if (p > 1) p = 2 - p;
    return 0.3f + 0.7f * p;
  }
  bool grounded() const { return stand >= 0 || (y <= FR && vy == 0); }
  bool ready(uint32_t t) const { return grounded() || t - jumpAt >= REFILL_MS; }

  void die(uint32_t t) { dead = true; endAt = t; held = false; }

  bool update(uint32_t t) override {
    uint32_t dt = t - lastT;
    if (dt > 50) dt = 50;
    lastT = t;
    if (dead) {
      if (t - endAt >= END_MS) over = true;
      return true;
    }
    bool down = (hal_buttons() & BTN_A) != 0;
    if (down && !held && ready(t)) { held = true; holdAt = t; }
    if (!down && held) {   // let go: leap
      held = false;
      float p = power(t), a = aim * 3.14159265f / 180;
      vx = cosf(a) * LEAP * p;
      vy = sinf(a) * LEAP * p;
      stand = -1;
      y += 0.5f;
      jumpAt = t;
    }
    float sdt = held ? dt / (float)SLOW : (float)dt;
    simT += sdt;
    float prevY = y;
    if (stand >= 0) {                 // riding a platform: it carries the frog
      const Row &r = row(stand);
      x = platX(r) + standOff;
      if (x < WALL_L + FR) x = WALL_L + FR;
      if (x > WALL_R - FR) x = WALL_R - FR;
      standOff = x - platX(r);
      if (fabsf(standOff) > r.w + 3) { stand = -1; vx = vy = 0; }   // slid off the end
    } else if (!grounded()) {
      vy -= GRAV * sdt;
      if (vy < -FALL_MAX) vy = -FALL_MAX;
      x += vx * sdt;
      y += vy * sdt;
      if (x < WALL_L + FR) { x = WALL_L + FR; vx = -vx * 0.85f; }
      if (x > WALL_R - FR) { x = WALL_R - FR; vx = -vx * 0.85f; }
      if (y <= FR && camY < 1) { y = FR; vx = vy = 0; }   // the floor, while it's still on screen
    }
    // the camera follows the frog up, never down
    if (y - 150 > camY) camY = y - 150;
    if (y < camY - 20) { die(t); return true; }
    while (FIRST + made * ROW_H < camY + SCREEN_H + ROW_H) make(made++);
    // platforms, hazards and coins nearby
    for (int k = made - ROWS < 0 ? 0 : made - ROWS; k < made; k++) {
      Row &r = row(k);
      if (r.coin && fabsf(x - coinX(r)) < FR + 6 && fabsf(y - r.cy) < FR + 6) {
        r.coin = false;
        score++;
        coins++;
      }
      if (r.kind == K_SPIKE_L && x - FR < WALL_L + 14 && y > r.a - FR && y < r.b + FR) die(t);
      if (r.kind == K_SPIKE_R && x + FR > WALL_R - 14 && y > r.a - FR && y < r.b + FR) die(t);
      if (r.kind == K_BALL) {
        float bx = ballX(r);
        if ((x - bx) * (x - bx) + (y - r.a) * (y - r.a) < (FR + 11) * (FR + 11)) die(t);
      }
      if (r.kind >= K_PLAT) {
        float mid = platX(r), left = mid - r.w;
        if (r.s1 > r.s0 && x > left + r.s0 - FR + 3 && x < left + r.s1 + FR - 3 && y - FR < r.a + 9 && y + FR > r.a)
          die(t);
        else if (stand < 0 && vy <= 0 && prevY - FR >= r.a - 0.5f && y - FR <= r.a && fabsf(x - mid) <= r.w + 2) {
          stand = k;                  // landed on it
          standOff = x - mid;
          y = r.a + FR;
          vx = vy = 0;
        }
      }
      if (dead) return true;
    }
    return true;
  }

  int sy(float wy) const { return (int)(SCREEN_H - 20 - (wy - camY)); }

  void drawPlatform(Canvas &g, const Row &r) const {
    int mid = (int)platX(r), left = mid - r.w, top = sy(r.a);
    bool slide = r.kind == K_SLIDE;
    uint16_t face = slide ? 0x5F3B : 0xFB56, under = slide ? 0x2C71 : 0xB16D;
    g.fillRoundRect(left, top, 2 * r.w, 10, 4, under);
    g.fillRoundRect(left, top, 2 * r.w, 6, 3, face);
    g.drawFastHLine(left + 3, top + 1, 2 * r.w - 6, 0xFFDF);   // shine
    if (slide) {   // little arrows: this one moves
      g.fillTriangle(left + 4, top + 7, left + 8, top + 5, left + 8, top + 9, 0xFFFF);
      g.fillTriangle(left + 2 * r.w - 4, top + 7, left + 2 * r.w - 8, top + 5, left + 2 * r.w - 8, top + 9, 0xFFFF);
    }
    for (int sx = r.s0; sx + 8 <= r.s1; sx += 8) {
      g.fillTriangle(left + sx, top, left + sx + 8, top, left + sx + 4, top - 10, 0x6A0F);
      g.fillTriangle(left + sx + 1, top, left + sx + 7, top, left + sx + 4, top - 8, 0xDEFB);
    }
  }

  void draw(Canvas &g, uint32_t t) override {
    // the well: its pool sits just under the floor, and its brick walls climb for ever
    gameBg(g, GBG_FROG, -WELL_DROP - (int)camY, dead ? 0xF800 : 0);
    for (int k = made - ROWS < 0 ? 0 : made - ROWS; k < made; k++) {
      const Row &r = row(k);
      if (sy(r.a) < -40 || sy(r.a) > SCREEN_H + 60) continue;
      if (r.kind == K_SPIKE_L || r.kind == K_SPIKE_R) {
        int x0 = r.kind == K_SPIKE_L ? WALL_L : WALL_R;
        int dir = r.kind == K_SPIKE_L ? 1 : -1;
        for (int yy = r.a; yy < r.b; yy += 10)
          g.fillTriangle(x0, sy(yy), x0, sy(yy + 10), x0 + dir * 14, sy(yy + 5), 0xCE79);
      } else if (r.kind == K_BALL) {
        marketArtDraw(g, ART_GAME_SPIKEBALL, (int)ballX(r), sy(r.a), 1.1f);
      } else {
        drawPlatform(g, r);
      }
      if (r.coin) marketArtDraw(g, ART_GAME_COIN, (int)coinX(r), sy(r.cy), 1.0f);
    }
    // the frog, facing where it aims (straight up is 90)
    int fx = (int)x, fy = sy(y);
    marketArtDrawTurned(g, ART_GAME_FROG, fx, fy, 0.85f, false, 90 - aim);
    if (!dead) {   // the aim, as dots: longer with more power
      float a = aim * 3.14159265f / 180, p = held ? power(t) : 0.3f;
      int n = held ? 6 : 3;
      uint16_t dc = ready(t) ? col::WHITE : 0x8410;
      for (int k = 1; k <= n; k++)
        g.fillCircle(fx + (int)(cosf(a) * k * 11 * (0.5f + p)), fy - (int)(sinf(a) * k * 11 * (0.5f + p)), 2, dc);
    }
    if (held) {
      float p = power(t);
      g.fillRoundRect(60, 288, 120, 10, 4, 0x4208);
      g.fillRoundRect(60, 288, (int)(120 * p), 10, 4, p > 0.8f ? col::WARN : col::GOOD);
    } else if (!ready(t)) {
      g.fillRoundRect(60, 288, (int)(120 * (t - jumpAt) / REFILL_MS), 10, 4, 0x4208);
    }
    char buf[16];
    snprintf(buf, sizeof buf, "%d", score);
    textCentreOutlined(g, 18, 2, col::WHITE, 0x3007, buf);
    if (dead) textCentreOutlined(g, 306, 1, col::WHITE, 0x3007, "Ouch!");
    else if (!held) textCentreOutlined(g, 306, 1, col::WHITE, 0x3007, "turn: aim  hold A: ready  B: pause");
  }
};

static FrogGame frog;
Game *gameFrog() { return &frog; }
