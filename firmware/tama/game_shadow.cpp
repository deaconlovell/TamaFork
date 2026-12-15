// Shadow Shift (spec 17.3 #5): a creature's shadow at the top, four creatures below. Turn to
// pick the one that casts it, click to answer. 25 seconds; 2 coins for each right answer.
// The creatures come off the card (adults, from the ones still in the game).
#include "games.h"
#include "sound.h"
#include <stdio.h>
#include "hal.h"
#include "ui.h"
#include "sprite.h"
#include "species.h"
#include "species_pool.h"

struct ShadowGame : Game {
  static const uint32_t SESSION_MS = 25000, FEEDBACK_MS = 600;   // 25 s: a minute dragged (Ber)
  Sprite pics[4];
  int answer = 0, sel = 0, lastSec = -1;
  bool fb = false, fbRight = false;
  uint32_t fbAt = 0;
  ShadowGame() : Game("Shadow Shift", "correct", "Whose shadow? Turn and click") {}

  void next() {
    int dex[4];
    for (int i = 0; i < 4; i++) {
      pics[i].unload();
      for (int tries = 0; tries < 40; tries++) {
        int d = 1 + hal_random(SPECIES_COUNT);
        bool dup = speciesRetired(d);
        for (int j = 0; j < i; j++) dup |= dex[j] == d;
        if (dup) continue;
        dex[i] = d;
        if (pics[i].load(d, 2)) break;
      }
    }
    answer = hal_random(4);
    sel = 0;
  }

  void start(uint32_t t) override {
    (void)t;
    fb = false;
    lastSec = -1;
    next();
  }

  void input(Ev e, uint32_t t) override {
    if (fb) return;
    if (e == EV_CW) sel = (sel + 1) % 4;
    else if (e == EV_CCW) sel = (sel + 3) % 4;
    else if (e == EV_CLICK) {
      fbRight = sel == answer;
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

  // a creature drawn to fit a box, feet on its bottom (or a question mark if its art is missing)
  void fit(Canvas &g, const Sprite &s, int x, int y, int w, int h) {
    if (!s.has(ACT_IDLE)) { textMid(g, x + w / 2, y + h / 2, 2, col::WHITE, "?"); return; }
    const SpriteAct &a = s.acts[ACT_IDLE];
    float sc = (float)(w - 8) / a.w, sh = (float)(h - 6) / (a.base ? a.base : a.h);
    if (sh < sc) sc = sh;
    spriteDrawScaled(g, s, ACT_IDLE, 0, x + w / 2, y + h - 3, sc, x, y, w, h);
  }

  void draw(Canvas &g, uint32_t t) override {
    // the stage, lifted so its spotlight is behind the shadow; it flashes green or red on an answer
    gameBg(g, GBG_SHADOW, 41, fb ? (fbRight ? 0x07E0 : 0xF800) : 0);
    uint32_t left = t < SESSION_MS ? SESSION_MS - t : 0;
    g.fillRoundRect(12, 10, SCREEN_W - 24, 8, 4, 0x2945);
    g.fillRoundRect(12, 10, (int)((SCREEN_W - 24) * left / SESSION_MS), 8, 4, left < 7000 ? col::WARN : 0xB61F);
    char buf[24];
    snprintf(buf, sizeof buf, "%d right", score);
    textRight(g, SCREEN_W - 12, 26, 1, col::GOLD, buf);
    // the shadow (or, after answering, the creature itself)
    if (!fb) spriteTint(0, 0, 0);
    fit(g, pics[answer], 44, 36, 152, 108);
    spriteTint(256, 256, 256);
    // the four
    for (int i = 0; i < 4; i++) {
      int x = 12 + (i % 2) * 112, y = 156 + (i / 2) * 72;
      bool on = i == sel;
      uint16_t fill = on ? col::GOLD : 0x6B4D;
      if (fb && i == answer) fill = col::GOOD;
      else if (fb && on && !fbRight) fill = col::BAD;
      g.fillRoundRect(x, y, 104, 66, 10, on ? col::WHITE : 0x3186);
      g.fillRoundRect(x + 3, y + 3, 98, 60, 8, fill);
      fit(g, pics[i], x + 3, y + 3, 98, 60);
    }
    textCentreOutlined(g, 306, 1, col::WHITE, 0x3007, "A: pause");
  }
};

static ShadowGame shadow;
Game *gameShadow() { return &shadow; }
