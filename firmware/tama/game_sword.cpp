// Sword Shoot (spec 17.3 #1): a wheel spins in the middle with coins round its rim. Click
// throws a sword up from the bottom; it sticks into the rim wherever the wheel is, and takes
// the nearest coin within REACH. A sword that hits one already there ends the game.
// Score = swords placed; each coin taken is a coin (decision 147).
#include "games.h"
#include "sound.h"
#include <math.h>
#include <stdio.h>
#include "hal.h"
#include "ui.h"
#include "wear.h"
#include "market_data.h"

struct SwordGame : Game {
  static const int CX = 120, CY = 128, R = 44, MAXS = 40, COINS = 4;   // four, so a wide reach doesn't mean a coin every throw
  static constexpr float PI_F = 3.14159265f;
  static constexpr float HIT = 0.21f;        // radians: closer than this to another sword = a hit
  static constexpr float REACH = 0.62f;      // radians: a coin this near the sword is taken (about 35 degrees either side)
  static const uint32_t FLY_MS = 140, END_MS = 900;
  float angle = 0, speed = 0.0018f;          // the wheel, radians and radians per ms
  float swords[MAXS];                        // where each sword sits, in the wheel's own angle
  int n = 0;
  bool coin[COINS];
  float coinOff = 0;
  bool flying = false, dead = false;
  uint32_t flyAt = 0, deadAt = 0, lastT = 0, gotAt = 0;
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
    gotAt = 0;
    refill();
    // two swords to begin with, so there's something to miss
    swords[n++] = 0.6f;
    swords[n++] = 3.6f;
  }

  void input(Ev e, uint32_t t) override {
    if (e == EV_CLICK && !flying && !dead) { flying = true; flyAt = t; soundPlay(SFX_G_THROW); }
  }

  void land(uint32_t t) {
    flying = false;
    float local = wrap(PI_F / 2 - angle);   // the bottom of the wheel, in the wheel's angle
    for (int i = 0; i < n; i++)
      if (gap(local, swords[i]) < HIT) { dead = true; deadAt = t; soundPlay(SFX_G_CLANG); return; }
    if (n < MAXS) swords[n++] = local;
    score++;
    int best = -1;
    float bd = REACH;
    for (int i = 0; i < COINS; i++) {
      float d = gap(local, coinOff + i * 2 * PI_F / COINS);
      if (coin[i] && d < bd) { bd = d; best = i; }
    }
    if (best >= 0) { coin[best] = false; coins++; gotAt = t; }
    soundPlay(best >= 0 ? SFX_G_POINT : SFX_G_THUNK);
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
  void sword(Canvas &g, float a) {
    const float SC = 1.15f, half = MARKET_ART[ART_GAME_SWORD].h * SC / 2;
    float d = R - 5 + half;
    marketArtDrawTurned(g, ART_GAME_SWORD, CX + (int)(cosf(a) * d), CY + (int)(sinf(a) * d), SC, false,
                        a * 180 / PI_F + 90);   // the picture points down; turn it to point in
  }

  void draw(Canvas &g, uint32_t t) override {
    gameBg(g, GBG_SWORD, 0, dead ? 0xF800 : 0);
    for (int i = 0; i < n; i++) sword(g, swords[i] + angle);   // swords already in
    marketArtDrawTurned(g, ART_GAME_WHEEL, CX, CY, (2 * R + 6) / 96.0f, false, angle * 180 / PI_F);
    for (int i = 0; i < COINS; i++) {
      if (!coin[i]) continue;
      float a = angle + coinOff + i * 2 * PI_F / COINS;
      marketArtDraw(g, ART_GAME_COIN, CX + (int)(cosf(a) * (R + 10)), CY + (int)(sinf(a) * (R + 10)), 1.0f);
    }
    // the sword on its way, or waiting at the bottom (point up)
    int top = CY + R + 34;
    int y = flying ? 280 - (int)((280 - top) * (float)(t - flyAt) / FLY_MS) : 280;
    if (!dead) marketArtDrawTurned(g, ART_GAME_SWORD, CX, y + 17, 1.15f, false, 180);
    char buf[24];
    snprintf(buf, sizeof buf, "%d", score);
    textCentreOutlined(g, 18, 2, col::WHITE, 0x3007, buf);
    drawCoin(g, SCREEN_W - 50, 22, 6);
    snprintf(buf, sizeof buf, "%d", coins);
    textOutlined(g, SCREEN_W - 40, 16, 1, col::WHITE, 0x3007, buf);
    if (gotAt && t - gotAt < 600 && !dead)   // the coin just taken floats up
      textOutlined(g, CX + 26, CY + R + 26 - (int)((t - gotAt) / 30), 2, col::GOLD, 0x3007, "+1");
    textCentreOutlined(g, 306, 1, col::WHITE, 0x3007, dead ? "Clang!" : "A: pause");
  }
};

static SwordGame sword;
Game *gameSword() { return &sword; }
